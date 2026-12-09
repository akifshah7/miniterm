# miniterm design

A native xterm-style terminal emulator in C. SDL2 opens the window, delivers
keys and puts pixels on screen; zlib compresses screenshots; one Xlib call
sets how X errors are taken. Everything else is written here: the pseudo-terminal handling, the escape code parser, the
screen model, the font and the drawing.

## How data flows

```
keyboard -> SDL event -> input.c -> bytes -> pty.c -> shell
                                                        |
window <- app.c <- render.c <- screen.c <- term.c <- parser.c <- bytes
```

The shell runs on a pseudo-terminal. What it prints is cut into characters,
control characters and escape sequences by the parser; the terminal gives
those a meaning and changes the screen, a grid of character cells; the
renderer turns the grid into pixels using the built-in font; the app copies
the pixels to the window. Keys go the other way as bytes. So do the
terminal's answers when a program asks it something: `term.c` hands them to
a function the app gives it, and the app writes them to the shell like
typed keys.

With `--record`, the bytes are also written to a file on their way from
`pty.c` to `term.c`. `--replay` starts at that point: the file takes the
place of the shell, and nothing to the left of `term.c` is there, no
window and no SDL.

## Code layout

| File | What it does | Depends on |
|---|---|---|
| `src/main.c` | Command line options, choosing the shell | app, replay |
| `src/app.c` | Window, event loop, tabs and panes, glue between all the parts | SDL, everything below |
| `src/script.c` | Script mode: keys from a file, saving the screen | app |
| `src/input.c` | Key press to bytes for the shell; pasted text to bytes; what the mouse did to bytes, for a program that asked | SDL key names only |
| `src/pty.c` | Start the shell on a pseudo-terminal, read, write, resize, notice exit, say what else runs there | libc |
| `src/session.c` | The file of a recorded session: writing its records, reading them back | nothing |
| `src/replay.c` | A recorded session run through a terminal again; the screen at its end as text | session, term |
| `src/term.c` | Meaning of control characters and escape sequences | parser, screen |
| `src/parser.c` | Where each character and escape sequence starts and ends; UTF-8 | nothing |
| `src/select.c` | What a press, a drag and a release of the mouse button select; the selected text as a string | screen |
| `src/search.c` | Where a text stands in the kept lines and the grid; the search box: what is typed into it, the hit, where the view goes | screen, width |
| `src/url.c` | Which web address a cell of the text is part of, and where it begins and ends | screen |
| `src/screen.c` | Grid of cells, cursor, wrapping, scrolling, resizing; the scrollback and the view into it; numbered lines and the selected stretch of them | width |
| `src/width.c` | How many cells a character takes: two, one or none | nothing |
| `src/render.c` | Grids, scrollbars, tab bar, search box, the notice a tab asks with and the line under a link to pixels in a plain memory buffer | font, width |
| `src/font.c` | The 8x16 font, drawn as text pictures in the source | boxes |
| `src/boxes.c` | Box drawing and block elements, drawn by rule | nothing |
| `src/png.c` | Pixel buffer to PNG file | zlib |
| `src/xerror.c` | Keeps an X error about a window that is gone from ending the program | Xlib |

SDL is called from `app.c` only; `main.c`, `script.c` and `input.c` just use
its type and key names. Xlib is called from `xerror.c` only. The rest can be
built and tested without a display, which is what the unit tests do.

## Decisions

**Pixels are drawn in our own buffer.** `render.c` writes `0x00RRGGBB` pixels
into memory. The window gets a copy of the rows that changed, and a
screenshot is the same buffer written as PNG, so the saved picture is what
the window shows. No GPU is needed.

**Only changed rows are redrawn.** Each screen line has a dirty flag. The
window is updated at most every 10 ms, so a flood of output is parsed at full
speed and drawn at a steady rate.

**The program sleeps when nothing happens.** A helper thread waits for the
shell to print or exit and wakes the main loop with an SDL event; it does
nothing else and touches no shared state. The main loop then reads until the
shell has no more, and tells the helper to wait again. The one exception is
a cursor that a program has asked to blink. Each tab has a helper of its
own; see "Tabs are terminals that share the window".

**The parser is a complete state machine from the start.** It follows the
DEC/xterm rules for where sequences begin and end (CSI with parameters,
sub-parameters and intermediates, ESC, OSC, and DCS/APC/PM/SOS strings), so
that a sequence we do not act on yet is skipped whole instead of leaking onto
the screen as text. It takes one byte at a time and keeps everything it
knows in its own state, so it makes no difference where the shell's output
is cut into reads: a sequence can arrive in any number of pieces. `term.c`
is where sequences are given their meaning; the list of those it acts on is
at the top of `term.h`. A sequence that looks like one of them but has a
private marker, an intermediate character or parameters that make it
something else (`ESC [ ? 1 r`, `ESC [ 1 ; 5 s`, `ESC # 8`) is skipped like
any other unknown one.

**The shell's output is read as UTF-8, and what is not UTF-8 is shown as
such.** `parser.c` puts the bytes of a character together and hands
`term.c` its number; a cell holds one character, whichever it is.
Bytes that are not UTF-8 become U+FFFD, the replacement character, by the
rule the Unicode standard recommends (chapter 3, "U+FFFD Substitution of
Maximal Subparts"):
- As many bytes as could still be the start of a character make one U+FFFD
  together, and the byte that cannot follow them is read afresh, as
  whatever it is: a letter, the first byte of another character, an ESC.
  So a character that is cut short costs one U+FFFD and nothing of what
  comes after it. `head -c 5` through the middle of an accented letter
  ends in one U+FFFD and the prompt is whole.
- A byte that can stand nowhere (FE, FF, a continuation byte with nothing
  to continue) is one U+FFFD of its own.
- What UTF-8 forbids is turned away at its second byte, because no
  character starts like that: a character written in more bytes than it
  needs (`C0 80`, `E0 80 80`), the surrogates (`ED A0 80`) and numbers past
  U+10FFFF (`F4 90 80 80`). Each byte of those is then a byte that can
  stand nowhere, so `E0 80 80` is three U+FFFD. For this the decoder knows
  which second bytes each first byte allows, and nothing is checked
  afterwards.
- It keeps what it has between reads, like the rest of the parser, so a
  character can arrive in any number of pieces.
- A character cut short at the very end of the output shows nothing until
  the next byte comes: the rest may still be on its way. There is no time
  limit after which it is given up, for the reason there is none for an
  unfinished control sequence (see "An unterminated string" below). The
  next thing the shell prints, its prompt for one, brings the U+FFFD.
- U+0080 to U+009F, the C1 control characters, show nothing and do
  nothing when they come as UTF-8: `C2 9B` is not CSI, as it is in xterm
  (from memory).
  A bare byte 0x9B is a continuation byte with nothing to continue.
- Only text is decoded. Inside an escape sequence bytes above 0x7E are
  dropped, as before, and a string (a window title) keeps its bytes as
  they came.
- The other way, what is typed and pasted goes to the shell as UTF-8, and
  the kernel is told so (`IUTF8`, set in `pty.c` before the command
  starts). It matters to a program that leaves editing the line to the
  kernel, such as `cat` or `sh`: Backspace there takes the last character
  off the line, and without the flag that was the last byte, so that half
  of an accented letter stayed in what the program read while the screen
  showed it gone.

**A character is as wide as the C library says, because that is who the
shell asks.** Chinese, Japanese and Korean characters, fullwidth forms and
most emoji take two cells. A program that keeps track of the cursor has
to know that: bash, before it moves the cursor left over a character or
redraws the rest of a line, asks the C library how many cells the
character took (`wcwidth`). If the terminal put it in another number of
cells, everything after it on the line is in the wrong place from then
on. So the widths here are the C library's, character for character.
- `src/width_table.h` is made from the C library on the development
  machine (glibc 2.39) by `tools/width-table.c`: 127 runs of characters
  that are two cells and 355 that are none. It is kept in the repository,
  so that miniterm does the same on every machine and the tests have one
  answer; `make width-table` makes it again. `test_wide.c` compares it
  with the C library for all 1114047 characters there are and fails when
  one differs, which after an upgrade of the C library says the table is
  due. Calling `wcwidth` when a character arrives was the other way; it
  answers by the language settings miniterm itself was started with, and
  with none it calls every character outside ASCII unknown.
- A character the C library does not know (`wcwidth` says -1) is one
  cell and is drawn as the box. bash does not agree: it takes such a
  character for one that has no width and belongs to the letter before
  it. Typing one at the end of a line comes out right, since bash moves
  nothing then, and so do Left and Backspace, which take the letter and
  the character together; Right over the two puts bash's cursor one
  cell short. Tried with U+0378, which Unicode has not given out.
  Giving such a character no cell would suit bash and hide the
  character; it is unticked in `FEATURES.md`.
- Other programs have tables of their own: vim, tmux, less. They mostly
  agree with the C library and differ at the edges, on characters added
  to Unicode lately and on emoji; where they differ from it they differ
  from miniterm. vim's cursor was tried on Chinese, Korean, an emoji and
  fullwidth letters (`wide-programs.script`).
- The emoji that are two cells are those Unicode calls wide. A sign that
  is an emoji only by the variation selector after it, a heart or a sun,
  is one cell and the selector none, and each half of a flag is one.
  Terminals that draw such a sign two cells wide look better and put the
  cursor a cell away from where the shell believes it is.

**A wide character is in the first of its two cells, and the second holds
no character.** `Cell.ch` is `CELL_NONE` (0) there. Nothing else marks
it: a cell is the second half of a wide character when it holds no
character and the one before it holds a wide one (`cell_is_tail`). The
text of a row, the copied selection and `expect` in a script skip cells
without a character, so the character is there once.
- The two halves are never apart. Every place where cells are written
  over, erased or moved first looks at both ends of the stretch
  (`part_at`): a wide character that the edge of the stretch runs
  through is given up, and both its cells become blanks in the style
  they had. So a letter written on either half leaves a blank for the
  other, ECH of one cell on a wide character erases it, DCH of its first
  cell leaves one blank, ICH in its middle or pushing half of it off the
  right edge gives it up, and a window made narrower through one loses
  it. xterm does the same, from memory.
- At the right edge a wide character is not cut in half. With two cells
  left it fills them and the cursor waits in the last column, like after
  any character written there. With one cell left it goes to the next
  line whole, as if the line were full. bash counts on that when a
  command line is longer than the window. The cell left behind holds
  no character either, is drawn blank, and is no blank in the text: the
  line runs on into the next, and a word copied across that edge has no
  space in it.
- The cursor moves by cells, as before: a program that sends one
  Backspace or `ESC [ D` after a wide character puts the cursor on its
  second half. Programs that know the width send two.
- The cursor is drawn as wide as the character it is on, on whichever
  of its cells it stands. A bar stands before the character.
- A selection never ends between the two cells (`screen_select` moves
  such an end outwards), and to the mouse the middle of a wide character
  is the line between its cells: the pointer in its first cell is before
  it, in its second after it.
- There is no glyph for any wide character, the font being what it is.
  Each is drawn as a hollow box two cells wide, one box across both
  cells, so that at least the room it takes is right and can be seen.
  The renderer draws the left half of the glyph in the first cell and
  the right half in the second, and bold and italic are applied to the
  glyph before it is cut, so they would work for a real one.
- A line in the scrollback keeps its wide characters when the window is
  made narrower; the row that shows its start can end with the first
  half of one, and that half is what is drawn.

**A character that takes no cell is kept in the cell of the character
before it.** Combining accents, the joiner between the parts of an emoji
and the variation selectors have no width: `e` and U+0301 are an e with
an acute accent, in one cell. A cell holds its character and up to two
such marks, in the order they came (`Cell.marks`). They are part of the
cell: they move with it, are gone when it is written over or erased, go
into the scrollback with it, and are written after the character
wherever the text of the screen is asked for, so what is copied is what
the program sent. The cursor does not move for a mark.
- Which character a mark joins is decided by where the cursor is, not by
  what was printed last: the cell before the cursor, the first cell of a
  wide character when that is what is before it, and the cell the cursor
  is still on when a wrap is owed after the last column. So a program
  that puts the cursor after a letter and then sends an accent gets the
  accent on that letter. xterm does it by the cursor too, from memory.
- With no character before the cursor on its line (the first column, or
  a cell that holds none), the mark is not kept. It is not put on the
  last character of the line above.
- A mark after a blank is on the blank, which is how a program shows an
  accent alone. Such a blank is text: it is not cut off with the empty
  end of the line (`cell_is_blank`).
- Two marks, and a third is not kept. Two is what the languages written
  with Latin letters need at most (Vietnamese: a vowel sign and a tone),
  what a sign made an emoji and then joined to another needs, and
  xterm's default, from memory. The marks are in the cell itself and
  not in a table beside the screen, because then a cell is still one
  piece of memory that can be copied, moved and compared with nothing
  else to keep right; the price is that every cell is 24 bytes where it
  was 16, with or without marks. Text piled high with marks for effect
  loses all but two a letter, and a flag written as a base and six tags
  loses four of them.
- The text has the letter and the mark as they came, not the one
  character Unicode has for some pairs: a search for `é` as one
  character does not find `e` with U+0301 on the screen, and `expect` in
  a script has to spell it the way the program does.
- REP repeats the letter printed last without the marks that came after
  it.
- A mark put on a selected character changes the selected text, and the
  selection is given up like for any other change.

**A mark is drawn onto its letter's glyph.** `font_glyph_with_marks`
makes one glyph of the two, and the renderer treats it like any other:
bold, italic, the colours and the cursor take the accent with the
letter.
- A letter and an accent that Latin-1 has as one character (53 pairs:
  `e` and acute, `A` and ring, `c` and cedilla) get that character's
  glyph, which was drawn by hand. So `e` with U+0301 and `é` look the
  same, to the pixel.
- For the rest there are pictures of 24 marks, drawn as they stand on a
  lowercase letter: thirteen over the letter (grave, acute, circumflex,
  tilde, macron, overline, breve, dot, diaeresis, hook, ring, double
  acute, caron), the horn, five under it (dot, comma, cedilla, ogonek,
  macron), the low line, and four through it (two strokes, two
  slashes). They are U+0300 to U+030C, U+031B, U+0323, U+0326 to
  U+0328, U+0331, U+0332 and U+0335 to U+0338: what Czech, Polish,
  Romanian, Turkish, Hungarian, Vietnamese and the like need when their
  letters come as letter and mark, as file names from a Mac do.
- A mark over a lowercase letter is on rows 2 and 3, as in Latin-1. A
  capital or a tall letter is made one row shorter, its first row moved
  down onto its second, and the mark goes on rows 0 and 1 with row 2
  empty: the same as the accented capitals of Latin-1. The ring and the
  hook are three rows and sit on the letter, as the ring of Å does.
- i and j lose their dot under a mark over them.
- A second mark over the letter goes over the first, as far as there
  are rows: over a lowercase letter both fit, over a capital they are
  drawn onto each other. Sixteen rows do not hold three things one
  above the other.
- The horn is joined to the letter's upper right corner and moves up
  with it; the marks under and through the letter are drawn where they
  are, whatever the letter. Under g, p, q and y they run into the
  descender.
- The overline, the low line and the long stroke are as wide as the
  cell, so a word written with one of them after every letter is
  underlined or struck through in one line.
- Any other mark is kept and copied and not drawn: the cell looks as it
  would without it. A box there would hide the letter. On a wide
  character no mark is drawn, the character being a box itself.
- Characters that Unicode has as one and that are a letter and a mark
  outside Latin-1 (`š`, `ő`) are still the hollow box, although the
  same letter sent as two is drawn. Drawing them from their parts is
  the obvious next step and is unticked in `FEATURES.md`.

**The scroll region is kept by the screen model, and three things follow xterm
where terminals differ.** `screen.c` keeps the first and last row that
scroll (DECSTBM); line feed, reverse line feed, wrapping at the right edge,
SU, SD, IL and DL all move lines inside it only, and what leaves the region
is lost.
- CUU and CUD stop at the region's edge when the cursor starts inside it,
  and at the screen's edge when it starts outside. CUP and VPA go anywhere.
- IL and DL put the cursor in the first column, as the VT102 and xterm do.
  tmux leaves the column alone, which is the one place where
  `tmux-reference.sh` and miniterm disagree about a code both implement.
  vim and less position the cursor again afterwards, so they see no
  difference either way. There is no xterm on the development machine to
  check against; this follows the VT102 manual.
- A new window size makes the region the whole screen again.

**Lines that scroll off the top are kept, the last 10000 of them, and the
window can look back at them.** `screen.c` holds three things: the grid the
shell writes on, the scrollback above it, and the view, which is how many
lines above the grid the window is looking. Programs only ever see the
grid: the cursor, the scroll region and every escape code work on it
exactly as before, wherever the view is.
- The view stays where it was put. While it is scrolled back, each line
  that enters the scrollback pushes the view's distance from the bottom up
  by one, so the same lines stay in the same rows while output pours in
  below. Only when the view is on the oldest lines and they are dropped to
  make room does it move on, with what is left. Typing takes the view back
  to the bottom, because what is typed should be in sight; new output never
  does.
- Shift+PageUp and Shift+PageDown move the view by a page less one line,
  so the last line read is still there to read on from. A notch of the
  mouse wheel is three lines. `app.c` takes these before the key reaches
  `input.c`, so the shell is not told; plain PageUp and PageDown go to the
  program as before. The wheel goes to a program that has asked for the
  mouse (see "The mouse belongs to the program that asks for it"), and
  on the alternate screen it is sent as arrow keys.
- A line is kept when it leaves the top of the grid by scrolling: a line
  feed or a wrap on the last row of the scroll region, IND, NEL and SU,
  when the region starts at the first row; and when the window loses rows.
  Lines that are deleted (DL), erased (ED 2, as `clear` sends), or scrolled
  out of a region that starts further down are not kept: they did not
  scroll off the top of the screen. This is xterm's rule as remembered,
  with no xterm here to check; whether xterm keeps what SU pushes out is
  the least certain part. ED 3 empties the scrollback, which is xterm's
  code for it; `clear` sends it after ED 2.
- A kept line is a copy of its cells without the blank cells in the
  default style at its end, as wide as the window was when it left. So
  ten thousand short lines cost little (a cell is 24 bytes; lines of 80
  characters all kept come to about 19 MB). A window made narrower shows
  the start of a kept line, and all of it again when widened. Text is not
  wrapped anew when the width changes, and a window made taller gets
  empty rows at the bottom, not lines back from the scrollback; both are
  unticked in `FEATURES.md`.
- The kept lines live in a ring: when it is full the oldest slot is
  written over, and nothing is moved.
- The renderer and the script commands read the view through one function,
  `screen_view_row`, so a picture or text saved while scrolled back is
  what the window shows. A row of the view that shows a kept line never
  needs drawing again until the view moves; that is why a flood of output
  under a scrolled-back view redraws nothing.
- There is no alternate screen yet, so full-screen programs draw on the
  same grid and what they scroll off the top is kept like anything else.

**The scrollbar is a strip beside the grid, six font pixels wide.** The
window is that much wider than its columns need, so `-g 80x24` gives the
shell 80 columns, and a window of a given width has the columns that fit
left of the strip. Cells are never drawn on it.
- The thumb says two things. Its height is to the strip's as the window's
  rows are to all lines, kept ones and the grid's: a short thumb is a long
  scrollback. Its place is the view's place among them: at the bottom
  while the view is where the shell writes, at the top when the oldest
  kept line is in the first row. With nothing kept it fills the strip.
- It is never shorter than twelve font pixels, so that it can be seen and
  taken hold of. With ten thousand lines kept the true height would be
  under a pixel in an 80x24 window; the place stays exact, the height then
  only says "a lot".
- Dragging the thumb moves the view: the thumb's top edge follows the
  pointer from where it was taken hold of, and the view is the one that
  place stands for (`render_scrollbar_view`, the reverse of
  `render_scrollbar`). In a small window one pixel is many lines, 27 with
  a full scrollback at 80x24; the keys and the wheel are for the lines
  between. A click on the strip above or below the thumb moves a page,
  as Shift+PageUp and Shift+PageDown do; holding the button does not
  repeat it. A press on the strip never starts a selection.
- `render.c` knows where the thumb is and draws it; `app.c` asks it the
  same when the mouse comes. The strip is drawn again only when the
  thumb's pixels change, and the whole height of the window then counts
  as changed.
- Every saved picture has the strip in it. When it was added, each
  picture already kept in the repository was made again and compared
  with the old one: the same pixel for pixel where the old one had
  pixels, and only the strip's two colours in the six columns added.

**A selection is a stretch of text, not an area of the window.** It runs
from one place in the text to another, and a place is a line number and a
column. Lines are numbered from the first line the terminal ever showed,
and a line keeps its number as it moves up the grid and into the
scrollback: the grid's first row is line `scrolled_off`, the count of lines
that have left the top. So nothing has to be done to a selection when
output arrives or the view moves; the renderer asks which columns of each
row of the view are selected and gets the right answer wherever the text
now is.
- A selection is given up as soon as any of its text changes: a character
  written over it, an erase, an insert or delete that moves it, lines moved
  in the grid other than by scrolling off the top, a new window size.
  `screen.c` checks this at each place where cells change, by cell, so
  that output next to selected text, or on the same row beside it, leaves
  it alone.
- Losing its first line from a full scrollback is such a change, and the
  selection is given up whole, not cut down to the lines that are left.
  What would be left is not what was selected, and Ctrl+Shift+C would
  copy something else than was chosen. With the view on the oldest lines
  this is the case that shows: the view moves on as lines are dropped, so
  the rows where the selection was hold other lines, and nothing in them
  may stay marked. A drag that is still going on when the line of its
  press is dropped ends there (`select_move`); otherwise it would go on
  from a place that no longer exists, to whatever is under the pointer.
- Columns are the edges between cells, not the cells. The edge nearest to
  the pointer counts, as in a text editor: a drag that starts in the left
  half of a letter takes the letter in, one that starts in its right half
  begins after it, and a press and release in one place selects nothing.
- The newline at the end of a line is selected by going past the end of
  its text. A place in the blank rest of a row is moved to "past the end",
  so the rest of the row is highlighted whole and the copied text has the
  newline; a selection that stops at the last letter has none. A triple
  click takes the newline, so pasting a line into a shell that does not
  ask for bracketed paste runs it. xterm does both by default, from
  memory.
- A row that ran over the right edge and the row it ran on into are one
  line (the `wrapped` mark of section 1): no newline is copied between
  them, a word across the wrap is one word, a triple click takes all its
  rows. For this a kept line that is wrapped keeps the blanks at its end.
- A word is a run of letters, digits, characters outside ASCII and
  `-_.,/~:@%+=?&#`, which makes a path, an option or a web address one
  word. Blanks select as a run; any other character alone.
- With the button down, the wheel still moves the view, and the selection
  then reaches to the text that has come under the pointer. That is how
  more than a window of text is selected. Dragging past the top or bottom
  edge does not scroll by itself.
- Shift and a click carry the selection on to the pointer. The end of
  the selection nearer to the click moves there, the other stays: past
  either end that makes it longer, inside it shorter. It goes by
  characters, words or lines, whichever the selection was made by, and
  the pointer can drag on from there. `app.c` knows Shift is held from
  the key events it has seen, with SDL's own idea of the keyboard as a
  second opinion; mouse events do not say.
- Selecting and copying are two things, as in xterm. X programs share
  two texts: the primary selection, which is whatever was selected last,
  and the clipboard, which is what was copied on purpose. Letting go of
  the button gives the selected text to the primary selection only, so
  that looking at a word does not cost what was copied in another
  program. Ctrl+Shift+C copies the selection to the clipboard; with
  nothing selected it leaves the clipboard alone. The middle button
  pastes the primary selection, Shift+Insert and Ctrl+Shift+V the
  clipboard; plain Insert still goes to the program. These keys are the
  terminal's and are not sent on: Ctrl+Shift+C is not Ctrl+C. SDL speaks
  the X selection protocol; `app.c` only hands it the text and asks for
  it back.
- Pasted text is sent as if typed, with three changes (`input_paste`): the
  end of a line is sent as Enter sends it, CR; control characters other
  than tab are left out, so that text from a web page cannot press Ctrl+C
  or send an escape sequence; and when the program has asked for it (mode
  2004, the first DEC private mode `term.c` acts on), the text goes
  between `ESC [ 200 ~` and `ESC [ 201 ~`. Leaving out the control
  characters is also what keeps pasted text from containing the end mark
  and running what follows it as typed.
- Every change of the selection draws all rows again. That is a few
  hundred cells per movement of the mouse and keeps the dirty flags for
  what the shell does.
- The mouse selects unless a program has asked for it; see the next
  point.

**The mouse belongs to the program that asks for it.** vim with `set
mouse=a` asks (modes 1000 and 1002, and 1006 for the form), and from then
on what the mouse does in the window is sent to it and miniterm does
nothing with it itself: a click puts vim's cursor on the cell, a drag is
vim's Visual mode, the wheel scrolls vim's file. `term.c` keeps which of
the three modes is in force and whether the SGR form was asked for,
`input_mouse` makes the bytes, and `app.c` decides for each event whose it
is.
- Three modes, one setting. 1000 reports buttons going down and coming
  up, and the wheel as two buttons that are only pressed; 1002 adds the
  pointer's way while a button is down; 1003 adds it with no button
  down. Each takes the place of the one before, and switching any off
  switches reporting off. A movement is reported when the pointer has
  come to another cell, not for every pixel.
- Two forms. With 1006, `ESC [ < b ; column ; row M`, or `m` when the
  button comes up, in digits. Without, `ESC [ M` and three bytes, each
  32 more than its number, in which a button coming up is "button 3" and
  a column or row past 223 does not fit; there nothing is sent. vim,
  and most programs written since, ask for 1006.
- Shift keeps the mouse for miniterm, as in xterm: with it held a drag
  selects, a click carries the selection on, the middle button pastes
  and the wheel moves the view, whatever the program asked. So Shift is
  never reported; left Alt and Ctrl are (8 and 16 added to the button).
- A view that is scrolled back keeps the mouse for miniterm as well. The
  lines in the window are then not the ones the program is drawing on,
  so a click would be reported for a cell that shows something else.
  The wheel moves the view there, which is also the way back down. This
  is miniterm's own rule, not xterm's. It can only matter on the shell's
  screen; the alternate screen has nothing to scroll back to.
- A press that was reported has its release reported, whoever has the
  mouse by then, unless the program has stopped asking altogether; and
  a press that began a selection ends it. So a button never comes up in
  a program that did not see it go down.
- The scrollbar is not part of the grid: a press on it is miniterm's.
- Not there and not planned: modes 9 and 1001 and the forms 1005 and
  1015. They are skipped.

**On the alternate screen the wheel is arrow keys.** less does not ask
for the mouse, and on its screen there is nothing kept for the wheel to
move the view through, so the wheel did nothing there. Now a notch is
sent as three Up or three Down keys while the alternate screen is in use
and no program has the mouse. Three, because that is how far a notch
moves the view on the shell's screen, so the wheel feels the same in
`less file` as after `cat file`. The keys have the form the program set
for the arrow keys (`ESC O B` for less, which knows no other). vim without
`set mouse=a` moves its cursor by them, as it does in other terminals.
- xterm has this as alternate scroll, mode 1007, which a program can
  set and reset; that works here too. In xterm it is off until asked
  for, from memory. Here it is on from the start: the programs it is
  for are the ones that ask for nothing.
- The order for a turn of the wheel: a program that has the mouse gets
  it as a button; else on the alternate screen it is arrow keys; else
  it moves the view. With Shift held, or while the left button is down
  on a selection, it is always the view's, which on the alternate
  screen means it does nothing.
- A program that is on the alternate screen and reads lines, not keys,
  sees the arrows as typed text. That is the price, and the reason for
  mode 1007.
- top is on the shell's screen, so the wheel scrolls back there.

**One saved cursor for each screen.** DECSC/DECRC and SCOSC/SCORC share
it. It holds the position, whether a wrap was owed, and the colours and
attributes in force; restoring when nothing was saved goes to the top left
corner, and on a screen that has shrunk since, to the nearest place that
still exists. When rows are lost from the top it goes up with its line.

**Two screens, and the one in use is always `term.screen`.** A program
that fills the window asks for the alternate screen when it starts and
for the first one again when it ends (`ESC [ ? 1049 h` and `l`); that is
how vim and less leave the shell's screen as they found it. `Term` holds
two `Screen`s, `screen` and `other`, and changes screens by swapping the
two structs. Everything else in the program reads `term.screen` and never
learns that there are two: the renderer, the selection, the scripts and
the scrollbar work on the alternate screen without a line of their own.
The alternate screen is an ordinary `Screen` whose scrollback holds no
lines, so nothing a program scrolls off it is kept, the view cannot move,
and the scrollbar's thumb fills its strip.

What belongs to the terminal and not to either screen is copied across
when they are swapped (`screen_hand_over`): where the cursor is, whether
it is shown, the pen and the scroll region. That is xterm's division, and
tmux has the same one for the scroll region, which was tried. Each screen
keeps its text, its scrollback and its saved cursor. The three numbers
differ as in xterm: 47 only swaps; 1047 blanks the alternate screen on
leaving it; 1049 saves the cursor on the way there, blanks the alternate
screen, and restores the cursor on the way back. 1049 off on the first
screen does nothing, so that a program which says it without having gone
there cannot move the shell's cursor. A selection is given up when the
screens are swapped, and a drag in progress ends: the text it began on is
no longer in the window. A new window size resizes both screens, the one
put aside like the one in use, so the shell's lines that no longer fit
go to its scrollback while vim is on the other.

top does not ask for the alternate screen, here or in any terminal, and
miniterm does not guess: top draws on the shell's screen.

**Every cell carries its own colours and attributes.** A colour is the
default, a palette index, or red, green and blue; `screen.c` stores what
the program asked for and `render.c` decides what it looks like: xterm's
sixteen colours, the 6x6x6 cube and the greys. So a later change of the
palette or the default colours needs no change to the screen.
- SGR is read in `term.c`. Colours come with semicolons (`38;5;N`,
  `38;2;R;G;B`), as almost every program sends them, or with colons, as the
  standard has it. A colour that is cut short or out of range sets nothing.
  Numbers that mean nothing here are passed over and the rest of the
  sequence still counts.
- Erased cells, and blank cells that scrolling, IL, DL, ICH and DCH bring
  in, take the background colour in force and nothing else. `TERM` promises
  this ("bce"), and programs that paint a whole row by setting a background
  and erasing to the end of the line depend on it.
- One blank row does not take that colour: the one that comes in when a
  character wraps at the right edge of the last row and the screen
  scrolls for it. A program that scrolls says so, with a line feed or a
  scroll code, and has set the colour the new row is to have; vim with a
  coloured background scrolls that way. A program that prints a line in
  a colour does not know where the line will wrap, and with the colour
  in the new row a long red line in a build log was followed by red to
  the end of the next row. xterm colours the row in both cases; VTE,
  from memory, makes the same exception. The line feed keeps the
  colour, so a program that sends its newline before it resets the
  colour still leaves it on the next row.
- There is one font, so the attributes are made from it. Bold draws every
  pixel twice, the second time one to the right. Italic pushes the top of
  the glyph one pixel right and its foot one left. Dim is the text colour
  half way to the background. Underline is a line two rows under the feet
  of the letters. Bold does not switch to the bright colours, as xterm does
  by default for the first eight.
- The cursor is the cell with its two colours swapped, after reverse has
  had its say. That is the block; see the next point for the others.

**The cursor looks as the program asks.** DECSCUSR (`ESC [ n SP q`)
chooses between a block, an underline and a bar, each blinking or not;
vim is told in its settings to send it when it changes mode. `screen.c`
keeps the shape and whether it blinks, `render.c` draws it.
- The underline is the last two rows of the cell and the bar its first
  two columns, drawn in the cell's text colour over whatever of the
  character is there. Two font pixels, not one: an underline of one row
  could be taken for an underlined letter, whose line is the row above,
  and a bar of one column is hard to find. The price is that a bar
  touches the stem of a letter that starts at the cell's left edge.
- The shape belongs to the terminal, like whether the cursor is shown:
  it goes along when the screens are swapped, saving and restoring the
  cursor does not touch it, and it stays when the program that set it
  quits without setting it back, as in any terminal. A full reset makes
  it a block again.
- 0 means the cursor as it is before anyone asks, which here is a block
  that does not blink. People put `ESC [ 0 SP q` in their settings to
  get their usual cursor back.
- Blinking is the one thing for which miniterm wakes without an event.
  The main loop asks how long until the cursor changes and sleeps no
  longer than that, and only while a cursor that blinks is in the
  window; `app.c` tells the renderer whether it is in its dark half, and
  the renderer then draws the cursor's row and nothing else. A cursor
  that does not blink, which is every cursor until a program asks,
  costs nothing.
- The blinking starts over, with the cursor shown, at every key and
  every piece of output. A cursor that is dark at the moment it moves
  is a cursor one cannot follow.
- Mode 12, the older way to ask for blinking, is not acted on. vim
  sends `ESC [ ? 12 h` when it starts and `l` when it quits, as a
  recording of its output shows (the terminal description has the mode
  in its string for a "very visible" cursor), so every vim would blink.

**REP repeats only what was printed last, and writes the copies like
typed characters.** After a control character or any other sequence there
is nothing to repeat, which is the reading of the standard that cannot
surprise: the terminal description sends the character and REP right after
it. The copies take the style in force and wrap at the right edge. tmux
repeats ASCII characters only and stops at the end of the line; xterm is the
model here, from memory, with none on this machine to check.

**Six questions are answered so far. Two are the default text and
background colour** (OSC 10 ; ? and OSC 11 ; ?). The answer has xterm's
form, `rgb:`
with four hex digits per colour, and ends the way the question ended, BEL
or ST. `term.c` is told the two colours by the app, which has them from the
renderer. vim asks for the background at start; without an answer it
assumes a white one and picks colours that are hard to read on ours.

**The other two are "which terminal is this"** (DA1, `ESC [ c`, and DA2,
`ESC [ > c`), and the answers are xterm's kind of answer without claiming
to be all that xterm is.
- DA1 lists what a terminal can do. Today's xterm says it is a VT420
  and lists a dozen things, among them rectangular editing and selective
  erase, which miniterm does not have and a program could then use. So
  the answer is the one xterm gives when it is set up as a VT100,
  `ESC [ ? 1 ; 2 c`, "VT100 with advanced video", which promises nothing
  that is not here. tmux, asked on this machine, says `ESC [ ? 1 ; 2 ; 4 c`:
  the same, and a 4 for the pictures it can show. (To the second
  question it says `ESC [ > 84 ; 0 ; 0 c`, a kind of its own.)
- DA2 is three numbers: the kind of terminal (0, the VT100 again), a
  version, and 0. Nobody reads the version for its own sake. Programs
  compare it with the xterm patch in which something they want
  appeared, so the number says "at least as good as xterm at that
  patch" for whatever each program checks, and no number is right for
  all of them. 277 is the patch from which vim takes the SGR mouse to
  be there, the newest thing miniterm has that a program is known to
  key on this number; a lower one could talk a program out of it.
- What it changes was tried with vim, by giving it each of several
  answers and recording what it sent next. With no answer, or version
  95, nothing; with 276, 277, 279 or 370 it asks for ten of the
  terminal's names for keys and colours (`DCS + q`), which are not
  answered and which it does without. Its
  mouse setting stayed `sgr` with every answer tried, and its pictures
  in the tests did not change.
- The answers go the way the colour answers go, as if typed. A question
  that no program is waiting to read the answer to therefore leaves the
  answer on the command line: `1;2c` at the prompt after a binary file
  on the screen, which xterm users know. The question is three bytes,
  so noise does contain it: 27 times in 64 MB of random bytes. No
  answer has a line end in it, so nothing runs by itself, and the
  `stress-*` scripts press Ctrl+U before the command that follows
  their noise.

**The window is called what the program in it says.** A program names
the window with OSC 0 or OSC 2 and a text: bash from its prompt on most
systems (`\[\e]0;\u@\h: \w\a\]` in `PS1`), an editor after its file.
`term.c` keeps the title, `app.c` gives it to the window. Until a program
sets one the window is called `miniterm`.
- The title is the terminal's, in `Term`, not a screen's and not the
  app's: both screens have the same one, and when there are tabs each
  has its own and the window shows that of the tab in front.
- It goes on the window as often as the window is drawn, not as often as
  it is set. A loop that set 200000 titles in 2.4 seconds changed the
  window's name 242 times, counted on the display, and the last one was
  the one that stayed. `app.c` compares what the window is called with
  what the terminal wants each time it is about to draw, and keeps no
  state of its own.
- What the window system is given is UTF-8 and nothing else. A byte that
  is not part of a well-formed character becomes U+FFFD, as on the
  screen; control characters are left out; a title longer than 1023
  bytes is cut at the end of a character.
- An empty title is no title, and the window goes by its own name again.
  xterm shows an empty title bar there, from memory; a window without a
  name is hard to find in a list of windows.
- OSC 0 is "the icon's name and the title". There is no icon to name, so
  it is the title, and OSC 1, the icon's name alone, is skipped.
- A title can be put away and taken back (`ESC [ 22 ; 0 t` and
  `ESC [ 23 ; 0 t`, with 2 or nothing for the 0). vim does that around
  its own title when it is told `set title`. Without it, tried: the
  window was still called "Thanks for flying Vim" at the shell's prompt
  afterwards, which vim sets on its way out before it asks for the old
  title back. Ten are kept and an eleventh pushes the oldest out; ten
  is xterm's number, from memory.
- The title cannot be read back. xterm answers `ESC [ 21 t` with the
  title, as if typed, and that is left out on purpose: a file shown with
  `cat` could set a title and then ask for it, and so type a command at
  the prompt. In xterm it is off unless switched on, from memory, for the
  same reason.
- A full reset leaves the title and the ones put away alone, as it
  leaves the window alone.
- SDL writes the title into both of the window's properties,
  `_NET_WM_NAME` and the older `WM_NAME`, the second as UTF-8 too
  although its type says Latin-1. A program that reads the old one by
  the rules shows an é as two characters. Window managers read the new
  one.
- The helpers in `tests/e2e/` find the window by the name `miniterm`, so
  they look for it before a program in it has set a title.

**Tabs are terminals that share the window.** Ctrl+Shift+T starts the
user's shell on a pseudo-terminal of its own, with a terminal of its own
to draw on: two screens, a scrollback, a title, a selection. `app.c`
keeps the tabs in a list and knows which one is in front. Everything that
used to read "the terminal" reads the one in front, and nothing below
`app.c` knows there are several: the renderer is handed a screen, the
scripts look at one, the window has the title of one. (A tab can be split
in two since; what is said here of a tab's shell and terminal is then true
of each pane. See "Panes are terminals that share a tab".)
- The tab bar is there while there is more than one tab. With one tab
  miniterm looks and behaves as it did, and every picture kept in the
  repository is unchanged.
- The bar takes the top row of cells and the window keeps its size, so
  every tab has a row less while the bar is shown, and the shells are
  told. The other way, a window that grows by the bar's height, keeps the
  rows `-g` asked for, as the scrollbar keeps the columns; but a window
  manager need not let a window grow (a maximised or tiled one cannot),
  and then the grid would lose the row anyway, sometimes and not always.
- The bar is one cell high, so that it costs exactly one row, and is
  drawn by `render.c` above the grid and the scrollbar, which both start
  below it. The tabs share its width equally. A tab's name starts half a
  cell in and is cut where its tab ends. It is drawn as the screen draws
  text: a wide character takes the room of two cells, a combining mark
  goes on the letter before it, and a wide character that does not fit
  whole ends the name. The tab in front has the
  screen's colours, so that it reads as part of the screen below it; the
  others are grey.
- A tab is called what its program called the window (see the point
  before this one), and until then by the command it runs: `bash`.
  Output of a tab that is not in front can change its name, so any
  output asks for a draw; the bar is drawn beside the picture and copied
  in only when it differs from what is there, and then only its rows go
  to the window.
- Ctrl+Shift+T is the terminal's own key, like Ctrl+Shift+C and
  Ctrl+Shift+V, and is not sent to the program, which used to get Ctrl+T
  for it.
- Ctrl+Tab and Ctrl+Shift+Tab go to the next and the previous tab, round
  at the ends. A terminal has nothing to send for these but what Tab and
  Shift+Tab send, so no program loses a key it could tell from another.
  Other terminals use Ctrl+PageUp and Ctrl+PageDown; here those go to
  the program with their modifier, and vim changes its own tabs with
  them. While there is one tab the two keys are Tab and Shift+Tab as
  before. A click on a tab brings it to the front as well.
- A new tab runs the user's shell (`SHELL`, as the first tab does
  without `-e`), not the command `-e` named: `miniterm -e top` and
  Ctrl+Shift+T is a shell beside top, not a second top. It goes to the
  end of the bar and comes to the front. It starts in the folder
  miniterm was started in.
- A tab goes when its shell exits, and the tab to its right comes to the
  front, or the one to its left when it was the last. When the last
  tab's shell exits the window closes, as before. There are 32 tabs at
  most; Ctrl+Shift+T does nothing after that.
- Ctrl+Shift+W closes the tab in front, which is gnome-terminal's and
  Konsole's key for it. Every pane of the tab is hung up on in the way
  all of them are when the window closes: the terminal is closed, the
  shell is sent SIGHUP, and a shell that is still there half a second
  later is killed. In the only tab the key closes the window, as its
  close button does, and the exit status is 0. The keyboard says a held
  key again and again, and only the press itself counts: otherwise a
  long press would go through the tabs behind and take the window. The
  key is not sent on, since for a program it would be Ctrl+W, which
  takes a word off the line.
- The key asks first when the tab has something to lose: a vim with
  unsaved text gets SIGHUP like the rest. What counts is any process in
  the session of a pane's shell other than the shell itself, read from
  `/proc` when the key is pressed (`pty_others`). That takes in the job
  in front, jobs in the background and stopped ones, so a vim put away
  with Ctrl+Z is seen, which asking the terminal for its foreground
  group alone would miss. A pane's own program counts too when it is no
  shell, by its name: the user's shell, `sh` and what `/etc/shells`
  lists are shells; `-e top` is not, nor is a shell that has become
  another program with `exec`. Without `/proc` only the foreground
  group can be asked for, and the name is not known.
- The question is a notice: the last row of the focused pane in colours
  of its own, drawn by `render.c` over whatever the screen has there,
  as the search box is. It names one program, the one the keyboard goes
  to in the focused pane if there is one, and says how many more there
  are. The row is as wide as the pane, so the notice comes in four
  wordings and the longest that fits is shown; a pane of 19 columns
  gets `Close? (y/n)`. With one tab it says "window". While it asks,
  the question has the keyboard: y closes, n and Escape keep, and every
  other key is dropped, Enter and Ctrl+Shift+W among them, so that a
  line typed blind after a slip of the hand answers nothing. Enter is
  not yes for the same reason. Going to another tab takes the question
  back. The answer is for what ran when it was asked: a program that
  ends meanwhile leaves the question standing. The window's close
  button, Ctrl+D and `exit` do not ask.
- When the shell for a new tab cannot be run, the reason goes to
  standard error and the window stays as it is. The first tab's command
  is still tried before any window opens.
- The mouse on the bar is the terminal's, whatever a program has asked
  for. When another tab comes to the front while a button is down, the
  drag ends where it is: a selection stays as far as it had got, and a
  program that was told of the button going down is told that it came
  up.
- One helper thread for each tab. Its wake-up event carries a number
  that no other tab ever gets, so an event from a tab that has been
  closed since finds nothing and is dropped.
- The word that a child has exited is one for all tabs: one signal, one
  pipe. Whoever reads the pipe empties it, so when it has been read
  every tab's shell is asked whether it is still there, not only the
  tab whose helper woke first. Otherwise a tab whose shell left a
  program behind on its terminal would stay open, since its terminal
  does not close. `tabs.script` has that case.
- The shell of a later tab is started while the process has threads and
  a connection to the display. Two things follow. Between being copied
  and running the shell, the child allocates nothing, since another
  thread may have been in the middle of allocating when the copy was
  made: its environment is put together before. And every descriptor
  has to close by itself when the shell starts. miniterm's own are all
  marked so; SDL's and Xlib's are too on this machine, where the shell
  of a new tab has its terminal and nothing else (`real-tabs.sh` looks).
  On a desktop with an input method or a sound server running, that is
  not known.

**Panes are terminals that share a tab.** Ctrl+Shift+E splits the tab in
front: the user's shell starts in a second pane to the right of the first.
What a tab used to be, a shell with its pseudo-terminal, terminal, helper
thread and mouse state, is now a pane, and a tab is a row of panes and the
number of the focused one. Everything that reads "the terminal" reads the
focused pane of the tab in front: the keyboard, the window's title, the
tab's name, the scripts.
- Side by side, two at most, equal widths. That is the smallest thing
  that is a split; a row of panes is kept as a list, so that more is a
  matter of layout and not of what a pane is. A window of 80 columns
  becomes two panes of 39.
- The renderer draws views. A view is the part of the buffer one screen
  is drawn in, and what was last drawn there: the cursor's cell and
  shape, the scrollbar's thumb. Before, the renderer kept those for the
  one screen it drew. A view knows that it is the first or second of two
  and works out its pixel columns from the buffer's width, the same way
  the tabs share the bar, so nothing has to be told when the window is
  resized. A view alone has the whole width, and then every pixel is
  where it was before there were views: the pictures kept in the
  repository are unchanged.
- Each pane has its own border and its own scrollbar, on its right. The
  left pane's scrollbar is what parts the two, so there is no line
  between them, and each pane's scrollback is reached where it is.
- Which pane is focused has to show without a program's help, and when
  neither has a cursor to show. The pane that is not focused draws its
  cursor as a hollow box, as xterm does in a window that is not typed
  in, and does not blink it; and the thumb of its scrollbar is darker,
  which is there to see when the cursor is hidden. On a wide character
  the box is as wide as the character, like every cursor: one box round
  both cells. The text is not
  dimmed: a pane that is being read while the other is typed in should
  read as well as before.
- When something makes every view draw itself anew (a resize, the tab
  bar, another tab in front), the renderer counts it, and a view draws
  all of itself when its count is behind. A flag that the first view to
  be drawn clears would leave the second one stale.
- Alt+Left and Alt+Right give the focus to the pane on that side, as in
  Terminator, Tilix and Windows Terminal. They are sent to programs
  otherwise (`ESC [ 1 ; 3 D`), so they are the terminal's only in a tab
  that is split, as Ctrl+Tab is only with more than one tab; at the end
  of the row they do nothing rather than be sent after all, so that a
  key does one kind of thing for as long as the tab looks the same.
  Ctrl+Shift+E is Terminator's key for this split.
- A button that goes down in a pane gives it the focus and then does
  there what it does: starts a selection, takes the scrollbar's thumb,
  pastes, or is told to a program that asked for the mouse. So a drag
  always belongs to the focused pane, and when the focus leaves a pane
  with a button down the drag ends as it does when another tab comes to
  the front. The wheel is the exception: it scrolls the pane under the
  pointer and leaves the focus alone, as wheels do everywhere, unless
  the focused pane is in the middle of a drag.
- A new pane runs the user's shell, like a new tab, and starts like one:
  the pane that is there is made narrow first, so that the new shell
  starts at the size it is going to have, and if the shell cannot be run
  the first pane gets its width back and the reason goes to standard
  error.
- A pane goes when its shell exits. The other has the tab to itself
  again and the focus. A tab goes with its last pane, the window with
  the last pane of all.
- A script reads the focused pane and counts rows and columns in it,
  and its wheel is turned over it. `resize` asks for the window in which
  the focused pane has the grid it names.

**A search is a box that selects what it finds.** Ctrl+Shift+F opens a
search box over the focused pane. What is typed into it is looked for in
the pane's text, the kept lines and the grid, from the last row of the
window upwards; the view goes to the nearest hit, and the hit is selected.
`search.c` finds the place and keeps what the box holds, `render.c` draws
the box, and `app.c` gives the box the keyboard while it is open.
- The hit is the selection. A selection is already a stretch of text that
  stays on its text while output arrives and the view moves, is drawn with
  its colours swapped, and is given up when its text is written over,
  erased or dropped from the scrollback; a hit needs all of that, so it
  is not a second thing with the same rules. Ctrl+Shift+C copies it, and
  it is still selected when the box is closed. The price: searching gives
  up what was selected before, and a hit looks like a selection, not like
  a mark of its own. GNOME Terminal shows its hits the same way, from
  memory. The primary selection is not given the hit; that is for what
  the mouse selects.
- "Above" is counted from where the search stands, a place in the text:
  the end of the window's last row when the box opens, so a hit that is in
  the window comes before one further up, and a box opened while the view
  is scrolled back looks up from what is being read. A hit is the nearest
  that begins at or before that place. Enter (or Up) goes to the next hit
  further up and Shift+Enter (or Down) to the next one down, and the
  search stands at the hit it went to. Typing more looks from there
  again, so a hit that still fits the longer text stays and the search
  does not fall back to the bottom; Backspace does the same with the
  shorter text. At the last hit in either direction the hit stays: the
  search does not go round.
- The view moves only when the hit is not in the window, and then so far
  that the hit is in the middle row, with what stands before and after
  it. A hit that is in the window is selected where it is.
- A line that ran over the right edge is searched as the one line it is,
  so a hit can begin in one row and end in the next (the `wrapped` mark
  again; when two rows stop being one line is under "Two rows are one
  line until a program paints over the second"). A text does not reach
  from one line into the next, and the blanks after the end of a line
  are not text. A kept line that is wider than the window is shown
  without its end, and the search looks at what is shown: the row after
  it does not follow on from it.
- Small letters match capitals as well, until a capital is typed: then
  the text matches as written. So `error` finds `Error` and `ERROR`, and
  `Error` only itself. This is what less does with `-i`, and Alacritty
  by itself, from memory. Only A to Z have two cases here; a character
  outside ASCII matches itself.
- What is typed is compared with the characters of the line, not with
  its cells. `join` puts a wide character into the line once, each mark
  after the letter it is on, and remembers for each the cell it is in;
  the cell left empty at the right edge where a wide character did not
  fit is not in the line, so a hit goes across it. A hit is whole
  cells: it begins with a cell's character and ends with the last mark
  of one. So `cafe` does not find `café`, however that is written, a
  mark alone finds nothing, and the hit can be selected as it is, since
  a selection never ends inside a cell. Nothing is normalised: a letter
  with a combining accent and the one character Unicode has for the two
  do not find each other, as on the screen.
- In the box the text is laid out as on a screen (`render_view_search`):
  a wide character has two cells, a mark is drawn on its letter, two to
  a letter, and when there is more text than room, the room begins with
  a whole character. Backspace takes a letter with its marks, as bash
  does at its prompt.
- The box is over the text, not beside it: 24 cells at the right end of
  the pane's first row, in a colour of its own, and in another when the
  text is not found. A row of its own, as the tab bar has, would take a
  row from the shell every time a search begins: the shell is told, a
  line can leave the top for it, and a screen that gets the row back
  gets it empty (text is not brought back from the scrollback).
  What the box covers is still there, and is drawn again when the box
  goes. When the hit itself is in the first row under the box, the box is
  drawn over the last row instead; `render.c` decides that from the
  selection, each time it draws.
- While the box is open the keyboard is the box's and nothing typed
  reaches the shell: text goes into the box, the keys that paste the
  clipboard paste its first line there, and a key that is not text and
  means nothing to the box does nothing. The screen's cursor shows that
  as it does in a pane that is not focused, as a hollow box that does not
  blink. The terminal's own keys still work: the ones for tabs, panes,
  copying and scrolling the view, and the mouse does what it did.
  Escape closes the box; the view stays where the search left it, to be
  read, until something is typed.
- The box belongs to its pane, like the selection. It stays open when the
  focus goes to another pane or tab and has the keyboard again when the
  focus comes back.
- When a program changes screens under an open box (vim starts or quits),
  the same text is looked for on the screen now shown, from its last
  row. The alternate screen has no kept lines, so there the search is of
  what the window shows.
- What is found is found at the moment of the key. Output that arrives
  later is not searched until the next key, and the search stands where
  it stood: lines that came after the box was opened are below it, to be
  reached with Shift+Enter.
- Looking through ten thousand kept lines for a text that is nowhere
  takes four to five milliseconds on the development machine, measured;
  that is the most a key in the box can cost.

**A web address is underlined while the pointer is over it.** That is all
so far: nothing opens, and the pointer keeps its shape. `url.c` says which
address a cell is part of, `app.c` asks it for the cell under the pointer,
and `render.c` draws the line.
- What an address is, is a guess, and the same guess other terminals
  make. It begins with `http://`, `https://`, `ftp://` or `file://`, in
  either case, where that does not follow on from a letter or a digit
  (`xhttps://` is the end of a word; `git+https://` and `url=https://`
  begin an address after the sign). It goes on through the characters an
  address is written with, the letters and digits of ASCII and
  ``-._~:/?#[]@!$&'()*+,;=%``, so a blank, a quote, an angle bracket or a
  character outside ASCII ends it, and a letter with a combining mark on
  it is such a character: `url.c` reads the mark for the cell, not the
  letter. Then what is more likely to belong to
  the sentence is taken off its end again: any of `.,;:!?'`, and a
  closing bracket that has no opening one in the address, so that
  `(see https://en.wikipedia.org/wiki/X_(y))` gives the address with
  `_(y)` and without the last bracket. A scheme with nothing after it is
  no address.
- Where one address has another in it (`?u=https://...`), the first place
  an address begins is where it begins, wherever in it the pointer is:
  one line for the whole of it.
- Not addresses: `www.example.com` and `example.com/x` without a scheme,
  `mailto:`, and file names. And nothing is taken from a program that
  says itself what is a link (OSC 8); `term.c` does not know that code.
- A line that ran over the right edge is one line here too
  (`screen_runs_on`, which the search now shares): the address is found
  from any of its rows and underlined in all of them. That holds on
  the alternate screen for a program that lets its lines run over the
  edge, as less does. An address that a program broke into rows itself
  is two texts, and the first of them is underlined alone if it still
  looks like an address: vim places every row of a long line by the
  row's number, which is what takes the mark off (see "Two rows are one
  line until a program paints over the second").
- The run of address characters around the cell is read whole each time,
  and one line can be as long as the scrollback, so a run longer than
  2048 characters (`URL_MAX`) is given up and has no address in it.
  Measured: 1.2 microseconds for an address of 60 characters, 40 for the
  longest that is found, 10 to give up in a line of 800000.
- The line is not in the cells. A program's own underline is an attribute
  of the cell and stays when the pointer goes; this is a stretch of text
  that the view is told to underline (`render_view_link`), by line
  number and column as a selection is, drawn on top of whatever style
  each cell has. Only the rows it is in, or was in, are drawn for it.
  A cell the program underlined already looks no different.
- Which address is under the pointer is asked again after every event and
  before every picture (`point_at_links`), not only when the pointer
  moves. The text under a pointer that is still moves with output and
  with the wheel; whose the mouse is changes with Shift and with what a
  program asks for; a search box opens over the cell. Asking again is
  cheap, and remembering what could have changed is where mistakes
  would be.
- The line is for a mouse that is free to point. While a button is down
  that is selecting, holds the scrollbar or was reported to a program,
  nothing is underlined. Where the program has the mouse nothing is
  either: a click there is the program's, so an address is no more to
  miniterm than any other text. Shift held, or a view that is scrolled
  back, gives the mouse to miniterm as everywhere else (see "The mouse
  belongs to the program that asks for it"), and the line with it.
  Alacritty does the same, from memory.
- The pane under the pointer has the line, focused or not, as it has the
  wheel. An address under the search box is not pointed at; `render.c`
  says which cells the box covers (`render_search_covers`), since it
  alone knows which row the box is in.
- The pointer leaving the window takes the line away. SDL says so with
  an event of its own, and `app.c` keeps whether the pointer is in the
  window from that and from the movements it is told of. SDL 2.30 on X11
  also sends a last movement, to the pixel of the window's edge nearest
  to where the pointer went, and that pixel is always in the border or
  on the scrollbar, where no cell is; so here either of the two would
  do, and `real-url.sh` cannot tell which one did it. `url.script` sends
  the event alone.
- In script mode the display's own pointer is there too. The virtual
  display starts with it in the middle of the screen, SDL opens the
  window in the middle of the screen, and so every script begins with a
  real pointer on the cell in the middle of its window; an address
  there is underlined in the script's pictures until the script moves
  the pointer. No picture kept in the repository has one there.

**`TERM` is `xterm-256color`, ahead of the implementation.** Programs ask
`TERM` what the terminal can do. bash will only wrap a long input line, and
edit it across the wrap, on a terminal that can move the cursor up; with
`TERM=dumb` it slides the line sideways instead. So `TERM` already names the
terminal miniterm is becoming. The price, until the remaining sequences are
implemented: full-screen programs (vim, less, top) believe they are in an
xterm and use what is not there yet. They draw correctly while they run now,
but without the alternate screen what they drew stays in the window when
they quit, where under `dumb` they held back.

**The last two are where the cursor is and whether the terminal is
well** (DSR, `ESC [ 6 n` and `ESC [ 5 n`). The first is answered with the
row and column of the screen in use, counted from 1, as `ESC [ row ; column
R`; the second always with `ESC [ 0 n`, there being nothing that could be
wrong.
- The cursor's place is the grid's, not the window's: a view scrolled
  back does not change it. After a character in the last column the
  cursor has not moved on yet (see the next point), and the column
  reported is the last one.
- vim asks twice when it starts, and does not show what it learns. It
  writes a character whose width terminals disagree about and asks
  where the cursor went, then sends a string a terminal must skip and
  asks whether it moved. A recording of vim's output inside miniterm
  shows what the answers lead to: it goes on to ask whether the cursor
  blinks (`ESC [ ? 12 $ p`), which it did not ask before and which is
  not answered. Its screens and pictures in the tests are the same.
- These answers too are sent as if typed, and one that nobody reads is
  on the command line, like `1;2c` above; the question is a byte longer
  and that much rarer in noise.

**The right edge wraps like xterm.** Writing in the last column leaves the
cursor there; the move to the next line happens only when another character
is printed. Lines that were wrapped this way are marked, for selection and
reflow later, and for the next point.

**Backspace goes back up across a wrap.** From the left edge of a row that
the row above wrapped onto, BS moves to the last column of that row, and a
BS while a wrap is still owed just cancels it. A shell without a line editor
relies on this: the kernel rubs out a typed character by echoing "back,
blank, back" and knows nothing about rows, so without it the characters
before a wrap could never be erased from the screen. xterm has the same
behaviour as an option, reverse wraparound (mode 45), off by default; tmux
always behaves this way. Line editors such as bash's never send BS at the
left edge or at the right margin, so they are not affected.

**Two rows are one line until a program paints over the second.** The
`wrapped` mark says that a row ran over the right edge and goes on in the
row below; a selection, a copy and a search read the two as one line. It
is set by the character that wraps and by nothing else, and for a long
time the only things that took it off were the end of the row being
erased and the row below moving away. So a program that let a line run
over the edge and later drew something else in the lower row left two
rows that were read as one: forty zeros and `BB`, then `ZZ` drawn over the
`BB`, and a search found `0ZZ`. Now painting over the lower row parts the
two. What counts as painting is narrower than "the start of the lower row
is erased or written", and bash is why.
- bash edits a command line that takes several rows by doing exactly
  that. Its output was recorded on a pseudo-terminal 40 columns wide
  while a line was typed and edited across the edge. When the first row
  is full it writes a blank over the edge and a carriage return, so the
  mark is set and the cursor is at the start of the second row; the next
  character typed is written there, over the blank. Backspace on that
  character is a carriage return and "erase to the end of the line". A
  character put in at the start of the second row is that row written
  again from its first column. With the plain rule every one of these
  parted the rows: tried, a command line was two lines as soon as one
  character was typed past a row that was full, and copying it gave a
  line end in the middle of the command.
- What bash never does is name a row. It moves by rows (up, a line feed)
  and by columns, since it does not know which row of the screen its
  line is on; and it erases only from the cursor on. So the rows are
  parted when the start of the lower row is written, or erased from the
  cursor on (EL 0, ED 0, ECH), while the cursor is there because the row
  was named: by CUP, HVP or VPA, or by restoring a saved cursor, and not
  left since by a line feed, a wrap, a backspace or a move by rows
  (`addressed` in `screen.h`). And always when the lower row is erased
  whole or from its start to the cursor (EL 2, EL 1), which is how a
  status line is drawn again and not how a line is edited.
- What this cannot tell from bash stays one line: a program that goes
  up by rows, returns to the first column, erases from there and writes,
  as some progress displays do (`ESC [ A`, CR, `ESC [ K`, text). Nothing
  in what is sent says whether the text that follows goes on with the
  line above or takes its place.
- The other way round, a program that names the row and then goes on
  with a line that really wrapped parts it. Writing the line again
  through the right edge sets the mark again, which is what bash does
  after Ctrl+L.
- Inserting and deleting characters at the start of the lower row (ICH,
  DCH) part nothing: bash deletes there with DCH.
- xterm, from memory, takes the mark off only when the end of the row is
  erased, as miniterm used to; this goes further on purpose.

**An unterminated string is given up after a second of silence.** A window
title or device control string runs until its terminator, and a terminal
swallows everything up to there. Output that starts one and never ends it,
`cat` of a binary file for instance, would hide the prompt and everything
typed after it. So when the shell has printed nothing for one second and a
string is still open, the string is abandoned and what it swallowed is
parsed again as ordinary output: the prompt appears. tmux has a similar
timeout. The same is deliberately not done for an unfinished control
sequence (`ESC [` and no final letter): those end at the next letter anyway,
and over a slow connection a sequence cut in two by a stall would be shown
as stray characters in the middle of a full-screen program.

**A recording is what the terminal was given, and a replay gives it
again.** `term.c` changes only when one of three things is done to it:
output is fed in, the size changes, or an unfinished string is given up.
`--record FILE` writes each of them to FILE in the moment `app.c` does it
(`session.h` has the format), and `--replay FILE` does them again, to a
terminal that begins at the recorded size. The terminal a replay ends
with is therefore the one the window had, cell for cell, wherever the
reads happened to cut the output; `--replay` prints its screen with the
function a script's `text` uses.
- The sizes and the given-up strings are records of their own because no
  byte of the output says them. A string is given up by the clock, and
  the same bytes without that moment swallow everything after them.
- The times are in the file, milliseconds since the recording began,
  for one purpose: `--until SECONDS` stops the replay before the first
  record that is later than that, and the screen that is printed is the
  one the window had at that moment. The time of a record is when
  miniterm read it, so two things less than a millisecond apart can
  have the same time, and this stop is between records, never inside
  one. A replay that stops does not read on, so a file
  that is cut short or damaged later replays without complaint up to
  there. A time past the last record prints the last screen and says
  when the last record was. The file does not say when the window
  closed, so that is the most that can be said, and it tells somebody
  who is closing in on a moment how long the recording is.
- `--bytes N` is the stop inside a record: from the stop of `--until`,
  or from the start of the recording, the replay goes on through N bytes
  of output and no further. A line that is half drawn is the reason for
  the whole thing, and a program draws a line, or a screen, in one write
  that miniterm reads in one go: one record with one time. The window
  never showed that line half drawn, and the terminal went through it
  all the same.
  - The bytes are counted from a stop and not from the start of a record,
    because records are not what somebody looks for. Several can have the
    same millisecond, and where one ends and the next begins is where the
    reads happened to cut the output, which says nothing about what was
    drawn. With the stop just before a record, the count is a place in
    that record.
  - Sizes and given-up strings that the recording has before the last of
    the bytes are given to the terminal, and those after it are not:
    the terminal is as the recorded one was when it had read that byte.
    `--bytes 0` is the stop of `--until` itself.
  - A stop can fall inside an escape sequence or a character. Nothing
    special is done: the terminal is as after a read that ended there,
    which is a state it has to be right in anyway (`test_scenes.c` cuts
    every scene at every byte), with the rest of the sequence to come.
  - Asked for more bytes than the recording has, the replay prints the
    last screen and says how many there were, for the same reason as
    with a time that is too late.
- What is typed is not in the file, and neither are the terminal's
  answers to a program's questions. A replay answers nothing: there is
  nobody to answer, and what the program printed after the answer is
  recorded.
- A record of output is a line with the number of bytes, then the bytes
  untouched. They are not escaped, so they can hold anything, and the
  file can still be read with `less`. Every record is flushed when it is
  written, so a recording is whole up to the moment miniterm is killed.
- A file that ends inside a record is replayed as far as it goes, the
  bytes of a half-written record of output included, and the screen is
  printed with a message and status 1: the recording of a session that
  went down is the one somebody wants to see. A record that is not one
  ends the replay with nothing printed.
- One terminal is recorded, the one the window opens with. A second pane
  or tab has a terminal of its own, and one file holding several would
  need a replay that is told which to show.
- The file is opened after the first shell has started and closes by
  itself in every shell started later (`O_CLOEXEC`), so no program in
  the window has it.
- `--replay` goes with no other option but `--until` and `--bytes`. The size comes
  from the file, and silently ignoring `-g` would leave somebody
  wondering why the screen is not the size they asked for.

**The first shell is started before the window system.** At that point the process
has no threads and no display connection for the child to inherit. A command
that cannot be started (`-e nosuchcommand`) is reported there and then: the
child sends the reason back through a pipe that closes by itself when the
command does start, so no window ever opens for it. Exit is
noticed two ways: the pseudo-terminal closing, and SIGCHLD (through a pipe),
which also covers a shell that exits while a background job keeps the
terminal open. The shells of later tabs cannot be started that early; what
that takes is under "Tabs are terminals that share the window".

**One window, from the start.** Left to itself, SDL puts the picture on
screen through OpenGL where it can, and to do that it opens the window,
closes it and opens another. On a desktop that is a window that flashes
up; to a program that has just found the first window (`xdotool` in the
tests) it is a window that is gone when it is used. The picture is a
plain buffer that is quick to copy, so SDL is told not to
(`SDL_HINT_FRAMEBUFFER_ACCELERATION`), and the window that opens first is
the one that stays.

**No display, no run.** When SDL cannot reach a display it settles for a
driver that draws into memory, and the shell would run in a window nobody
can see until its command ends. miniterm looks at which driver SDL chose
and stops with a message and status 1 instead, unless `SDL_VIDEODRIVER`
asked for that driver by name.

**An X error about a window that is gone does not end the program.** The
display takes requests from different connections in whatever order they
reach it, so a request can name a window that was closed a moment before,
and Xlib answers such an error by printing it and exiting with status 1.
Two requests of SDL's can be late in this way:

- the answer to a program that asked for the selection and was closed
  before it got it;
- SDL's own wake-up message. For every event that is queued while the
  main loop sleeps, SDL sends miniterm's window a message on a second
  connection to the display. The event that closes the window is such an
  event (a click on the close button, the shell exiting), so a message is
  on its way each time the window is closed, and now and then the display
  reads it after the request that closes the window. The error is read
  when SDL closes its connections, and miniterm then exited with status 1
  and an X error on the terminal it was started from: on a busy machine,
  6 times in 4000 closes of the window.

`xerror.c` ignores BadWindow errors and passes every other error on. It is
set up before SDL is started, because SDL puts back the error handler it
found when it shuts down, and the late error is read after that: set up
later, it caught the first kind of error and not the second. Since then,
no close in 5000 has failed.

**The version is written in one place.** `MINITERM_VERSION` in
`src/main.c` is what `--version` prints and what `--help` names;
`README.md` and the heading in `CHANGELOG.md` say it in words and are
changed by hand with it. Two other numbers look like versions and are
not this one: the 277 in the answer to DA2 (see "which terminal is
this") and the 1 in the first line of a recorded session, which is the
version of the file's format.

**Left Alt is Meta** and sends ESC before the key. Right Alt is left alone
because it is AltGr on many keyboard layouts.

**The arrow keys, Home and End have two forms, and the program chooses.**
`ESC [ A` is what they send to a shell. A program that fills the window
sets application cursor keys (DECCKM) and then expects `ESC O A`; less
and top know the keys in the form they asked for and the terminfo entry
promises, and less in no other. `term.c` keeps the mode and `app.c` hands
it to `input_key` with every key press.

**The keypad follows Num Lock and ignores the application keypad mode.**
SDL reports a keypad key under the same name whether Num Lock is on or
not, with Num Lock among the modifiers, and sends the digit as text only
when it is on and Shift is up. `input_key` goes by the same rule: then
the key is left to the text event, otherwise it is turned into the key
printed under the digit (7 is Home) and sends what that key sends. xterm
goes further: for a program that has asked for the application keypad
(DECKPAM, which vim, less and top all send) it has codes of its own for
`/ * - +` and Enter. Those were tried on the three programs: vim knows
all five, less knows none of the four signs, and top answers "Unknown
command" to the one for Enter. So the mode is taken and changes nothing:
the signs are typed and Enter is Enter, which all three understand.

**The function keys send xterm's codes, modifiers included.** F1 to F4
are `ESC O P` to `ESC O S`, the VT100's four PF keys; F5 to F12 are
`ESC [ n ~` with the VT220's numbers, 15, 17 to 21, 23 and 24. Programs
look these up under `TERM`, so there is nothing to choose. With Shift,
left Alt or Ctrl held, xterm puts the modifier into the sequence as a
number (1, plus 1 for Shift, 2 for Alt, 4 for Ctrl): `ESC [ 1 ; 2 P`,
`ESC [ 15 ; 5 ~`. The description lists those forms as keys of their own
(`kf13` and up), and vim reads them as `<S-F1>` and `<C-F5>`; sending the
plain key instead would make Shift+F5 press F5. Alt therefore does not
put ESC in front here, as it does with other keys. Application cursor
keys do not change the function keys. The codes are checked against the
description on this machine, not against an xterm, of which there is
none.

**The arrow and editing keys carry their modifiers the same way.** With
Shift, left Alt or Ctrl the arrows, Home and End send `ESC [ 1 ; m` and
their letter, and Insert, Delete, Page Up and Page Down `ESC [ n ; m ~`,
with the same number m as the function keys. That is what makes
Ctrl+Left move by a word in bash and gives vim its `<S-Right>` and
`<C-Home>`. Three things to know:
- A modified arrow is `ESC [`, never `ESC O`, also for a program that
  set application cursor keys. The description says so (`kcub1` is
  `ESC O D`, `kLFT5` is `ESC [ 1 ; 5 D`), and it is written for programs
  that have set them.
- Shift+PageUp, Shift+PageDown and Shift+Insert remain the terminal's
  own, as in xterm, and are not sent; with Ctrl or Alt added they go to
  the program.
- On the keypad Shift is not a modifier. It is what turns a digit into
  an arrow while Num Lock is on, so Shift and the keypad's 4 is Left,
  not Shift+Left; Ctrl and Alt count there as anywhere. What xterm does
  with Shift on the keypad is not known here.

**One key press sends one thing.** A key arrives twice: as a key press, and
as the text it types. Control characters, Enter, arrows and the like are sent
from the key press, ordinary text from the text. For some keys both would
fire: Ctrl+? is DEL as a key press and still brings the text `?`. So text
that follows a key press which was already sent is dropped.

**The font is a picture in the source.** `src/font.c` holds the glyphs,
each 8x16, drawn with `#` and `.` and decoded at start: the 95 of ASCII,
the 96 of Latin-1 (U+00A0 to U+00FF), one for U+FFFD, 24 combining
marks (see "A mark is drawn onto its letter's glyph"), 15 characters of
the VT100's graphics set (see "The VT100's character sets"), and a hollow
box that stands in for every character the font does not have. Box drawing
and block elements are part of the font too, but not as pictures; see the
next point. `--scale N` draws every font pixel N times as large.
- U+FFFD is a question mark cut out of a diamond, not the box. The box
  says "a character, but no picture of it here"; U+FFFD says "these bytes
  were no character". Before, the two looked the same.
- An accent over a lowercase letter is on rows 2 and 3, where the dot of
  the i is, and the letter under it is the ASCII letter unchanged.
- Over a capital there is no room, since capitals reach up to row 2. The
  accent goes on rows 0 and 1, row 2 stays empty and the letter is drawn
  one row shorter, on rows 3 to 11. Row 0 was kept empty in ASCII so that
  lines of text do not touch; they still do not, because row 15 is empty
  in every glyph, but under a letter with a descender an accented capital
  is one pixel row away. The two dots are a single row, row 1, and the
  ring of the A with a ring sits on the letter.
- The soft hyphen (U+00AD) is drawn as a hyphen, as xterm draws it, and
  the no-break space is blank.
- Everything else outside Latin-1 is still the box: the euro sign, curly
  quotes, arrows; see section 4 of `FEATURES.md`.

**Box drawing and block elements are drawn by rule, so that they join.**
The 160 characters from U+2500 to U+259F are what programs draw frames,
borders and bars with: tmux between its panes, a dialog around its
message. A line has to go on from one cell into the next without a gap or
a step, which comes down to one thing: every character must reach the
edge of its cell at the same pixels as every other. Drawn as 160 pictures
that would be 160 chances to be a pixel off, so `boxes.c` makes them from
a few rules instead, and `font.c` asks it for the glyphs at start.
- A light line is one pixel: column 3 of the cell, where the font has the
  stem of its `|`, and row 7, where it has its hyphen. That is one pixel
  left of the middle and one above it, a cell having no middle pixel.
  A heavy line is three pixels, the same one and its neighbour on either
  side; a double line is those two neighbours with the middle left out.
  So all three are centred on the same pixel and meet each other.
- Each character is four arms, towards the top, the right, the bottom
  and the left, each nothing, light, heavy or double: a table of four
  letters per character, written out from the characters' names in the
  Unicode tables. One function draws all of them. Where arms meet there
  is a box as wide as the widest vertical arm and as tall as the tallest
  horizontal one, and a light or heavy arm runs through it to its far
  side, which makes corners square and leaves nothing sticking out.
- Double lines are drawn as the outline of what heavy lines would fill.
  That one rule gives a corner its outer and inner line, a crossing its
  four corners with the gap open both ways, and a double line that ends
  at a single one its closing stroke. A single line that meets double
  ones stops at the first; one that goes on at the other side crosses
  the gap.
- Dashed lines start with a dash and end with a gap, so that the dashes
  go on evenly from cell to cell: three, four or two to the cell. A cell
  is 8 pixels wide, so three dashes across it cannot all be the same
  length; they are 2, 1 and 2 pixels.
- Rounded corners turn one pixel early. Diagonals run from corner to
  corner of the cell, two rows to a column, and go on in the cell that
  touches that corner.
- The blocks are eighths of the cell, 2 rows or 1 column each, and the
  quadrants its quarters, all exact since the cell is 8 by 16. The shades
  are one pixel in four, in two and three in four, in patterns that go
  on from cell to cell.
- These characters use every row and column of the cell, the first and
  the last too, which no letter does: that is the point of them.
- Bold and italic do not change them. Bold draws each pixel a second
  time one to the right and italic shifts the top and the foot of a
  glyph; a vertical line would grow to one side and a frame would lean
  apart at every row. Programs do draw frames in bold: for many it is
  the way to ask for a bright colour. Colours, reverse, dim and underline
  apply as to any character.
- Programs send these characters as UTF-8 when the language settings
  say UTF-8. Otherwise they switch to the VT100's graphics character
  set (`ESC ( 0`) and send letters, `q` for a horizontal line; see the
  next point.

**The VT100's character sets are kept with the pen, and the cell gets
the picture.** A VT100 has two character sets, G0 and G1. `ESC (` and a
letter says what G0 is and `ESC )` what G1 is: `0` the graphics set, `B`
ASCII. The control characters SO and SI say which of the two is in use,
G0 to begin with. In the graphics set the 32 characters from the
underscore to the tilde are pictures: `lqqqk` is the top of a box. This
is how ncurses programs draw frames when the language settings do not
say UTF-8 (`smacs` and `rmacs` of `xterm-256color` are `ESC ( 0` and
`ESC ( B`), and what `pstree -G` sends whatever they say. Before, such a
frame was letters.
- `term.c` turns the character into the one Unicode has for the picture
  before the screen is given it, so the cell holds `─` and not `q`.
  Nothing after that knows of sets: a frame drawn this way is copied,
  searched, kept in the scrollback and drawn as one sent as UTF-8 is.
  `vt100-frames.script` holds that: whiptail and tmux without UTF-8 must
  leave the screens and pictures of `frames.script`, pixel for pixel.
- Which sets are named and which is in use is kept in the screen, beside
  the pen, because it has the pen's life. It belongs to the terminal and
  not to one of the two screens, so it goes along to the alternate
  screen and back. It is saved and restored with the cursor, by DECSC
  and DECRC, their other pair and modes 1048 and 1049. A full reset
  makes both sets ASCII. tmux, asked through `tests/conformance/tmux.sh`,
  does all of this the same.
- Only the 32 characters are changed, and only when they come as
  themselves. Capitals, digits, the signs before the underscore and
  whatever was sent as UTF-8 are themselves in either set.
- REP repeats the character that was written, the line and not the `q`,
  whatever set is in use by then.
- A set that is not there is taken for ASCII and counted among the
  skipped sequences: `ESC ( A`, the British set, and any other letter.
  The sets of other countries are ASCII but for a few signs, and a
  program that leaves the graphics set by naming one of them must not
  have its text drawn as pieces of frames. xterm has the British set,
  which is ASCII with a pound sign for `#`, and from memory more of them;
  tmux knows only `0` and `B` and stays in the graphics set.
- G2 and G3 (`ESC *`, `ESC +`), the shifts that go with them and the
  single shifts are skipped: they came with the VT220, and nothing tried
  here sends them.
- Fifteen of the 32 had no glyph: the diamond, the names of six control
  characters, the horizontal line at four other heights, and
  less-or-equal, greater-or-equal, pi and not-equal. They are a sixth
  picture in `font.c`. The four lines are on rows 1, 4, 10 and 13, three
  rows apart with the box drawing line on row 7 between them, run from
  edge to edge and are left alone by bold and italic like box drawing.
  The lowest is the underscore's picture. A control character's name is
  its two letters, each 3 by 5 pixels, one above and left of the other,
  as Unicode's pictures of them have it.

## Script mode

`miniterm --script FILE` runs without a person. The script types text and
presses keys by putting SDL events on the same queue a real keyboard uses,
turns the mouse wheel, clicks and drags on cells of the window and on the
scrollbar, waits for
text to appear on the screen, for the view to be scrolled back by a
number of lines, for the cursor to have a shape, for the window to have a title, for a number of tabs, for a tab to be in front or to have a name, for a number of panes and for one of them to be focused, for a web address to be underlined, clicks on a tab or in a pane, moves the pointer and takes it out of the window, resizes the window, saves the selected text, what is on
the clipboard and the window's title, and saves the screen as text, as a list of the colours and attributes of its cells, or as
PNG. Every wait has a time limit, and the program exits
when the script ends. The commands are listed in `src/script.h`. What a
script looks at and saves is the focused pane of the tab in front; a
picture is of the whole window.

A wait that runs out of time ends the run with status 1 and says what it
was waiting for, then prints the screen as it was:

    miniterm: x.script:6: gave up after 5000 ms of waiting for "hello" to show on the screen
    The screen at that moment:
    $ echo helo
    helo

**Scripts wait for what a program shows, not for an amount of time.** A
script that presses a key "half a second after" starting a program passes
on a quiet machine and fails on a busy one. `wait MS` is left for the
places where the time is what is being tried: random bytes for three
seconds, and letting output pour for a moment at each window size, in the
`stress-*` scripts. Everywhere else a script goes on when it sees what it
needs, and a few habits keep that from being too early, because a script
reacts within a millisecond, much faster than the half second did:

- A program that must be running before a key is pressed says so itself,
  and is then the process the key is meant for: `sh -c 'echo running; exec
  sleep 30'`, then `expect-row running`. Without the `exec`, `sh` would
  start `sleep` as a second process after saying so, and Ctrl+Z arriving
  while it does that left the job hanging on a busy machine.
- A row can match before its line is complete: the newline may come in the
  next read. Where the next key would be echoed onto that row, the script
  also waits for the cursor to be at the start of the row below
  (`expect-cursor`).
- Before typing the next command, wait for the prompt: `expect-row $`
  after the row of output. A command typed sooner still runs, but its echo
  lands in the middle of the output of the one before, and its own output
  then stands behind the late prompt, where no `expect-row` finds it.
- Where the prompt is not known (the fallback shell in
  `default-shell.sh`), the command is one whose output its echo does not
  contain: `echo it runs $((6 * 7))`, then `expect it runs 42`.
- `expect` reads a line that wraps at the right edge as one line. Where
  on a row a program's output starts can depend on timing (`count=600`
  after a row of prompts in the `stress-*` scripts), and text that is on
  the screen is on the screen, whichever column it starts in.
  `expect-row` is about one row and stays so.
- A wait has to be for something that is true at the end and not before.
  Output arrives in pieces, cut wherever the reads fall, and the script
  looks between them. `bash-paste.script` waited for the cursor to be in
  row 10, column 15 after three pasted lines of 14 characters, which is
  where it also was after the second; the third line is one longer now.
- No Ctrl+C for bash while it is drawing its command line. bash loses an
  interrupt that reaches it between drawing the line and waiting for the
  next key, and goes on editing the old line: 6 of 210 runs of
  `wrap-bash.script` on a busy machine, with nothing left unread on the
  terminal and the line still there when another key was sent. The script
  throws its line away with Ctrl+U now. A Ctrl+C for a program that is
  running is another matter and stays in `shell.script`.
- Where a program gives no sign on its own, make it give one.
  `syntax-vim.script` has to know that vim has read the terminal's answer
  about its background colour, so it puts vim's `background` option in a
  status line and waits for `background=dark` to show there.
- vim puts the cursor back into the file after everything else, so a
  script that saves a picture waits for the cursor to be there.
- Where the picture has to be of vim as a person starts it, with no
  status line added, a key does the same job. vim reads the terminal's
  answer before any key pressed after it, so `fullscreen-vim.script`
  moves the cursor down a line, waits for the ruler to say so, moves it
  up again and waits again: by then the colours are the final ones.
- vim's ruler is not there to be waited for until the cursor has moved.
  When the terminal's answer reaches vim before it has drawn the file,
  vim draws the ruler and then rubs it out again with blanks, putting
  back the bottom line as it was before. Its output was recorded with
  `script` to see that: 1 of 50 starts on a busy machine, and 4 of 20
  runs of `make check` failed on a wait for `1,1` in the corner.
- One key after another, each with its own wait, where the first key
  already makes true what the wait is for. `fullscreen-less.script`
  pressed Down twice and waited for less's prompt, which was there after
  the first; each key is now followed by a wait for the line it brings
  onto the screen.
- A helper that presses real keys types its commands with real keys too.
  Text from a script that arrives while a real key is still down is taken
  for that key's own text and dropped (see "One key press sends one
  thing"): the start of a command a script typed just after `xdotool`
  pressed Ctrl+D was lost.
- vim asks for the mouse after it has said how long the file is and
  before it draws it. A script that clicks waits for the file's last
  row in the window, not for the message.
- What is typed while vim is quitting can be lost. `real-mouse.sh`
  typed its next command right after `:q!` and the shell got the first
  three letters and the end of it; vim probably empties its input on
  the way out, which was not looked into. The script in the window says
  when the prompt is back.
- After a resize, wait for a row that can only exist at the new size.
  `fullscreen-resize.script` waits for vim's ruler with as many blanks in
  front of it as the new width gives it.

- `expect-link` is about the window, not about what miniterm would
  underline if it drew now: it waits until nothing is left to draw and
  then reads which link the pane's view drew last. A wait that asked
  `url.c` itself would pass whether or not the window was ever drawn
  again. As it is, `url.script` fails when the line that asks again
  after each event is taken out, and when the one before each picture
  is. For this the loop gives the script its turn again after every
  picture; before, a script waiting for something only a picture brings
  would have slept until its time ran out.

`tests/e2e/run.sh` gives every script `SHELL=/bin/sh`, so that a new tab
runs the same shell on every machine.

`tools/headless` runs any command on a virtual display (`xvfb-run`) with a
time limit and returns only when the display server is gone. The command
gets an empty home folder inside `scratch/`, so test runs never read or
write the real one. The display server is started with `-noreset`. An X
server starts itself afresh each time its last client leaves, and turns
away a program that connects just then; the helpers bring clients and
take them away all the time, since every `xdotool` is one. On a busy
machine a program opening that display in a loop was turned away 586
times in 3000, and never with `-noreset`. This is what "the window never
appeared" was: miniterm had found no display.

## Tests

- `make test`: unit tests for the parser, screen, terminal, selection,
  search, web addresses, font, box drawing, wide characters, combining
  marks, renderer, PNG writer, key mapping, pseudo-terminal and recorded
  sessions, then
  `tests/cli.sh`, which
  makes mistakes on the command line and checks the message and exit status
  of each, and replays session files written by hand. No display needed.
  - `tests/test_session.c` gives a terminal output, three new sizes and a
    given-up string while writing the same to a session file; the file,
    replayed, has to leave a second terminal in the same state, compared
    with the function `test_scenes.c` compares with. The output is chosen
    to be awkward for the file: lines that look like records, the bytes 0
    and 255, an escape sequence and a character cut in two by the reads.
    Then the file is cut short after every one of its bytes: the replay
    has to end where a terminal ends that was given exactly what is left
    in the file, and only a cut between two records passes for a whole
    recording. 22 files that are not recordings are turned away, each
    with its message. Stopped at the time of each record, and a
    millisecond before it, the replay has to leave the terminal as that
    record, or the one before it, left it; and it has to stop before a
    place where the file is cut or damaged without minding it. Stopped
    after a number of bytes, for every number from none to two past the
    last byte, counted from the start and from a stop by time before
    each record, it has to leave the terminal as one that was given
    those bytes and what the session has before the last of them: more
    than 5000 stops, most of them inside a record.
  - `tests/test_scenes.c` takes the scenes of the `codes-*` scripts (below)
    from the same fixture, as bytes, and feeds each one to the terminal
    whole, one byte at a time, cut in two at every offset, and in pieces of
    every length. The state at the end must be the same every time, down to
    the colours of each cell and the saved cursor; and fed whole, the screen
    must be the one the script saved from the real window. Where the
    shell's output is cut into reads is thereby tried at every place in
    every scene, not at the few a script can make with pauses. The suite
    prints how much that was (scenes, bytes, cuts, and how many runs ended
    differently); `build/unit-tests -v` lists it scene by scene.
  - `tests/test_parser.c` reads UTF-8 three ways: a list of cases with the
    characters each must give; every character there is, U+00A0 to
    U+10FFFF, encoded and read back; and every string of one to four bytes
    from a list of 29, the bytes on both sides of every place where the
    rules change, with a letter after it, 732540 strings. For those a
    second decoder written another way (it has all the bytes in front of
    it and goes by the numbers they stand for) must find the same
    characters, and the letter must be there every time.
  - `tests/test_boxes.c` is where "the lines join" is proved, for all
    characters and not only for those in a picture. It has its own copy
    of what each box drawing character has towards each side, and looks
    at the four edges of every glyph: a light line must be there at
    exactly column 3 or row 7, a heavy one at three pixels around it, a
    double one at the outer two, and an edge the character has nothing
    towards must be empty. Any two characters next to each other then
    meet. 35 glyphs are compared with their whole picture, and the
    blocks with their arithmetic. `test_render.c` draws a frame of nine
    cells at scale 1 and 2 and counts: every pixel of the rectangle is
    lit, no other is, and in bold italic it is the same picture.
  - `tests/test_wide.c` has everything about wide characters: the table
    against the C library; writing them, at the right edge too; what is
    left when half of one is written over, erased, moved or cut off by a
    narrower window; the text, the dump of the cells and the scrollback;
    selecting; the terminal's answer to where the cursor is after them;
    REP; and the drawing, of the box across two cells, the cursor and
    the selection. Rows are written and read back as ASCII there, a
    fullwidth capital letter standing for a wide character.
  - `tests/test_marks.c` has everything about combining marks: which
    cell a mark joins, at the right edge and on a wide character too,
    and when it is not kept; that it goes where its cell goes and is
    gone with it; the text, the dump of the cells, the scrollback and
    the copied selection; the longest text a row can have, in a buffer
    of exactly the size the header names; the glyphs, each rule of the
    point above for every letter and mark it is about, and the 53 pairs
    of Latin-1 against a list from Python's `unicodedata`; and the
    drawing, where a row of `e` and U+0301 in eight styles must be the
    same pixels as a row of `é`.
- `make e2e`: scripts in `tests/e2e/` drive the real program in a real
  window on a virtual display; the saved screen text must match the
  `.expected` files next to each script. The `stress-*` scripts send a
  binary file and random bytes to the screen, resize the window to almost
  nothing while output pours, and type faster than the shell reads; after
  each, a command at the prompt has to work. After the binary file and the
  random bytes the script resets the terminal (`printf '\033c'`), as a
  person would with `reset`: among so many bytes there are escape
  sequences that do things clearing the screen does not undo. A scroll
  region of rows 1 to 3 was left behind about one run in a hundred, and
  the five lines of the next check scrolled in it. (Bytes above 0x7E and
  control characters do not end a sequence, so `ESC [ ; 3 r` need not
  come in one piece.)
  - The `codes-*` scripts show the escape codes one at a time. They run
    `tests/e2e/fixtures/codes.sh`, which for each code fills a 20x7 screen
    with a pattern in which every cell can be told from its neighbours,
    sends the code, marks where the cursor ended up, writes the code's name
    on the last row and waits for Enter; the script saves the screen and
    presses Enter. So there is one `.expected` file per code, and it shows
    what the code did.
  - `codes-colour.script` does the same for colours and attributes, which
    the text of the screen does not show. For each scene it also saves the
    colours and attributes of every cell (`cells`, compared with a
    `-cells.expected` file) and the picture, which must equal the
    `.expected.png` next to it pixel for pixel. The pictures kept in the
    repository were looked at when they were made.
  - `codes-utf8.script`: characters of two, three and four bytes, one
    cell each; characters cut short before a letter, another character,
    an escape sequence and a line end; bytes that are no UTF-8; two
    characters arriving in four reads; and all of Latin-1. Three
    pictures, which are where the glyphs and the replacement character
    show: the text of a screen cannot tell a glyph from the box.
  - `utf8-typing.script`: accented letters typed into `sh` come back as
    typed, and Backspace takes a whole one off the line.
  - `codes-boxes.script`: all of U+2500 to U+259F, each standing alone;
    and frames with a cross in them in light, heavy, double, rounded and
    dashed lines and in the four mixtures, with diagonals, blocks and
    shades beside them (`fixtures/boxes.txt`). Two pictures.
  - `codes-wide.script`: wide characters in a row, at the right edge with
    two cells left and with one, written over, erased, moved by ICH and
    DCH, repeated by REP, and characters that take no cell. The pattern
    on the screen shows by which of its letters are gone how many cells
    each took. Three dumps of the cells and two pictures.
  - `wide-programs.script`: bash and vim, told that text is UTF-8. In
    bash a command with wide characters is typed, the cursor is moved
    over them with the arrow keys, Home and End, a letter is put in
    between and two characters are rubbed out; then a command longer
    than the window, whose ninth wide character does not fit on the
    first row, and whose output fills a row exactly. In vim the cursor
    goes to the end of a line, onto a wide character, which is deleted,
    and past an emoji. After each step the script waits for the cursor
    to be in the cell worked out by hand, and for the row to read as it
    should. It also drags and double clicks on a row of wide characters
    and compares the selected text.
  - `codes-marks.script`: marks on letters, on a wide character and
    three on one letter; at the right edge and at the start of a line;
    after the cursor was moved; cells with marks written over, erased
    and moved. Then two screens for the eye, kept as pictures: letters
    with marks next to the same letters as characters of Latin-1,
    capitals, marks under and through, two marks on a letter, lines
    that run on; and an accented letter in every style.
  - `marks-programs.script`: bash, vim and tmux, told that text is
    UTF-8. In bash an accented letter is typed as letter and mark, the
    cursor moved over it, a letter put in before it, and it is rubbed
    out with one Backspace and typed again. A file with such letters is
    shown, and a double click, a drag and three clicks on it give text
    with the marks in it. In vim the cursor goes to the end of a line,
    onto the accented letter, which is deleted, and past a letter with
    two marks, with vim's ruler agreeing each time. Through tmux the
    file reads the same and is kept as a picture.
  - `frames.script`: a dialog box (`whiptail`), and tmux inside miniterm
    with its window split into three panes. Two pictures, in which the
    frame and the borders are unbroken lines. mc is not on this machine.
  - `vt100-frames.script`: the same two programs told that the terminal
    does not read UTF-8, so that they draw in the VT100's graphics set.
    Its four `.expected` files are copies of those of `frames.script`.
  - `codes-charsets.script`: five scenes for the character sets. All 32
    characters of the graphics set; a frame of two boxes with words in
    it; the second set with SO and SI; the sets saved and restored with
    the cursor; REP, and sets that are not there. Two pictures.
  - `codes-title.script` does the same for the window's title, which the
    screen does not show either: six scenes, and for each the title the
    window has is saved beside the screen. `test_scenes.c` compares the
    saved title with the terminal's as well.
  - `title.script`: bash with a prompt that names the window after its
    folder, a command that names it while it runs, and vim with `set
    title`, after which the title is the one from before vim.
  - `tabs.script`: a second and a third tab. Each shell says how many
    rows it has, before the bar, with it and after it has gone; each tab
    has its screen, its scrollback, its selection and its name; thirty
    lines and a new name arrive in a tab while another is in front; a
    shell exits in the tab in the middle, and another while its tab is
    not in front and a program it left behind holds its terminal. Six
    pictures, with one, two and three tabs.
  - `many-tabs.script`: the window made smaller with two tabs open, and
    both shells know; then 32 tabs, which is all there can be, a
    picture of them, and every shell exiting in turn.
  - `close-tab.script`: Ctrl+Shift+W in the middle one of three tabs
    with a shell at its prompt, which goes at once; in a tab where
    `fixtures/tab-busy.sh` has become cat, which asks. Letters, Enter
    and the key again answer nothing, n and Escape keep the tab, going
    to another tab takes the question back, and y closes. The same with
    one tab ("window"), in a split tab with a stopped job in the other
    pane, and with a stopped job alone behind a prompt. The fixture
    writes down its process number and its shell's; after a tab is
    closed none of them may be running. A line typed and not entered in
    the tab that comes to the front has to be whole still. Four
    pictures, two of them with the question.
  - `command-close.script`: the same key in `miniterm -e cat`, where
    the pane's own program is no shell and is asked about.
  - `split.script`: a tab split in two. Each shell says how many columns
    it has, before the split, after it, in a smaller window, under a tab
    bar and when it is alone again; each pane has its screen, its
    scrollback, its view, its selection and its title; the two keys and
    a click move the focus; thirty lines arrive in a pane that is not
    focused; a second tab beside the split one; shells exit in a pane
    that is not focused, in a tab's only pane and in the focused pane.
    Five pictures.
  - `vim.script` and `less.script` run the real programs: opening and
    deleting lines, scrolling both ways, two windows in vim.
    `syntax-vim.script` turns vim's syntax colours on and checks that vim
    found out the background is dark, by the colours of every cell and by
    the picture.
  - `colour-query.script`: a shell script asks the terminal for its default
    colours and prints what came back.
  - `cursor-report.script`: the same for where the cursor is, asked where
    the shell left it, in three places it is put in first, and in the
    last column after a row is written full; and for the status.
  - `device-attributes.script`: the same for the two questions about
    which terminal this is; then the question asked by a program that
    does not read the answer, which is on the command line until Ctrl+U;
    then vim, which is made to write the answer it got at start into
    its first line.
  - `function-keys.script`: vim is given a mapping for each of F2 to F12,
    alone and with Shift, Ctrl and Alt, that types the key's name; the
    file must then hold the 44 names in the order the keys were pressed.
    F1 has to open vim's help.
  - `mouse-vim.script`: vim with `set mouse=a`. Two clicks, and the
    cursor is on the cell each time; a drag, which vim shows as Visual
    mode and `d` deletes; the wheel down and up; a drag with Shift, which
    selects in miniterm and leaves vim's cursor alone; and a drag after
    vim has quit, which selects again.
  - `mouse-reports.script`: `fixtures/mouse.sh` asks for the mouse and
    shows with `cat -v` what it is sent, for each of the three modes and
    in both forms; with Shift held and with the view scrolled back
    nothing is sent and the saved selection says what was selected.
  - `cursor-shape.script`: bash is sent each cursor style in turn and
    the cursor is put on a letter; three pictures, of cursors that do
    not blink so that they are the same every time. For one that blinks
    the script waits until miniterm says it is shown, dark, shown and
    dark again; no picture is taken, because the moment between the
    wait and the picture could be the moment it changes. Then vim with
    a bar for inserting and an underline for replacing, two pictures.
  - `wheel-alt.script`: the wheel in less, which scrolls three lines a
    notch both ways; in vim without `set mouse=a`, where the cursor
    moves; and for `cat -v` on the alternate screen, which shows the
    keys in both forms, none while mode 1007 is off, and keys again
    when it is back on.
  - `modifier-keys.script`: in bash, Ctrl+Left twice and Ctrl+Right put
    an X and a Y at the ends of a word; vim, with a mapping for each of
    the ten arrow and editing keys with Shift, Ctrl, Alt and Ctrl+Shift,
    writes down the 37 that are pressed.
  - `scrollback.script`: `seq 1 20000` in a window of 24 rows, then back
    through what is kept by pages and wheel notches, to the oldest line, to
    a place part way, where 301 more lines arrive and the screen saved
    after them must be the screen saved before; then down to the bottom
    by wheel and by typing. The command prints its second batch when it
    sees the file the script saves, so the new output needs no typing and
    no timed wait.
  - `scrollbar.script`: the shell has its 40 columns in a window of 330
    pixels; clicks on the strip above and below the thumb page back and
    forward; the thumb dragged to a row puts the view where the
    arithmetic says, and dragged past either end, at the oldest line and
    at the bottom. Five pictures, among them one of an empty scrollback.
    `scrollback.script` saves three more, with ten thousand lines kept:
    at the bottom, 5400 lines back and at the top.
  - `repaint.script`: a line that ran over the right edge, left alone,
    with its lower row written over at a named place, and with its lower
    row erased whole and written again. Three clicks select both rows
    the first time and the upper row alone the other two, and a search
    for a text across the edge finds it the first time only.
  - `joined-bash.script`: a command line of two rows in bash, typed in
    one go and a character at a time past a row that is full, with
    characters rubbed out, put in, deleted and killed at the start of
    the second row and deleted in the first, and after Ctrl+L. Three
    clicks on the first row select the whole line each time.
  - `select.script`: a drag by characters forwards and backwards, double
    and triple clicks, a word and a line across a wrap, a selection from
    the scrollback into the grid that must be the same text in the same
    rows after five more lines arrive (two pictures with the same rows;
    only the scrollbar differs, by the five lines),
    one at the bottom that moves up with its text, one that is erased, and
    21 lines selected in a window of 10 with the wheel. Twenty-two saved
    texts and four pictures.
  - `extend.script`: Shift and a click past the end of a selection,
    before its start and inside it; after two clicks by words, after
    three by lines, from a line ten rows above the window into the grid.
  - `copy-keys.script`: the clipboard is given a text (`set-clipboard`,
    standing in for another program) and keeps it while a word is
    selected; Ctrl+Shift+C puts the word there; Ctrl+Shift+V pastes,
    without the Ctrl+C and the escape that the text contained, and
    between the two marks into a `cat -v` that asked for them.
  - `dropped.script`: at the top of a full scrollback of ten thousand
    lines the two oldest are selected; one more line of output drops the
    first of them, and nothing is selected and no row is marked. A
    selection four rows further down is still on its text after three
    more lines, three rows higher.
  - `search.script`: the box opened and typed into, with a hit in the
    window, one above it that the view goes to, hits further up and down
    again by Enter, Shift+Enter and the arrow keys, one across the right
    edge, small letters and capitals, a text that is nowhere, a hit under
    the box, the clipboard pasted into the box and the hit copied out of
    it; that the shell got none of it and gets what is typed after
    Escape; and a box in one of two panes. Twenty-seven saved texts and
    eight pictures.
  - `url.script`: the pointer on the first, a middle and the last
    character of an address and on what stands beside it; brackets,
    quotes, a word that ends in a scheme, three schemes; an address
    across the right edge, from either row; the pointer out of the
    window; a drag, during which nothing is underlined; text that the
    wheel brings under a pointer that is still; an address under the
    search box and one beside it; a program that asks for the mouse,
    the view scrolled back meanwhile, and the program letting go; and
    the pane that is not focused. Forty-one waits for the address
    that is underlined, or for none, and six pictures.
  - `url-alt.script`: the same file in less and in vim, on the
    alternate screen. In less the address across the right edge is one
    address; in vim, which places each row by its number, its first row
    is underlined alone and its second is nothing.
  - `characters-split.script`: characters that are not one cell each
    where the tabs, the panes and the search meet them. A title with
    wide characters and a combining accent names a tab; three rows of
    frames are shown in a pane of 40 columns; `日本` and `café`, each
    three times in a file and the second written three ways, are
    searched for, with the hit carried on to the end of its row by a
    click with Shift to show which one it was; the pointer goes over two
    addresses that run on into such characters; and the cursor of the
    other pane is put on a wide character. Nine saved texts and four
    pictures.
  - `paste.script` in `sh`: a line selected in the scrollback and pasted
    with the middle button runs; part of a line copied with Ctrl+Shift+C
    and pasted with Shift+Insert waits on the command line; `cat -v` shows the two marks around pasted
    text after it asks for bracketed paste, and none after it stops.
  - `bash-paste.script`: three lines, selected from the scrollback into
    the grid, are pasted into bash, which asks for bracketed paste: they
    stand on the command line, shown in reverse because bash knows they
    were pasted (the cells file and the picture record it), and run when
    Enter is pressed.
- After the scripts, `make e2e` runs checks that need more than a script
  can do. Each is a helper in `tests/e2e/`. Those that work the window
  from outside share `tests/e2e/lib.sh`: every wait in them is for the
  thing itself (the window shown on the display, a file a script or a
  shell wrote, a selection holding a text), looked at ten times a second
  for half a minute at most, and none is for an amount of time. The time
  limits in `run.sh` are three minutes; they end a helper that hangs and
  measure nothing.
  - the window closes when the program in it ends;
  - `one-window.sh`: `tools/count-windows.c` lists the windows that come
    and go on the display while miniterm runs `true`; there has to be one,
    of the size the grid calls for;
  - `late-x-error.sh`: `tools/late-x-error.c` opens a window with
    `xerror.c` set up as miniterm sets it up, and makes a request about a
    window that does not exist just before SDL shuts down. It must exit
    normally, and without `xerror.c` it must not. This tests that program
    and not miniterm, whose own late message nothing can make late for
    certain;
  - `ctrl-d.sh`: it closes when Ctrl+D is pressed, as a real key press;
  - `wm-delete.sh`: miniterm shuts down cleanly when
    `tools/send-wm-delete.c` sends its window a WM_DELETE_WINDOW message;
  - `default-shell.sh`: without `-e`, the program named by `SHELL` runs;
  - `window-picture.sh`: a photograph of the window (`xwd`) equals the
    picture miniterm saved, pixel for pixel, at scale 1 and with `--scale 2`.
    The scripts read the screen from miniterm's memory; this is the first
    of the six tests that look at the display;
  - `outside-resize.sh`: `xdotool` changes the window's size from outside
    and the shell sees the new size;
  - `script-waits.sh`: a script whose `expect` cannot come true fails when
    its time is over, with a message that names the text, and at once when
    the shell exits; text that comes late but in time is waited for;
  - `record.sh`: three recordings made in a real window and replayed
    where there is no display. A script in the window saves the screen
    as its last step, and the replay has to print that screen. One is a
    session in vim from start to end, with the window made smaller while
    vim is in it and a title that is given up afterwards. The script
    also saves vim's screen 300 ms before it makes the window smaller,
    and the replay, stopped with `--until` a millisecond before the
    record of the new size, has to print that screen. With `--bytes`
    the helper goes through the recording a byte at a time from where
    vim starts, until the last row is the first fifteen characters of
    vim's first message; the screen then has to be that and nothing
    else, a screen the window never showed. One ends while
    vim shows in a pane that a second pane halved and the tab bar took a
    row from, with nothing of the other pane or tab in the file and the
    file not open in their shells; one is a command's last words before
    it exits, also with the last of them half drawn;
  - `real-keys.sh`: `xdotool` presses the editing keys, Alt combinations,
    the rarer Ctrl combinations, the function keys, plain and with
    Shift, Alt and Ctrl, and the arrow and editing keys with those three,
    on the display's keyboard, and `cat -v` in
    the window writes down what arrived. Script keys skip the X server and
    SDL's own key handling; these do not.
  - `real-keypad.sh`: the same for the keypad, where the display's own
    Num Lock decides what a key is. `xdotool` presses every key of the
    keypad by its number, with Num Lock off, on, and with Shift held, and
    then again, with the arrow keys, for a `cat -v` started after
    `ESC [ ? 1 h`; a script in the window says when miniterm has read
    that. Asked for a keypad key by name, `xdotool` presses Num Lock
    itself.
  - `top.sh`: top's screen cannot be known in advance, so a script saves
    screens and scrollbacks and the helper looks through them: nothing of
    eight screens in the scrollback, one line of top's when it quits, no
    "Unknown command" after any arrow, page or keypad key, and the shell's
    screen untouched when top runs between `tput smcup` and `tput rmcup`.
  - `real-scroll.sh`: the same for scrolling. `xdotool` presses
    Shift+PageUp and Shift+PageDown and turns the display's mouse wheel;
    a script in the window waits for the view to arrive where each should
    put it and saves the screen. Plain PageUp and PageDown must still
    reach `cat -v`.
  - `real-scrollbar.sh`: the same for the scrollbar. `xdotool` clicks on
    the strip above and below the thumb and drags the thumb, part of the
    way and past the top of the window; the script in the window waits
    for the view each should give.
  - `real-mouse.sh`: the display's mouse for a program that asked for it.
    In vim with `set mouse=a`, `xdotool` clicks, turns the wheel and
    drags, and a script in the window waits for the cursor, the scrolled
    file and Visual mode; a drag with Shift held must be miniterm's, and
    `tools/x-selection.c` reads it from the primary selection. Then a
    shell script asks for every movement and writes down what it is
    sent: the pointer's way, clicks with Ctrl and Alt held, the wheel.
    Last the wheel is turned in less, which has not asked for the mouse
    and must scroll all the same.
  - `real-cursor.sh`: the second test that looks at the display. With a
    block that blinks in a known cell, the window is photographed until
    the middle of that cell has been the text colour, the background,
    the text colour and the background again; with a bar that does not
    blink, the photograph has to equal the picture miniterm saved, and
    that picture has the bar's two columns in it.
  - `real-select.sh`: the same for the mouse buttons and the X selections.
    Another program, `tools/x-selection.c`, owns the clipboard from the
    start. `xdotool` drags, clicks with Shift held, double clicks and
    triple clicks on the display, and each time that program reads the
    selected text from the primary selection as any X program would, and
    its own text from the clipboard still. Then it asks for the selection
    and closes its window before miniterm can answer (it holds the display
    meanwhile, so that this is certain); miniterm must still be there and
    still have the selection. Ctrl+Shift+C must then take
    the clipboard and give the selection for it, without ending the `cat`
    that is running. Last the other program owns both, with different
    texts, and the middle button, Shift+Insert and Ctrl+Shift+V paste
    them into that `cat`. The scripts ask miniterm itself what is on the
    clipboard; this is the test where a second program is at the far end.
  - `real-title.sh`: the third test that looks at the display.
    `tools/window-title.c` reads the two properties a window's name is
    kept in, as a window manager does. bash is given the prompt Debian
    gives it, typed with real keys, and the window has to be called
    `user@host: folder`, then by the next folder after `cd`, by a title
    with an é and a € in it, and `miniterm` again after an empty one.
  - `real-tabs.sh`: the fourth test that looks at the display, and tabs
    with its keyboard and mouse. Ctrl+Shift+T, Ctrl+Tab and Ctrl+Shift+Tab pressed for real, clicks
    on the two tabs, and a double click on a word below the bar, which
    another program reads from the primary selection. A photograph of
    the window with two tabs has to equal the picture miniterm saved.
    The new tab's shell lists what it has open. Then a window with two
    tabs is closed, and neither shell may outlive it. Ctrl+Shift+W is
    held down for a second and a half with three tabs open, and one tab
    goes; pressed again, another. In the only tab a program runs: after
    the key, x and n it is given a line and has that line alone, and
    after the key and y the window is closed, with status 0 and nothing
    left running. And with `SHELL`
    naming a program that is not there, Ctrl+Shift+T leaves a message
    and the window as it was.
  - `real-split.sh`: the fifth test that looks at the display, and panes
    with its keyboard and mouse. Ctrl+Shift+E, Alt+Left and Alt+Right
    pressed for real, a click in a pane, the wheel turned over the pane
    that is not focused, and a double click on a number in the right
    pane, which another program reads from the primary selection. A
    photograph of the window with two panes has to equal the picture
    miniterm saved, with a scrollbar in each half. The new pane's shell
    lists what it has open. Then a window with a split tab is closed,
    and neither shell may outlive it; and with `SHELL` naming a program
    that is not there, Ctrl+Shift+E leaves a message and the window as
    it was.
  - `real-search.sh`: the sixth test that looks at the display, and the
    search box with its keyboard. Ctrl+Shift+F, the text, Enter,
    Shift+Enter, Backspace and Escape pressed for real; a script in the
    window waits for the view to be where each should take it. A real key
    brings its text as a second event, and the box has to take each key
    once. A photograph of the window with the box open and a hit selected
    has to equal the picture miniterm saved, which has to have the box's
    colour in its first row. A letter typed after Escape has to be alone
    on the shell's command line.
  - `real-url.sh`: the seventh test that looks at the display, and the
    display's pointer over an address. `xdotool` puts the pointer on an
    address, takes it out of the window, puts it on the second row of
    an address that wraps, and holds Shift while a program has the
    mouse; a script in the window waits for the address that should be
    underlined each time. Four photographs of the window have to equal
    the pictures miniterm saved, and the pictures have to have the line
    under the address, all the way, or not have it.
- `make conformance`, which `make test` also runs: the conformance suite
  in `tests/conformance/`. A case there is the bytes a terminal is given
  and the screen it has to end up with, in a text file a person can read
  and write; `README.md` in that folder has the format. The runner,
  `conformance.c`, gives each case to a new terminal, all at once and one
  byte at a time, and compares the rows. It differs from the unit tests
  in what a case may know: nothing of miniterm, not the cursor, not the
  colours, only what goes in and what is to be seen. So the same cases
  can be put to another terminal, and `tests/conformance/tmux.sh` does
  that with tmux, by hand, as `tmux-reference.sh` does for the scripts.
  - The size of the terminal is the size of the picture, so a case has
    no line for it and the two cannot disagree.
  - The cursor is not in a case. Where it ended is shown by a character
    written there, as a person at a terminal would find out.
  - So far: the cursor movement codes, the two erase codes, EL and ED,
    and the character sets, 195 cases in 16 files. The screens are
    xterm's as far as they can be known without one; tmux 3.4 shows
    another screen for 28 of them, which the folder's `README.md` goes
    through. All but the 16 for two codes tmux does not have, and one
    for a character set it does not have, are about one thing: where
    the cursor is after a character was written in the last column.
  - `tests/cli.sh` tries the runner itself: a case with a wrong screen
    fails the run, and seven kinds of file that are not cases are
    refused with their line.
- `make check`: both.
- `make check-asan`: the same again with a second build in `build/asan`,
  compiled with the address and undefined behaviour sanitizers.
- `tests/e2e/tmux-reference.sh NAME...`: a second opinion, run by hand. It
  replays a script's key presses into the same shell inside tmux, which has a
  terminal emulator of its own, and compares tmux's screen and cursor with
  ours at every step. Only the text is compared, not the colours. For the
  `codes-*` scripts other than `codes-utf8`, and for `vim` and `less`,
  tmux shows the same 62 screens except ten: it does not implement HPR and VPR (xterm does); it leaves the
  cursor's column alone after IL and DL (see above), which makes four; its
  REP does not repeat an accented letter and does not go on past the end
  of the line; it blanks the alternate screen every time it is gone to,
  where mode 47 keeps what was left there; and it has no mode 1048. The
  script stops at the first screen that differs, so the screens after it
  were compared with that one taken out. Of the five screens of
  `codes-utf8.script` tmux 3.4 shows three the same: the characters, the
  characters in four reads and Latin-1. The two with bytes that are not
  UTF-8 differ, and tmux is no model there: it shows nothing at all for
  most of those bytes, and after a character that is cut short it loses
  the character that follows (in row 2 of "UTF-8 cut short" both accented
  letters are gone, and only the X is left).

Not tested: anything a window manager does. There is none on the development
machine, so windows on the virtual display have no frame: no close button to
click and no edge to drag. The WM_DELETE_WINDOW and outside-resize checks
cover miniterm's reaction to what a window manager would send, not the
window manager's side of it.

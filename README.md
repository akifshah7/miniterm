# miniterm

A terminal emulator for X, built from scratch in C. The escape code
handling, the screen, the scrollback, the font and the drawing are its
own; SDL2 opens the window. This is version 1.0.0. `DESIGN.md` explains
how it is put together, `FEATURES.md` lists what works, what is planned
and what proves each thing, and `CHANGELOG.md` says what changed.

## Building and running

It needs gcc, make, pkg-config and the development files of SDL2, Xlib
and zlib to build, and an X display to open its window on.

    make                 # builds build/miniterm
    ./build/miniterm     # opens a window running your shell

    ./build/miniterm -g 100x30 --scale 2       # bigger grid, font twice as large
    ./build/miniterm -e bash --norc            # run a command instead of the shell
    ./build/miniterm --help                    # the options and the keys, in short
    ./build/miniterm --version                 # prints "miniterm 1.0.0"

The shell is `$SHELL`, or else the one in your password entry, or else
`/bin/sh`. The programs in the window are told `TERM=xterm-256color`;
bash, vim, less, top and tmux are the ones miniterm is tested with. The
window closes when the shell exits, and closing the window ends the shell
and what runs in it. When the window's size changes, the terminal gets as
many columns and rows as fit and the program is told; the text that is
there is not wrapped anew (see "What it does not do").

There is nothing to install and no settings file. The font is 8 by 16
pixels, times `--scale`; the colours and the number of kept lines are
fixed.

## Keys

| Key | What it does |
|---|---|
| Shift+PageUp, Shift+PageDown | scroll back and forward a page |
| Mouse wheel | scroll three lines a notch |
| Ctrl+Shift+C | copy the selection to the clipboard |
| Ctrl+Shift+V, Shift+Insert | paste the clipboard |
| Middle mouse button | paste the primary selection |
| Ctrl+Shift+F | search what the window shows and what is kept |
| Ctrl+Shift+T | open a new tab |
| Ctrl+Tab, Ctrl+Shift+Tab | go to the next tab, the previous one |
| Ctrl+Shift+W | close the tab you are in; asks first if a program runs in it |
| Ctrl+Shift+E | split the tab into two panes |
| Alt+Left, Alt+Right | give the other pane the focus |
| Shift with the mouse | select and paste while a program has the mouse |

These are miniterm's own and are not sent to the program in the window.
Ctrl+Tab is the program's while there is one tab, and Alt+Left and
Alt+Right are while the tab is not split. Every other key goes to the
program, or to the search box while that is open, or to the question
that Ctrl+Shift+W asks.

## Scrollback

The last 10000 lines that scroll off the top are kept. Shift+PageUp and
Shift+PageDown move through them a page at a time, the mouse wheel three
lines at a time. New output does not move a view that is scrolled back;
typing returns it to the bottom. The scrollbar at the right edge shows
where the view is and how much is kept: the thumb's height is the window's
share of all lines, its place is the view's. Drag the thumb, or click above
or below it to move a page. It stands beside the columns, not on one: with
`-g 80x24` the shell has 80.

## Selecting, copying and pasting

Dragging with the left mouse button selects text by characters; a double
click selects a word, a triple click a line, and dragging on from either
selects by words or lines. To select more than the window shows, turn the
wheel while the button is down. Shift and a click carry the selection on
to the clicked place. As in xterm, what is selected is in the X primary
selection, which the middle button pastes, and the clipboard is left
alone: Ctrl+Shift+C copies the selection to the clipboard, and
Shift+Insert and Ctrl+Shift+V paste it. Pasted text is sent as bracketed
paste when the program in the window has asked for that. However it is
pasted, the end of a line is sent as Enter and control characters other
than tab are left out, so that pasted text cannot press Ctrl+C.

## Programs that use the mouse

A program that asks for the mouse gets it: in vim with `set mouse=a` a
click puts the cursor there, a drag selects in vim and the wheel scrolls
the file. Hold Shift to select and paste with the mouse as usual while
such a program runs. In a program that fills the window and has not asked
for the mouse, such as less, the wheel scrolls three lines a notch: it is
sent as arrow keys. While the view is scrolled back the mouse is
miniterm's, whatever the program asked for.

## The cursor

The cursor is a block that does not blink until a program asks for
something else: `printf '\033[6 q'` makes it a bar, 4 an underline, 2 a
block again, and 5, 3 and 1 the same three blinking. In vim,
`let &t_SI = "\e[6 q"` and `let &t_EI = "\e[2 q"` give a bar while
inserting.

## Full-screen programs

Programs that fill the window, such as vim and less, get a screen of their
own, the alternate screen. While one runs, the shell's screen and its
scrollback are put aside; when it quits they are back as they were, and
nothing the program showed is in the scrollback. top does not ask for that
screen, in any terminal: it draws over the shell's screen, leaves its last
picture there and pushes one line of it into the scrollback when it quits.
`tput smcup; top; tput rmcup` gives it the alternate screen.

tmux runs in miniterm as far as it has been tried: a window split into
panes with a shell in each and the borders drawn as lines, with `-u` and
without. Its copy mode,
its mouse and its status line have not been tried.

## Colours and text styles

Programs can colour the text and its background with the 16 colours, the
256 colours and 24-bit colour, and make text bold, dim, italic,
underlined or reversed. Parts of the screen that a program erases take
the background colour it has set, which programs that colour whole rows
rely on. Strikethrough, hidden and blinking text are not there, and bold
only makes the letters thicker, not brighter. Text is light grey on
nearly black until a program says otherwise; a program that asks for
those two colours is told them, and vim chooses its colours for a dark
background from the answer. They cannot be changed.

## Characters

Text is UTF-8 both ways. The built-in font has ASCII and Latin-1, so
accented letters of western European languages show, and the box drawing
and block characters, whose lines join from cell to cell: tmux's pane
borders and the frames of dialogs are unbroken lines. They are that also
when a program draws them the way a VT100 was told to, as letters in its
graphics character set (`ESC ( 0`, then `lqqqk` for the top of a box),
which programs do when the language settings do not say UTF-8: whiptail
with `LC_ALL=C`, tmux without `-u`, `pstree -G`. The font has the other
pictures of that set too: a diamond, a line at five heights,
less-or-equal, greater-or-equal, pi, not-equal and the names of six
control characters. Chinese, Japanese
and Korean characters and emoji take two cells, as the shell expects, so
the cursor and the text after them are in the right place; there are no
glyphs for them, and each is drawn as a hollow box two cells wide. Any
other character takes its cell and is drawn as a hollow box. A
combining accent stays on the letter before it, in the same cell, and is
copied with it; the accents and other marks of the Latin alphabet are
drawn, two to a letter at most. Bytes that are not UTF-8 show
as a question mark in a diamond, one for a character that was cut short,
and what follows them is not touched.

## Tabs and panes

Ctrl+Shift+T opens your shell in a new tab. While there is more than one
tab, a tab bar is at the top of the window, one row high, and the shells
have a row less. Click a tab, or press Ctrl+Tab and Ctrl+Shift+Tab, to go
from one to another. A tab is called what its program calls the window,
or else by its command. There can be 32 tabs. A new tab always runs your
shell, also when the window was started with `-e`, in the folder miniterm
was started in.

Ctrl+Shift+W closes the tab you are in, both panes of it if it is split,
and with one tab it closes the window. A tab where only the shell runs,
waiting at its prompt, goes at once. If anything else runs there, vim for
one, the last row asks first and names it: `vim is running. Close the
tab? (y/n)`. Press y to close the tab, which ends the program without
saving anything, or n or Escape to keep it; until then no other key does
anything. A job that is stopped (Ctrl+Z) or in the background counts as
running, and so does a program started with `-e` that is not a shell.
Holding the key down closes one tab, not one after another. A tab also
closes when its shell exits. The window's own close button does not ask.

Ctrl+Shift+E splits the tab into two panes side by side, with your shell
in the new one on the right. Each pane has its own scrollbar. What you
type goes to the focused pane; the other one's cursor is a hollow box.
Click a pane, or press Alt+Left and Alt+Right, to give it the focus. The
wheel scrolls the pane the pointer is over. A pane closes when its shell
exits, and the other has the tab to itself again. Two panes are the
most a tab has. The window does not grow for a tab bar or a split: with
`-g 80x24` a second tab leaves 23 rows, and a split two panes of 39
columns.

## Searching

Ctrl+Shift+F opens a search box in the corner of the focused pane. What
you type is looked for from the bottom of the window upwards, through
everything that is kept: the view jumps to the nearest hit and the hit is
shown selected. Enter (or Up) goes to the next hit further up, Shift+Enter
(or Down) to the next one down, Backspace takes a character off, and
Escape closes the box and leaves the view on the hit. Small letters find
capitals too; type a capital and the text is matched as written. The box
turns red when the text is nowhere. The hit is the selection, so
Ctrl+Shift+C copies it, and Ctrl+Shift+V pastes the clipboard into the
box.

## Web addresses

A web address is underlined while the pointer is over it: one that begins
with `http://`, `https://`, `ftp://` or `file://`, as far as it goes,
across the right edge too. Nothing opens yet. Where a program has asked
for the mouse, hold Shift.

## The window's title

The window is called what the program in it says (the title codes, OSC 0
and OSC 2): with bash's usual prompt that is `user@host: folder`. It is
called `miniterm` until a program names it. Try
`printf '\033]0;hello\007'; sleep 3`.

## The keyboard

Left Alt is Meta: it sends Escape before the key, so Alt+B goes back a
word in bash. Right Alt is left alone. Ctrl with a letter, with Space and
with the signs `[ \ ] / ^ _ @ ?` sends the control character.

The arrow keys, Home and End are sent in the form a program asks for. The
keypad follows Num Lock: with it on it types its digits, with it off its
keys are Home, End, the arrows, Page Up, Page Down, Insert and Delete.
F1 to F12 send xterm's codes, also with Shift, Ctrl and left Alt held, and
so do the arrow and editing keys with those three: Ctrl+Left moves by a
word in bash. Shift+PageUp, Shift+PageDown and Shift+Insert are kept for
scrolling and pasting.

## When the screen is a mess

A binary file sent to the screen can leave the terminal with colours, or
with a scroll region of a few rows, which clearing the screen does not
undo. `printf '\033c'` does: it is the full reset that `reset` sends, and
gives a blank screen, the usual colours and an empty scrollback. Among
such bytes there can also be a question to the terminal, and the answer
is then on the command line as if typed (`1;2c`); Ctrl+U throws it away.
Output that starts a window title and never ends it swallows what
follows until nothing has been printed for a second, and shows it then.

## Tests and scripts

Without a screen:

    make demo            # scripted ls and echo; saves scratch/demo.txt and .png
    make test            # unit tests, the conformance suite, command line mistakes
    make conformance     # the conformance suite alone: bytes in, the screen to expect
    make e2e             # the real window on a virtual display, driven by scripts
    make check           # both
    make check-asan      # both again, built with the sanitizers (build/asan)

    KEEP=1 tests/e2e/run.sh basics     # one script; keep its dumps in scratch/e2e/
    tools/headless build/miniterm --script examples/demo.script

`--script FILE` runs miniterm without a person: the file types, presses
keys, moves the mouse, waits for text to show and saves the screen. Its
commands are listed in `src/script.h`.

Everything started through `tools/headless` gets an empty home folder inside
`scratch/` instead of yours. The end-to-end tests need `xvfb-run`,
`xdotool`, `xwd` and ImageMagick, and bash, vim, less, top and tmux to
run in the window. The miniterm that `make check-asan` leaves in
`build/asan` is built for finding mistakes, not for use: `build/miniterm`
is the one to run.

## Recording and replaying

To look again at what a program drew, without a window:

    ./build/miniterm --record vim.session      # use the window as usual
    ./build/miniterm --replay vim.session      # later, anywhere: prints the screen

`--record FILE` writes down everything the terminal is given while the
window is open: what the programs in it print, each size the window has,
and the moments an unfinished title was given up. `--replay FILE` opens
no window and starts no shell. It gives the same things to a terminal of
the same size, in the same order and as fast as they can be read, and
prints the screen that terminal ends with as text, one line for every
row, the way a script's `text` command saves it. It needs no display and
takes no other option but `--until` and `--bytes`; the size is in the
file.

The screen that is printed is the last one: the shell's, once vim has
quit. For the screen at an earlier moment, say how many seconds into
the recording to stop:

    ./build/miniterm --replay vim.session --until 12.5

That prints the screen as it was 12.5 seconds after the recording began,
with everything the terminal had been given by then and nothing that
came later. The time counts from when the window opened and can have
decimals, down to a millisecond. Every record in the file begins with a
line that has its time in milliseconds (`out 12480 153`), so `less` or
`grep -a` on the file shows when things were printed. A time later than
the last thing in the file gives the last screen, and a line that says
when the last thing was.

`--until` stops between two records, and what a program printed in one
go is one record, however much it drew. To stop inside one, on a line
that is half drawn, say how many bytes of output to go on for:

    ./build/miniterm --replay vim.session --until 12.479 --bytes 700

That stops at 12.479 seconds and then goes on through the next 700 bytes
the programs printed, across as many records as that takes, and prints
the screen as it is after the last of them. A change of the window's
size that comes before that byte is made; one that comes after it is
not. Without `--until` the bytes are counted from the start of the
recording. The second number of an `out` line is how many bytes its
record has, so with `out 12480 1530` in the file the example stops 700
bytes into those 1530; try other numbers to close in on the byte that
does the damage. A stop in the middle of an escape sequence or of a
character shows the screen as it is before that sequence or character
has done anything. Asked for more bytes than there are, the replay
prints the last screen and says how many there were.

What you type is not recorded, only what programs print, which includes
what the shell echoes. The recording is of the pane the window opens
with; other tabs and panes are not in it. A recording that was cut short
(the machine went down, the disk was full) is replayed as far as it
goes, with a message and exit status 1. `src/session.h` describes the
file.

## Exit status

miniterm exits with status 0 when the shell exits or the window is closed, or
a recording has been replayed, 1 when something fails (a command that cannot
be run, no display to open the window on, a script that fails, a recording
that cannot be written or replayed) and 2 for a mistake in the options.
Mistakes are reported before a window opens.

## What it does not do

`FEATURES.md` has the whole list, with what is known about each. The ones
most likely to be met:

- Text is not wrapped anew when the width changes. A narrower window cuts
  the rows on the screen at the new width, and what was beyond it does not
  come back when the window is widened again. Splitting a tab halves the
  width, so it does this every time. Lines already in the scrollback are
  kept whole. A window made taller gets empty rows at the bottom, not
  lines back from the scrollback.
- Nothing can be set: not the colours, the font, the number of kept lines
  or the keys, and programs cannot change the colours either. `--scale`
  is the one way to larger text.
- The font has ASCII, Latin-1, box drawing, block elements and the
  pictures of the VT100's graphics set. Any other character is a hollow
  box, the euro sign and curly quotes among them.
- A web address is underlined and no more: no click opens or copies it,
  and links that a program names itself (OSC 8) are not known.
- The bell does nothing.
- Of what programs can ask of an xterm, these are missing: insert mode,
  origin mode, switching wrapping off, tab stops set by the program, the
  soft reset, focus reporting, and character sets other than ASCII and
  the VT100's graphics set, which are shown as ASCII.
  The codes that are acted on are listed at the top of `src/term.h`;
  all others are recognised and skipped.
- No key closes one pane of a split tab: its shell has to exit. Tabs
  cannot be moved, and panes are two, side by side and equally wide.
- A search shows one hit at a time, with no count of them, and knows no
  regular expressions.
- A recording is of one pane, and a replay prints text only.
- The tests run on a virtual display that has no window manager. What a
  window manager adds, a title bar, a close button, an edge to drag the
  window's size by, no test covers.

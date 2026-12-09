# Changelog

## Unreleased

The first working stage: a window you can type in. `FEATURES.md` has the
full list of what works and what is planned.

### Added

- A window running the shell on a pseudo-terminal, drawn with a built-in
  8x16 fixed-width font. `-g COLSxROWS` sets the size, `--scale N` enlarges
  the font, `-e command` runs something other than the shell.
- Keyboard: text, Enter, Backspace, Tab, Escape, Ctrl combinations, arrows
  and editing keys, left Alt as Meta.
- Output: CR, LF, backspace and tab, xterm-style wrapping at the right edge,
  scrolling when the screen is full, a block cursor, UTF-8 decoding.
- Resizing the window resizes the terminal and tells the shell.
- The window closes when the shell exits; closing miniterm hangs up the shell.
- A complete escape sequence parser. Sequences that are not implemented are
  recognised and skipped, never shown as text.
- The control sequences a shell's line editor needs: cursor movement (CUU,
  CUD, CUF, CUB, CUP, HVP), erasing (ED, EL), inserting and deleting
  characters (ICH, DCH). `TERM` is `xterm-256color`.
- A long typed line wraps onto the next row and rubs out cleanly back across
  the wrap, both in bash and in a shell without a line editor: Backspace at
  the left edge of a wrapped row goes back up to the row above.
- Output that starts a window title or device control string and never ends
  it, as a binary file sent to the screen can, no longer swallows the prompt
  and everything after it: the string is given up after a second of silence
  and what it swallowed is shown.
- The escape codes full-screen programs draw with, on top of those above:
  - cursor: CHA, HPA, VPA, CNL, CPL, HPR, VPR;
  - erasing: ECH;
  - lines: IL, DL;
  - scrolling: the scroll region (DECSTBM), SU, SD, IND, RI, NEL. Line feed,
    wrapping at the right edge, IL and DL keep inside the region; CUU and
    CUD stop at its edges;
  - saving and restoring the cursor: DECSC and DECRC, SCOSC and SCORC.
- Colours and text attributes (SGR): the 16 colours, the palette of 256 and
  colours given as red, green and blue, for text and background; bold, dim,
  italic, underline and reverse. Erasing and scrolling fill with the
  background colour in force. `ls --color` and vim's syntax colours show.
  There is one font, so bold is drawn thicker and italic leaning.
- REP, which repeats the character just printed. The `xterm-256color`
  description promises it to programs.
- A program that asks for the default text or background colour gets an
  answer (OSC 10 ; ? and OSC 11 ; ?). vim asks at start, learns that the
  background is dark and takes its colours for that; before, it used the
  ones meant for a white background.
- vim and less draw correctly while they run: opening and deleting lines,
  scrolling forward and back, two windows in vim (`vim.script`,
  `less.script`).
- Script mode (`--script FILE`): keys from a file, waiting for text on the
  screen, resizing, and saving the screen as text and as PNG.
- Clear errors with a nonzero exit status, before any window opens, for
  mistakes in the options, in a script file, and for a command that cannot
  be run.
- Tests: unit tests, command line tests, and end-to-end scripts that drive
  the real window on a virtual display (`make check`). `tools/headless` runs
  anything on a virtual display with a time limit and an empty home folder.
  The `stress-*` scripts send binary and random data to the screen, resize
  the window to almost nothing while output pours, and type faster than the
  shell reads. Helpers in `tests/e2e/` press real keys, photograph the
  window and resize it from outside. `make check-asan` runs everything again
  under the address and undefined behaviour sanitizers.
- A scene per escape code: the `codes-*` scripts send each code to a screen
  filled with a pattern and save what it looks like afterwards, 40 screens
  in all, among them a sequence that arrives in pieces with pauses between
  and a row of sequences miniterm does not act on. A unit test cuts a
  stream of every code at every byte and expects the same screen each time.
- Every one of those scenes is also fed to the terminal without a window,
  whole, one byte at a time, cut in two at every offset and in pieces of
  every length (`tests/test_scenes.c`). The result must always be the same,
  and must be the screen the script saved from the window. The unit tests
  print how many scenes, bytes and cuts that was; `build/unit-tests -v`
  lists them scene by scene.
- Script mode can save the colours and attributes of every cell as text
  (`cells FILE`), and a picture a script saves is compared pixel for pixel
  with a `.expected.png` when there is one. `codes-colour.script` uses both
  for five scenes of colours and attributes.
- A script's wait for text that runs out of time now says what it was
  waiting for, not only that "the expected text did not appear": the line
  of the script, how long it waited, the text, and the screen as it was.
  The same when the shell exits while a script waits
  (`tests/e2e/script-waits.sh`).
- The test scripts no longer wait half a second or a second for a program
  to get ready, which could fail on a busy machine. They wait for text the
  program shows: a command that is to be interrupted says `running` first,
  vim shows its `background` option in a status line, `seq` is waited for
  until its numbers are on the screen. The only timed waits left are in
  the `stress-*` scripts, where a stretch of time is what is tried.
- Run on a machine kept busy on purpose, the scripts showed more places
  where they went on too early, and those are closed too: `typing`,
  `resize`, `scroll`, `colour-query` and the `stress-*` scripts now wait
  for the prompt before they type the next command or save the screen,
  and `syntax-vim` waits for vim to put the cursor back before it saves
  the picture. The Ctrl+Z test in `shell.script` stops a single process
  (`exec sleep`) instead of an `sh` that is just starting one, which hung
  when the key came at the wrong moment. The time limit for a whole script
  went from one minute to four.
- `basics.script` checks that programs are told `TERM=xterm-256color`.
- Scrollback. The last 10000 lines that scroll off the top of the window
  are kept, with their colours. Shift+PageUp and Shift+PageDown move the
  view through them a page less one line at a time, the mouse wheel three
  lines a notch. A view that is scrolled back stays on the lines it shows
  while new output arrives below; typing takes it back to the bottom.
  `clear` empties the scrollback (ED 3). A window that is made shorter
  pushes its top lines into the scrollback instead of losing them.
- Script mode: `wheel-up N` and `wheel-down N` turn the mouse wheel,
  `expect-scrolled N` waits until the view is N lines above the bottom, and
  `key shift+PageUp` scrolls. The screen a script saves, searches or shows
  in a failure message is what the window shows, so the older lines when
  the view is scrolled back.
- `scrollback.script` runs `seq 1 20000` and scrolls back through it, to the
  oldest kept line and to a place part way, where more output arrives and
  the saved screen must not change. `tests/e2e/real-scroll.sh` presses the
  keys and turns the wheel on the virtual display for real.
- A scrollbar at the right edge of the window. The thumb's height shows
  how much is kept and its place where the view is; dragging it moves the
  view, a click above or below it moves a page. It is a strip beside the
  columns: the window is six pixels wider and the shell has every column
  it was given. Script mode has `scrollbar-click ROW` and `scrollbar-drag
  ROW`; `scrollbar.script` and `tests/e2e/real-scrollbar.sh` try it, the
  second with the display's mouse. The pictures kept in the repository
  were made again with the strip; each equals its old version pixel for
  pixel left of it.
- Selecting with the mouse. A drag with the left button selects by
  characters, a double click a word (a path or a web address is one word),
  a triple click a line; dragging on selects by words or lines. Selected
  text is shown with its colours swapped. It works in the scrollback and
  from there into the screen, and the selection stays on its text when
  the view is moved and when new output pushes the text up. Lines that
  wrapped at the right edge are copied as one line. With the button down,
  the wheel extends the selection past what the window shows. A selection
  is given up when its text is written over or erased.
- Copy and paste, as in xterm. Letting go of the button gives the
  selection to the X primary selection, which the middle button pastes,
  and leaves the clipboard alone. Ctrl+Shift+C copies the selection to
  the clipboard; Shift+Insert and Ctrl+Shift+V paste the clipboard.
  Neither of the Ctrl+Shift keys is sent to the shell. Newlines are sent
  as Enter and control characters are left out of pasted text.
- Shift and a click carry the selection on to the clicked place: the
  nearer end moves there, by characters, words or lines as the selection
  was made.
- Full reset (RIS, `ESC c`), which `reset` sends: the screen, the
  scrollback, the cursor, the style, the scroll region and the saved
  cursor are as at the start. Without it there was no way back from a
  binary file on the screen that had left a scroll region of a few rows.
- Bracketed paste (mode 2004): a program that asks for it, as bash does
  while it reads a command line, gets pasted text between two marks and
  can tell it from typing. Pasting several lines into bash no longer runs
  them one by one.
- Script mode: `click`, `double-click`, `triple-click`, `drag`,
  `drag-start`, `drag-end`, `shift-click` and `middle-click` work the mouse
  on cells of the window; `selection`, `clipboard` and `primary` save the
  selected text and what the two X selections hold; `set-clipboard` puts
  a text on the clipboard as another program would.
- `select.script`, `paste.script` and `bash-paste.script` select and paste
  with those; `tests/e2e/real-select.sh` does it with the display's mouse
  and a second program, `tools/x-selection.c`, that reads and owns the X
  selections.

- The alternate screen (DECSET and DECRST 1049, 1047 and 47; 1048 for
  the cursor alone). vim, less and other programs that fill the window
  get a screen of their own, and when they quit the shell's screen is as
  it was: its text and colours, the cursor, and the scrollback, which has
  nothing of theirs in it. The alternate screen keeps no lines. A
  selection is given up when the screen changes, and a window resized
  meanwhile resizes both screens.
- Show and hide the cursor (DECTCEM): top no longer has a cursor block
  in its picture.
- Application cursor keys (DECCKM): the arrow keys, Home and End are sent
  as `ESC O` and a letter to a program that asks for that. less knows
  them in that form only, so its arrow keys, Home and End work now.
- The keypad. With Num Lock on it types its digits; with it off, or with
  Shift held, its keys are Home, End, the arrows, Page Up, Page Down,
  Insert and Delete. Before, it did nothing with Num Lock off.
- A full reset (`ESC c`, `reset`) also goes back from the alternate
  screen, shows the cursor and ends application cursor keys.
- Script mode: `scrollback FILE` saves every kept line as text; the
  keypad's keys are `KP0` to `KP9`, `KPPoint`, `KPEnter`, `KPDivide`,
  `KPMultiply`, `KPMinus` and `KPPlus`, with `numlock+` in front for Num
  Lock on.
- `fullscreen-vim.script` and `fullscreen-less.script` open a real C
  file in vim and in less from a shell with forty coloured lines behind
  it, move about with the arrow keys and the keypad, and quit. The
  shell's screen, the colours of its cells and its scrollback are saved
  before and after, and pictures of the shell before, of the program
  open, and of the shell after are kept in the repository
  (`tests/e2e/fullscreen-*.expected.png`). `fullscreen-resize.script`
  resizes the window under vim. `codes-alt.script` has seven scenes for
  the codes themselves. `tests/e2e/real-keypad.sh` presses the keypad on
  the display's keyboard, with the display's Num Lock off and on.
  `tests/e2e/top.sh` runs top. `tests/e2e/tmux-reference.sh codes-alt`
  gets the same screen from tmux for five of the seven scenes; the two
  that differ are in `FEATURES.md`.
- The new scripts hold on a busy machine as the older ones do: `make
  check` passed 20 times in a row with three busy loops per processor,
  after a first trial of 15 in 20. Both causes were in the scripts. vim
  erases its ruler when the terminal's answer about its colours arrives
  early, one start in fifty under load, so a script that waited for
  `1,1 Top` ran out of time; the vim scripts press Down and Up first and
  wait for the ruler each time. The less script waited for a row that
  was already there after the first of two keys; it waits for a row of
  its own after every key now.

- Function keys. F1 to F12 send what xterm sends and the
  `xterm-256color` description promises: `ESC O P`, `Q`, `R`, `S` for F1
  to F4 and `ESC [ 15 ~` to `ESC [ 24 ~` for F5 to F12. Before, they sent
  nothing, so F1 in vim was dead. With Shift, left Alt or Ctrl held they
  send xterm's forms with the modifier in them (`ESC [ 1 ; 2 P`,
  `ESC [ 15 ; 5 ~`), which vim takes for `<S-F1>` and `<C-F5>`.
- Script mode: `key F1` to `key F12`, with `shift+`, `ctrl+` and `alt+`.
  `function-keys.script` presses them in vim; `tests/e2e/real-keys.sh`
  presses them on the display's keyboard.
- Shift, Ctrl and left Alt with the arrow keys, Home, End, Insert, Delete,
  Page Up and Page Down send xterm's codes for them (`ESC [ 1 ; 5 D` for
  Ctrl+Left, `ESC [ 3 ; 2 ~` for Shift+Delete). Before, the modifier was
  dropped and the plain key sent. Ctrl+Left and Ctrl+Right in bash now
  move by a word, and vim sees `<S-Right>`, `<C-Home>` and the rest.
  `modifier-keys.script` tries both; `tests/e2e/real-keys.sh` presses
  the keys on the display's keyboard.
- Mouse reporting (modes 1000, 1002, 1003, and 1006 for the SGR form). A
  program that asks for the mouse gets the clicks, the drags and the
  wheel, and miniterm does nothing with them itself. In vim with `set
  mouse=a` a click puts the cursor where it was clicked, a drag selects
  in vim and the wheel scrolls the file; before, the click started a
  selection in miniterm and the wheel did nothing. With Shift held the
  mouse selects and pastes as before, as in xterm, and so it does while
  the view is scrolled back.
- Script mode: `right-click`, `move` and `shift-drag`.
  `mouse-vim.script` works the mouse in vim, `mouse-reports.script`
  shows what a program is sent in every mode, and
  `tests/e2e/real-mouse.sh` does both with the display's mouse.
- The wheel scrolls less, and any other program on the alternate screen
  that has not asked for the mouse: each notch is sent as three Up or
  Down keys (xterm's alternate scroll). Before, the wheel did nothing
  there. A program can switch it off and on with mode 1007.
  `wheel-alt.script` tries it in less, in vim and with `cat -v`;
  `tests/e2e/real-mouse.sh` turns the display's wheel in less.
- Cursor styles (DECSCUSR, `ESC [ n SP q`): a program can make the cursor
  a block, an underline or a bar, and have it blink. Before, the code was
  skipped and the cursor was always a block, so vim set up to show a bar
  while inserting showed a block. A cursor blinks only when a program
  asks for that; it is shown again at once when a key is typed or
  something is written.
- Script mode: `expect-cursor-shape`, `expect-cursor-dark` and
  `expect-cursor-lit`. `cursor-shape.script` has pictures of the three
  shapes and of vim's insert and replace cursors;
  `tests/e2e/real-cursor.sh` photographs the window while the cursor
  blinks.
- A program that asks which terminal this is gets an answer, in xterm's
  form: `ESC [ ? 1 ; 2 c` to `ESC [ c` (a VT100 with advanced video) and
  `ESC [ > 0 ; 277 ; 0 c` to `ESC [ > c` (version 277). Before, neither
  was answered. vim asks the second when it starts and now has
  `v:termresponse`. `device-attributes.script` asks both.
- A program that asks where the cursor is gets an answer (DSR 6,
  `ESC [ 6 n`): `ESC [ row ; column R`, as xterm gives it. vim asks this
  twice when it starts. The status question (`ESC [ 5 n`) is answered
  too, with `ESC [ 0 n`. `cursor-report.script` asks both.
- Glyphs for Latin-1, U+00A0 to U+00FF: accented letters and signs such
  as the pound, the degree and the fractions are drawn as themselves.
  Before, every character outside ASCII was a box. Characters outside
  Latin-1 still are.
- The replacement character U+FFFD has a glyph of its own, a question
  mark in a diamond. Before, bytes that were not UTF-8 gave the same box
  as a character the font does not have.
- `codes-utf8.script` puts characters outside ASCII and bytes that are
  not UTF-8 in the window, which no script did, and keeps three pictures;
  `utf8-typing.script` types accented letters into `sh`.
- Box drawing and block elements, U+2500 to U+259F, all 160: light,
  heavy, double, dashed and rounded lines, diagonals, blocks, quadrants
  and shades. Lines go on from cell to cell without a gap, so tmux's
  pane borders and the frame of a dialog are unbroken lines. Before,
  each of these characters was a hollow box. They are drawn by rule
  (`src/boxes.c`), not as pictures, and bold and italic leave them as
  they are.
- Wide characters take two cells: Chinese, Japanese and Korean,
  fullwidth forms and most emoji. Which ones is taken from the C
  library, so the cursor and the text after them are where bash expects
  them: typing them, moving over them, rubbing them out and a command
  line of them longer than the window all work (`wide-programs.script`,
  which tries vim as well). A wide character that does not fit at the
  end of a row goes to the next whole; half of one never stays behind
  when the other half is written over or erased; the cursor on one is
  two cells wide; a selection takes it whole. There are no glyphs for
  them: each is drawn as a box two cells wide.
- Combining marks are kept: `e` followed by a combining accent is an
  accented e in one cell, and it is copied, searched and written to the
  scrollback as the letter and its mark. A cell keeps up to two marks.
  The mark goes on the character before the cursor. In bash, typing such
  a letter, moving over it and rubbing it out leave the cursor where
  bash has it; vim and tmux were tried too (`marks-programs.script`).
- The marks are drawn: a pair that Latin-1 has as one character looks
  exactly like that character, and 24 marks are drawn by rule on any
  letter (accents over it, the horn, cedilla, ogonek, dot and comma
  under it, lines and strokes through it), with room made over capitals.
  `codes-marks.script` keeps pictures; `tests/test_marks.c` checks the
  cells, the text and the glyphs.
- `src/width.c` with a table made from the C library by
  `tools/width-table.c` (`make width-table`); `tests/test_wide.c`
  compares the two for every character, and fails on purpose when an
  upgrade of the C library has changed its table, until the table is
  made again.
- tmux runs inside miniterm: `frames.script` splits its window into
  three panes and keeps a picture of it, and one of a dialog box.
  `codes-boxes.script` shows all 160 characters and frames in every kind
  of line; `tests/test_boxes.c` checks the edges of every glyph.

### Changed

- A character that takes no cell (a combining accent, the joiner inside
  an emoji, a variation selector) no longer takes one. It used to get a
  cell and a box, which put everything after it one cell to the right of
  where the shell had it. It now stays with the character before it
  (see Added).
- A cell is 24 bytes, up from 16, for the two marks it can hold: a full
  scrollback of lines 80 characters long is about 19 MB, up from 13.
  `screen_row_text` needs a buffer of `cols * CELL_TEXT_MAX + 1` bytes.
- `screen_put` says how many cells the character took.
- Bytes that are not UTF-8 are replaced by the rule the Unicode standard
  recommends: one U+FFFD for the bytes of a character that is cut short,
  and one for each byte that can stand nowhere. What UTF-8 forbids (a
  character written in more bytes than it needs, a surrogate, a number
  past U+10FFFF) is now one U+FFFD per byte; it was one for the whole
  sequence, except for `C0` and `C1`. Nothing after a broken sequence was
  lost before, and nothing is now; the tests say so for 732540 strings.
- With the window made shorter, the saved cursor goes up with its line,
  as the cursor does.
- Selecting no longer replaces what is on the clipboard. The selection
  goes to the primary selection only; Ctrl+Shift+C is what copies it to
  the clipboard.
- `expect` in a script reads a line that wraps at the right edge as one
  line, so the text it waits for may run on into the next row.
  `expect-row` is unchanged.
- The build links Xlib (`-lX11`) besides SDL2 and zlib.
- `AGENTS.md` says to open windows with `tools/headless` and not with
  plain `xvfb-run -a`, which is what made windows fail to open at random.
- `FEATURES.md`: the item about full-screen programs is ticked for vim
  and less only. top has an unticked item of its own.
- A click or a drag in a program that has asked for the mouse is no
  longer a selection in miniterm, and the wheel there no longer moves
  the view: the program gets them. Shift with the mouse does what the
  mouse did before.
- The wheel on the alternate screen types arrow keys into a program that
  has not asked for the mouse. Before, it did nothing there.
- `codes-alt.script` no longer turns the wheel on the alternate screen,
  where it now sends keys. `stress-sh.script` and `stress-bash.script`
  press Ctrl+U after the noise, which may hold a question that miniterm
  now answers on the command line.
- `FEATURES.md`: the one item "Replies" is now an item for each question
  that is answered and one for each that is not.

### Known breakage

Nothing known at the moment. The two entries that stood here, about
full-screen programs having no screen of their own and their pages going
into the scrollback, are answered by the alternate screen above. Still
missing for such programs from section 2 of `FEATURES.md`: insert,
autowrap and origin mode, tab stops, the line-drawing character set and
the window title.

### Open questions

Found along the way and not settled; each is an unticked item in
`FEATURES.md`.

- bash goes on editing its command line when Ctrl+C reaches it in the
  moment between drawing the line and waiting for a key: nothing more
  comes from it, and the line is still there at the next key. Seen in 6 of
  210 runs of `wrap-bash.script` on a busy machine, where the script sent
  the key within a millisecond of the line being drawn. miniterm had read
  everything bash wrote, so this looks like bash's own; a person is not
  that fast, and it was not looked into further.
- Pasting from a program that is slow to hand over its text: SDL is
  believed to give up after a second. Not tried.
- Which lines xterm keeps in its scrollback. Here it is those that scroll
  off the top while the scroll region starts at the first row, including
  those SU pushes out, from memory.

- Whether xterm treats the lesser alternate screen modes as miniterm
  does: 47 keeping what was left on the other screen, 1047 blanking it
  on the way back, 1048 sharing its saved cursor with DECSC, and `ESC [ ?
  1049 l` doing nothing on the shell's screen. From memory; tmux differs
  on 47 and has no 1048. vim and less use 1049 only.
- top on a screen of its own. It does not ask for one, so it has none,
  and no rule is known that would give it one without guessing which
  program is running.
- Which column IL and DL leave the cursor in: the first one here, its old
  one in tmux. xterm would decide it, and there is none on this machine.
- A program that asks for a palette colour or the cursor colour (OSC 4 and
  OSC 12 with a question mark) gets no answer; only the default text and
  background colours are answered.
- Ctrl+Z in the instant a command starts another process left the job
  hanging, neither stopped nor finished, in 4 of 6 runs on a busy machine.
  Whether miniterm has a part in that is not known; the test no longer
  presses the key at that moment.

- What xterm itself does, where the work on full-screen programs went by
  memory. The codes of the keys are those of the `xterm-256color`
  description and were tried in vim, less and bash; these were not
  compared with anything:
  - which answer to "which terminal": a VT100 and version 277 here, a
    VT420 with a list of what it can do in an xterm left as it comes;
  - the wheel on the alternate screen: on from the start here, to be
    switched on in xterm, and how many keys a notch sends there;
  - the cursor: whether `ESC [ 0 SP q` blinks, how long it is shown and
    gone, whether typing shows it;
  - the mouse: each of modes 1000, 1002 and 1003 taking the place of the
    last, a movement with no button reported as button 3, and what is
    sent in the old form past column 223;
  - the column reported for a cursor that has just written in the last
    column;
  - Shift with the keys of the keypad.
- What vim asks or sets up when it starts and miniterm skips: the
  terminal's names for keys and colours (`DCS + q`), whether the cursor
  blinks (`ESC [ ? 12 $ p`), focus reporting (mode 1004), keys with
  modifiers told apart (`ESC [ > 4 ; 2 m`) and what that is set to, and
  the window title put away and taken back. vim shows nothing of this
  and works without. The first two it asks only since it is told which
  terminal this is and where the cursor is.
- While a program has the mouse, Shift with the middle button and Shift
  with the wheel paste and move the view by the same rule as Shift with
  a drag. Nothing tries them.
- A character the C library does not know is one cell and a box in
  miniterm, and to bash a part of the letter before it with no width.
  Left and Backspace over the two come out right; Right over them
  leaves bash's cursor one cell short. Seen with U+0378. Giving such a
  character no cell would agree with bash and hide the character.
- A key pressed in the moment vim starts can make vim show a piece of
  the terminal's answer about its background colour in its bottom line
  for up to half a second (2 of 3 runs of a script that pressed End at
  once). Nothing is typed into the text. Whether that is vim's own in
  any terminal that answers is not known.
- What xterm does with combining marks: which cell a mark joins when
  the cursor was moved, how many it keeps for a cell, and whether REP
  repeats them. Here: the cell before the cursor, two, and no.
- Emoji that terminals count differently from the C library (a sign
  with a variation selector, a flag): miniterm follows the C library,
  programs with tables of their own may not.

### Fixed

- Backspace in a program that leaves editing the line to the kernel
  (`cat`, `sh`) took the last byte of an accented letter off the line and
  left the rest: the screen showed the letter gone, and the program read
  half of it. The kernel is now told that input is UTF-8 (`IUTF8`).
- miniterm opens one window. SDL used to open one, close it and open
  another, in order to draw through OpenGL: a flash at start, and a window
  that was gone for whoever had just found it.
- Without a display that can be reached, miniterm says so and exits with
  status 1. It used to run the shell with no window and exit with 0.
- An X error about a window that no longer exists does not end miniterm.
  Two things could bring one about: a program that asked for the selection
  and was closed before the answer, and miniterm's own window being closed
  while SDL's wake-up message for it was on its way. The second made
  miniterm exit with status 1 and an X error, 6 times in 4000 closes of
  the window on a busy machine.
- The failures `make check` had now and then, on a quiet machine and more
  on a busy one, are found and fixed: with three busy loops per processor
  it passed 20 times in a row. Besides the three fixes above:
  - `tools/headless` starts the virtual display with `-noreset`. It used
    to start itself afresh whenever its last client left, and turned
    miniterm away when it connected at that moment ("the window never
    appeared");
  - the helpers wait for the window, for files and for selections
    themselves and not for two seconds (`tests/e2e/lib.sh`), and take the
    photograph of the window until it is the saved picture;
  - `stress-sh.script` and `stress-bash.script` find `count=600` when it
    falls across the right edge, and reset the terminal after the binary
    file and the random bytes, which now and then left a scroll region of
    three rows behind;
  - `bash-paste.script` pastes three lines of which the last is longer,
    so that the place it waits for the cursor to be in is reached only
    when all three are drawn. Its expected screens and two pictures were
    made again: lines 98 to 100 where 21 to 23 were;
  - `window-picture.sh` no longer types a command before the prompt has
    come, and `default-shell.sh` does not depend on where the output of
    its command lands;
  - `wrap-bash.script` clears its last line with Ctrl+U: bash lost a
    Ctrl+C that reached it while it was drawing the line;
  - `ask-colour.sh` waits ten seconds for the terminal's answer, not one,
    and reads no further than the answer is long.
- New in the tests: `tests/e2e/one-window.sh` with
  `tools/count-windows.c`; `tests/e2e/late-x-error.sh` with
  `tools/late-x-error.c`; "no display" in `tests/cli.sh`;
  `x-selection leave` in `real-select.sh`; `expect` across a wrap in
  `wrap-sh.script` and `test_screen.c`; a full reset in
  `codes-scroll.script` and `test_term.c`.
- A selection whose first lines were dropped from a full scrollback was
  cut down to the lines that were left: the mark stayed at the top of the
  window on the rest, and copying took less than had been selected. The
  selection is now given up whole when its first line is dropped, and a
  drag that is still going on ends there.
- less garbled the screen when scrolling back, and anything else that
  needed scroll regions, inserting and deleting lines or reverse scrolling
  drew wrongly. Those codes are implemented now.
- Ctrl+? sent the wrong control character and typed a `?` as well. On a
  keyboard where `?` is Shift+/ it now sends DEL like xterm, and a key press
  that was sent as a control character no longer types its letter too.
  Found by the first test that presses these keys for real.

### Checked item by item

Every ticked item in section 1 of `FEATURES.md` now has under it the test
or script that would fail if it broke. Seven things turned out to be ticked
with nothing behind them. Tests were added for all seven, and they are
ticked again:

- the default shell when there is no `-e` (`tests/e2e/default-shell.sh`);
- what the window on the display shows: a photograph of the window must
  equal the saved picture pixel for pixel (`tests/e2e/window-picture.sh`);
- `--scale N` (the same test at scale 2);
- resizing the window from outside (`tests/e2e/outside-resize.sh`);
- Ctrl+^, Ctrl+_, Ctrl+@, Ctrl+? and Ctrl with the digits 2 to 8; left Alt
  with letters, Tab and Escape; Insert and Page Down: unit checks, and
  `tests/e2e/real-keys.sh`, which presses them on the display's keyboard
  and compares what `cat -v` in the window received.

Still unticked there, because nothing can prove them on this machine or
nothing does yet:

- the close button and dragging the window's edge under a real window
  manager (there is none here);
- which shell is started when `$SHELL` is not set: the test sees that one
  starts, not which.

### Known limits

- top keeps drawing on the shell's screen and leaves its last picture
  there, with one line of it in the scrollback: it does not ask for the
  alternate screen. `tput smcup; top; tput rmcup` gives it one.
- The keypad's `/ * - +` and Enter send what the same keys of the main
  keyboard send, also to a program that has asked for the application
  keypad: less and top do not know xterm's codes for them. The 5 with
  Num Lock off sends nothing.
- The wheel on the alternate screen is sent as arrow keys from the
  start; in xterm that has to be switched on first, from memory. A
  program there that reads lines sees the arrows as typed text.
- Of the ways a program can ask for the mouse, mode 9 and the forms 1005
  and 1015 are not there. In the old form (no 1006) a click past column
  or row 223 is not reported.
- Keys past F12 send nothing.
- A binary file or line noise on the screen can leave `1;2c` or
  `0;277;0c` on the command line: the bytes contained the question
  which terminal this is, and that is the answer. As in xterm. Ctrl+U
  clears it. The same goes, more rarely, for the answer to where the
  cursor is (`12;1R`).
- The third "which terminal" question (`ESC [ = c`) and the cursor
  position asked with a question mark (`ESC [ ? 6 n`) are not answered.
  Nor is what vim asks once it has its other answers: the terminal's
  names for keys and colours, and whether the cursor blinks.
- The cursor blinks only for a program that asks with DECSCUSR; the
  older mode 12 is skipped. The cursor does not turn hollow when the
  window is not the one typed in.
- Shift with Page Up, Page Down and Insert scrolls and pastes and is not
  sent to the program. Shift with a key of the keypad is not sent as a
  modifier: it gives the plain arrow or editing key.

- Output that stops in the middle of a control sequence (`ESC [` without its
  final letter) hides what follows up to the next letter. In `sh` that is
  the prompt and the first letter typed, and Enter does not help; bash is
  not affected. xterm behaves the same, and this is left as it is on
  purpose: a timeout would put stray characters into full-screen programs.
- Keys that SDL has no name for never arrive. Linefeed is one: `xdotool
  type` presses it for a newline, so a newline typed that way is lost.
- Ctrl combinations on keyboard layouts without Latin letters are unchecked.
  They go by the letter the key types, not by the key's position.
- Bold text keeps its colour; xterm by default shows bold text in the first
  eight colours in their bright versions.
- Strikethrough, hidden and blinking text are not drawn.
- A drag past the window's edge does not scroll.
- The number of kept lines is fixed at 10000. Text is not wrapped anew when
  the window's width changes, and a window made taller does not get lines
  back from the scrollback.
- Characters outside ASCII, Latin-1, box drawing and block elements are
  drawn as a box: the euro sign, curly quotes, arrows, and every wide
  character, as a box two cells wide.
- A character keeps two combining marks; more are dropped. Marks other
  than the 24 of the Latin alphabet that the font has are kept and
  copied but not drawn, and none is drawn on a wide character.
  Characters outside Latin-1 that are a letter and a mark as one
  character (`š`, `ő`) are still a box.
- Backspace after a letter with a combining mark in `sh` or `cat` takes
  the mark off the line and rubs the letter out on the screen: the
  kernel again.
- Backspace over a wide character in `sh` or `cat`, where the kernel
  does the rubbing out, leaves the cursor one cell too far right. The
  kernel does not know how wide a character is.
- A character cut short at the very end of the output is not shown as a
  replacement character until something follows.
- A program that draws frames without UTF-8 in its language settings
  uses the VT100's line-drawing character set, which is not there: the
  frame is letters, `lqqqk`. tmux does this too unless started with `-u`
  or with UTF-8 settings.
- mc has not been tried; it is not on the development machine.
- Never run on a real display or under a window manager; the close button of
  a window manager is untested.

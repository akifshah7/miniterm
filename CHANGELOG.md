# Changelog

## 1.0.0 (2026-12-09)

The first release. `FEATURES.md` has the full list of what works and what
is planned.

### 1.0.0, line drawing and a key to close a tab: the day's end (2026-12-09)

The four entries below say more about each.

- The day began with three measurements, because output had seemed
  slow, and nothing was changed for them. On the `-O2` build under
  `tools/headless`, `cat` of a build log of 20 MB is through in about
  0.7 seconds at 80x24 (0.58 to 1.01 over the window sizes, shells and
  kinds of text tried). Ctrl+C in the middle of it has the prompt back
  in 5 milliseconds (the median of 50 presses, 13.4 at worst). With all
  10000 lines kept and full, miniterm takes 31 MB at 80x24, 48 MB at
  150x60 and 62 MB at 240x60. The slowness was not found again and is
  put down to the `build/asan` build, which was not timed.
- miniterm is version 1.0.0 and says so with `--version`; `--help` and
  `README.md` are finished.
- Frames drawn in the VT100's graphics character set are frames:
  `ESC ( 0`, `ESC ) 0`, SO and SI, and 15 new glyphs.
- `FEATURES.md` lost 43 unticked items that were notes and not
  features.
- Ctrl+Shift+W closes the tab in front, and asks first when something
  runs in it besides a shell.
- Found on the way and unticked in `FEATURES.md`: no test times output
  or measures memory, so the numbers above are by hand; the window's
  close button does not ask, which is left so for now; a job running in
  the background of `sh` outlives a tab that is closed over it (bash
  ends its jobs, and stopped jobs are ended under both); and while the
  question stands a middle click still pastes into the program, and a
  program that ends leaves the question standing. `FEATURES.md` has 206
  items ticked and 101 unticked.
- Everything was run again at the end, with nothing to fix: `make
  check` and `make check-asan` pass with 234 lines of `ok` (228 this
  morning), 5942 unit checks (5773), 88 scenes fed in pieces (83) and
  195 conformance cases (168). `tests/conformance/tmux.sh`, which is
  run by hand, says what it said after the line drawing: tmux 3.4 shows
  the screen of 167 cases and another for 28.

### Ctrl+Shift+W closes a tab (2026-12-09)

- Ctrl+Shift+W closes the tab in front. Until now a tab went only when
  its shell exited, so closing one meant typing `exit` or Ctrl+D, and
  first ending whatever ran there. The shell and what runs in the tab
  are hung up on, as they are when the window is closed. A tab that is
  split goes with both its panes. The tab to its right comes to the
  front, or the one to its left when it was the last.
- In the only tab the key closes the window, and miniterm exits with
  status 0.
- A tab where only a shell waits at its prompt goes at once. When
  anything else runs there the key asks first, on the last row of the
  focused pane: `vim is running. Close the tab? (y/n)`. y closes the
  tab and ends the program; n and Escape keep it; no other key does
  anything until one of those, and none of them reaches the program.
  Jobs that are stopped or in the background count, and so does a
  program started with `-e` that is not a shell. The window's close
  button still does not ask.
- A key that is held down closes one tab: the repeats the keyboard sends
  are not taken for presses.
- The key is no longer sent to the program, which used to get Ctrl+W
  for it. There is still no key that closes one pane of two.
- What runs in a tab is read from `/proc`: every process in the session
  of a pane's shell but the shell (`pty_others`), and the pane's own
  program by its name (`pty_name`), which is a shell if it is the
  user's, `sh` or listed in `/etc/shells`. The question is a notice
  that `render.c` draws over the last row of a pane, in four wordings
  of which the longest that fits is shown.
- Tests: `close-tab.script` (four pictures) and `command-close.script`,
  for which a script can wait for the question with `expect-question`;
  `real-tabs.sh` with the key held down and x, n and y pressed for
  real; `test_pty.c` (`test_names`) and `test_render.c`
  (`check_notice`). Taken out one at a time, asking at all, counting a
  pane's own program, telling a shell by its name, counting stopped
  jobs, taking the question back when the tab is left and dropping the
  key's repeats each fail a test. Tried by hand with vim under bash, in
  front and stopped with Ctrl+Z: both ask.

### FEATURES.md without the items that are not features (2026-12-09)

- 30 unticked items are taken out of `FEATURES.md`, which has 110 left:
  those that said a thing was never tried or seen (a real window
  manager's title bar, close button and edges, a real mouse, mc, a full
  disk, long pastes), and those that asked whether xterm does the same.
  They were notes on what the tests do not reach, not things to build.
  What the tests run on is still said in `README.md` ("What it does not
  do") and, for the conformance suite, in its own `README.md`.
- 13 more are taken out as things nobody will miss, which leaves 97:
  which column IL and DL leave the cursor in, the rest of tmux inside
  miniterm, a program that names a row and goes on with a wrapped line,
  Ctrl on non-Latin keyboard layouts, extending a selection with the
  right button, mouse modes 9, 1001, 1005 and 1015, F13 to F24, Shift
  with a keypad key, addresses longer than 2048 characters, an address a
  program underlined itself, keys SDL has no name for, moving a tab, and
  panes of unequal width. Nothing in the program changes: what it does
  in each of these cases is as before.

### The VT100's line drawing characters (2026-12-09)

- Frames that a program draws in the VT100's graphics character set are
  frames now. Programs do that when the language settings do not say
  UTF-8: they send `ESC ( 0`, then letters, `lqqqk` for the top of a box,
  then `ESC ( B`. miniterm skipped the two codes and showed the letters:
  `LC_ALL=C whiptail --msgbox x 8 30` was a box of `l`, `q`, `k` and `x`,
  and so were tmux's borders without `-u` and the tree of `pstree -G`.
- What is there: `ESC ( 0` and `ESC ( B` for the first set, `ESC ) 0` and
  `ESC ) B` for the second, and SO and SI to go from one to the other.
  All 32 characters of the graphics set are turned into the characters
  Unicode has for them before they reach the screen, so the cells hold
  box drawing characters, and copying, searching and the scrollback see
  what they see when a frame comes as UTF-8. The sets are saved and
  restored with the cursor, go along to the alternate screen and back,
  and are ASCII after a full reset. REP repeats the picture.
- A set that is neither of the two (`ESC ( A`, the British one, and the
  rest) is counted as skipped and taken for ASCII, so that a program
  which leaves the graphics set that way has letters again. G2, G3 and
  the shifts that go with them are still skipped. Both are unticked in
  section 2 of `FEATURES.md`.
- The font has the 15 pictures of that set it lacked: a diamond, the
  names of six control characters, a horizontal line at four more
  heights, and less-or-equal, greater-or-equal, pi and not-equal. They
  show as themselves when sent as UTF-8 too. The lines run from edge to
  edge and are not changed by bold or italic.
- Tests:
  - `vt100-frames.script` runs whiptail and tmux without UTF-8; the
    screens and the pictures must be those of `frames.script`, pixel for
    pixel, and its `.expected` files are copies of them. Before the
    change the dialog's top row was `lqqqqk`.
  - `codes-charsets.script`: five scenes, two with pictures, which
    `test_scenes.c` also feeds in pieces (88 scenes now, 83 before). It
    compares the sets and the saved sets as well.
  - `test_term.c` (`test_charsets`) and `test_font.c` for the new
    glyphs.
  - `tests/conformance/charset-graphics.txt`, 27 cases; the suite has
    195. `tests/conformance/tmux.sh` now reads the mark tmux puts on a
    cell of the graphics set, and tmux 3.4 shows the screen of 26 of the
    27: it does not have the British set and stays in the graphics set.
    Over all files it is 167 of 195.
  - Taken out one at a time, saving the sets, restoring them, handing
    them to the other screen, resetting them, SO, and telling the second
    set from the first each fail at least one unit check, and all but
    the reset of the saved sets a conformance case too.
  - Two older tests named `ESC ( B` or `ESC ( 0` among the codes that
    are skipped; they name sets that still are (`ESC ( A`, `ESC ) 4`).
- `make check` and `make check-asan` pass with 232 lines of `ok`, 5866
  unit checks and 195 conformance cases.
- Docs: the README's "Characters" and "What it does not do", a point in
  `DESIGN.md` ("The VT100's character sets are kept with the pen, and
  the cell gets the picture"), section 2 and 4 of `FEATURES.md`, and
  the conformance suite's `README.md`.

### Version 1.0.0 (2026-12-09)

- miniterm has a version, 1.0.0, and says it: `miniterm --version` prints
  `miniterm 1.0.0`. Before, no version was written down anywhere, in the
  program or beside it. It is one line in `src/main.c`
  (`MINITERM_VERSION`), which `--version` and `--help` both print, and
  it is named in `README.md` and in the heading above. The number in the
  answer to "which terminal is this" (277) and the one in the first line
  of a recorded session (1) are not miniterm's version and stay.
- `--help` covers what was missing from it: which shell is run and the
  `TERM` it is given, the limits of `--scale`, `--version`, the search
  box, programs that take the mouse, the wheel in programs that fill
  the window, web addresses, the most tabs and panes there can be, the
  Meta key, and which keys miniterm keeps for itself. 76 lines, none
  longer than 74 characters.
- `README.md` has headings, and what it did not say: what is needed to
  build and to run the tests, which shell is run, a table of miniterm's
  own keys, colours and text styles, tmux, the rules of a paste, the Meta
  and Ctrl keys, the limits on tabs and panes, how to get out of a screen
  that a binary file left in a mess, that `build/asan` is not the build
  to use, and a section "What it does not do" with the unticked items of
  `FEATURES.md` a person is most likely to meet.
- `tests/cli.sh`: `--version` prints the version with status 0, and
  `--help` names the same one.
- `make check` passes with 229 lines of `ok`, one more than before.
  `make check-asan` was not run again for this.

### Recording, replaying and a conformance suite: the day's end (2026-12-09)

The five entries below say more about each.

- A session can be written down and looked at again without a window:
  `miniterm --record FILE` while the window is used, `miniterm --replay
  FILE` to print the screen the recording ends with, `--until SECONDS`
  for the screen at a moment in it, and `--bytes N` to go on from there
  to a byte in the middle of what a program printed, where a line is
  half drawn.
- A conformance suite is begun in `tests/conformance/`: cases that are
  the bytes going in and the screen to end up with. 168 of them, for
  the thirteen cursor movement codes and for EL and ED. miniterm passes
  all; none of them showed it wrong.
- Everything was run again at the end, with nothing to fix: `make
  check` and `make check-asan` pass with 228 lines of `ok` (143 this
  morning), 5773 unit checks (5099), 83 scenes fed in pieces and 168
  conformance cases. `tests/conformance/tmux.sh`, which is run by hand,
  says what it said before: tmux 3.4 shows the screen of 141 cases and
  another for 27.
- `FEATURES.md`: the recording, the replay, its two stops and the suite
  are ticked in sections 1 and 2, and the cursor and erase items there
  name the suite's files among what would fail. Unticked, new today:
  - only the pane the window opens with is recorded;
  - a replay prints the text of the screen and nothing else, and never
    a view that was scrolled back;
  - a recording does not say when it ended, and its times are those of
    the reads, to the millisecond;
  - nothing says which byte of a record drew what;
  - a disk that fills up while recording has not been tried;
  - the suite's screens are xterm's as read and remembered, with none
    here to try them on. tmux differs on 27: the 16 for HPR and VPR,
    which it does not have, and 11 that are all about where the cursor
    is after a character in the last column (CUB, VPA, EL, ED). Those
    stay on xterm's side, as asked. Least sure among them: that the
    character after an EL or ED there is written in the last column;
  - the suite has no other codes yet.
- Found about the tests, all in the new `record-vim.script`, and fixed
  there:
  - a script that types the next command as soon as the last one's
    output shows can be ahead of the prompt. It failed one run of
    twelve on a busy machine, and waits for the cursor behind the
    prompt now;
  - a row that vim's `:echo` writes can be gone again when vim draws
    itself anew for a new window size, so the script waits for a row
    that only the new width has;
  - vim leaves insert mode a second after Escape, not at once: a wait
    for quiet has to be longer than that before the screen is saved.

### The erase codes in the conformance suite (2026-12-09)

- `tests/conformance/erase-el.txt` and `erase-ed.txt`: EL, 20 cases, and
  ED, 22. miniterm passes all 42, given the bytes at once and one at a
  time; the suite has 168 cases now. Nothing in `src/` changed.
- In them: each way of erasing (to the end, from the start, all, and
  for ED 3, which leaves the screen alone), that the cursor's own cell
  goes and the cursor stays, the first and last cell, a number that
  means nothing, a scroll region for ED, and both codes after a
  character in the last column.
- tmux 3.4 shows the same screen for 34 of the 42. The other eight are
  the cases after a character in the last column, four for each code,
  and are the same disagreement as the three of the cursor codes, which
  were kept on xterm's side when asked: tmux has the cursor past the
  last column there, xterm in it. So in the cases EL erases the
  character in the last column, as the entry on ninja's status line
  below says miniterm does, and the next character is written in that
  column. That second half is xterm's code as remembered and the least
  sure thing in the suite; the folder's `README.md` says so.
- Not in the cases, because a screen of text does not show it: the
  colour erased cells get, and the lines ED 3 erases.
- `make check` and `make check-asan` pass: 228 lines of `ok` (226
  before), 5773 unit checks, 83 scenes fed in pieces, 168 conformance
  cases.

### A conformance suite, begun with the cursor movement codes (2026-12-09)

- `tests/conformance/` holds cases that are nothing but the bytes a
  terminal is given and the screen it has to end up with, in text files:
  a name, the bytes with `\e` for ESC, and the screen between bars. The
  terminal is as large as the picture. `README.md` in the folder has
  the format; `make conformance` runs the cases, and `make test` does
  too.
- The first cases are the thirteen cursor movement codes, one file each
  (CUU, CUD, CUF, CUB, CNL, CPL, CHA, HPA, HPR, VPA, VPR, CUP, HVP), 126
  cases. miniterm passes all of them, given the bytes at once and one
  at a time. Nothing in `src/` changed.
- The screens were written by hand from what the codes are to do in
  xterm, not taken from miniterm's output. One of them was wrong when
  first run (the column of an `X` in a VPA case), and the runner showed
  it; none showed miniterm wrong.
- A second opinion, since there is no xterm here:
  `tests/conformance/tmux.sh` gives each case to tmux. tmux 3.4 shows
  the same screen for 107 of the 126. The other 19 are HPR and VPR,
  which it does not have (16), and what CUB (2) and VPA (1) do after a
  character in the last column, where the cases follow xterm as
  remembered. The folder's `README.md` goes through them.
- Decided while doing it, each easy to change: the cursor is not part of
  a case (a character written where it ended shows it); the size is the
  picture's; one file for each code.
- `make check` and `make check-asan` pass: 226 lines of `ok` (202
  before), 5773 unit checks, 83 scenes fed in pieces, 126 conformance
  cases.

### A replay that stops inside a record (2026-12-09)

- `miniterm --replay FILE --bytes N` stops after N bytes of what was
  printed: counted from the stop of `--until`, or from the start of the
  recording without it. Asked for because a stop between records cannot
  show a line half drawn, which is what the recordings are for: a
  program draws a line, or a whole screen, in one go, and that is one
  record.
- Sizes and given-up strings before the last of the bytes are given to
  the terminal, those after it are not. A stop inside an escape
  sequence or a character shows the screen before it has done anything.
  More bytes than there are print the last screen and a line that says
  how many there were, with exit status 0.
- Decided while doing it, and easy to change: the bytes are counted from
  a stop, not from the start of a record. Records with the same
  millisecond are common in what vim prints as it starts, and a count
  from the stop reaches into any of them.
- Tried on a recording of vim that `record-vim.script` made, 3120 bytes
  of output: the build with the sanitizers replayed it up to every
  number of bytes from 0 to 3120. All 3121 ended with status 0 and
  nothing said, with 632 different screens among them, and the last was
  the screen the window ended with.
- Found about the tests: `record.sh` failed one run of twelve on a busy
  machine. `record-vim.script` saved its last screen when the output of
  its last command was there, and the prompt after it came a moment
  later. It waits for the cursor behind that prompt now.
- `make check` and `make check-asan` pass: 202 lines of `ok` (179
  before), 5773 unit checks (5755 before), 83 scenes fed in pieces.
  `record.sh` passed 25 times in a row with three busy loops per
  processor.

### A replay that stops part way (2026-12-09)

- `miniterm --replay FILE --until SECONDS` stops that many seconds into
  the recording and prints the screen as it was then. Asked for because
  closing the window at the moment something shows is fiddly, and a
  replay printed the last screen only. The seconds count from when the
  window opened and can have decimals; the times were in the file
  already.
- The replay stops before the first record that is later than the time
  given. It stops between records, never inside one: output that was
  read in one go is one record. (The entry above adds a stop inside
  one.)
- A time later than the last record prints the last screen, with a line
  that says when the last record was, and exit status 0.
- `record-vim.script` waited for a row "typed" that vim's `:echo` put
  on the last row. That is gone: the script now waits for vim to say it
  is inserting before it types, and saves vim's screen once vim has
  been quiet for 1.2 seconds, which is longer than the second vim waits
  after Escape.
- `make check` and `make check-asan` pass: 179 lines of `ok` (163
  before), 5755 unit checks (5740 before), 83 scenes fed in pieces.
  `record.sh` passed 12 times in a row with three busy loops per
  processor.

### A session recorded, and replayed without a window (2026-12-09)

- `miniterm --record FILE` writes down what the terminal is given while
  the window is used, and `miniterm --replay FILE` gives it to a
  terminal again, with no window, no shell and no display, and prints
  the screen that terminal ends with as text. Asked for after a line in
  vim was seen half drawn and there was no way to look at it again short
  of a script on a virtual display.
- The file holds the three things that change a terminal: the output,
  the sizes, and the moments an unfinished string is given up, which no
  byte of the output says. `src/session.h` describes it.
- Tried on what is here: 15 of the scripts that run vim, less, tmux and
  bash were recorded up to each of the 60 places where they save the
  screen, and the replay compared with what was saved. 58 were the
  same. The other two save a view that is scrolled back into the shell's
  lines while vim or less is running; a replay prints the screen, not a
  view.
- Decided while doing it, each easy to change: the recording is of the
  pane the window opens with; a replay prints the last screen only; a
  recording cut short is replayed as far as it goes, with status 1;
  `--replay` takes no other option.
- The screen a replay prints is the last one. Something seen in vim is
  still there if the window is closed while it shows; once vim has quit,
  the last screen is the shell's. (The entry above adds a way to stop
  earlier.)
- `make check` and `make check-asan` pass: 163 lines of `ok` (143
  before), 5740 unit checks (5099 before), 83 scenes fed in pieces.

### Three reports looked into, and the day's end (2026-12-09)

Nothing in the program changed for this entry. Each report was
reproduced before anything was touched.

- `café` as a file name showing two wrong characters in tmux: not
  miniterm. The name on disk was encoded twice (`c3 83 c2 a9` where
  `é` is `c3 a9`). A name that is right shows as `café` since the
  characters were put back; before that it was a box.
- A progress bar as wide as the window that printed a new row at every
  update: only in the build before the characters were put back, and
  only with a character in the bar that takes no cell (pip's bar with
  a warning sign and its variation selector, U+26A0 U+FE0F). That
  build gave the selector a cell, the line was one cell too long and
  wrapped. Today's build redraws the bar in place.
- vim's `dd` above a wrapped line leaving old characters behind: the
  same build and the same cause, with wide characters or ones that
  take no cell in the text (emoji in the file it was seen in). With
  today's build about 850 vim commands were each compared with a
  redraw by Ctrl+L, in a window, in a pane, in tmux and with vim's
  line numbers, cursor line and a colour scheme on: no difference in
  the text or in the picture.
- Found on the way and left, both as xterm does them from memory, and
  both unticked in `FEATURES.md` now:
  - a newline sent before the colour is reset
    (`ESC[41m FAILED \n ESC[0m`) on the last row still brings in a
    coloured row. Only the row a wrap scrolls in was made plain
    (section 3);
  - `ESC [ K` straight after a line that fills the row exactly erases
    the character in the last column. ninja's status line loses its
    last character that way in a window with an odd number of columns
    (seen with ninja 1.11 at 41 columns; section 2).
- `make check` and `make check-asan` pass, with nothing to fix: 143
  lines of `ok`, 5099 unit checks, 83 scenes fed in pieces.

### A coloured line that wraps on the last row (2026-12-09)

- Seen in the right pane of a split tab, in a build log: a `FAILED` line
  with a red background, and red across the whole of the row after it.
  The line was longer than the pane is wide and was written on the last
  row. Where it wrapped the screen scrolled, the row that came in took
  the background colour in force, and the rest of the line covered only
  the start of it. A pane has nothing to do with it but its width: a
  window of 40 columns does the same.
- The row that a wrap scrolls in is plain now. A row that a line feed or
  a scroll code brings in takes the colour as before; see Fixed, and
  section 3 of `FEATURES.md` for the case that is left.
- Found about the tests: `frames.script` failed three runs of eleven.
  It saved the screen as soon as the lower of tmux's panes had answered,
  and the pane above gets its prompt back only when the tmux command
  that split it has ended, which was sometimes later. The script waits
  for that prompt now: 25 runs in a row passed.
- `make check` and `make check-asan` pass: 143 lines of `ok`, 5099 unit
  checks, 83 scenes fed in pieces.

### Characters outside ASCII, put back (2026-12-09)

- The work of commit b485d18 (UTF-8 by the standard's rule, glyphs for
  Latin-1, box drawing, wide characters, combining marks) is on `main`
  again. Seen before it was: tmux's pane borders were rows of the
  stand-in box, and `é` in a file name was a box, or an `e` and a box
  where the accent is a character of its own.
- What had happened: 246d993, the commit with the panes, was made from a
  checkout that did not have b485d18. Every file b485d18 had changed and
  the panes did not need went back to what 98f7a8f had, the files it
  had added (`boxes.c`, `width.c`, their tests, eight scripts and their
  saved screens) were deleted, and 465cd09 built the search and the web
  addresses on that.
- Put back by hand, as a merge of three: 98f7a8f is what both sides
  began from. `pty.c` keeps the environment made before the child
  exists and tells the kernel that input is UTF-8; `render.c` draws a
  cell with its marks and its half of a wide character, in a view, with
  the hollow cursor and the line of a link.
- What did not come apart by itself, because one side did not know of
  the other:
  - the search compared one character with each cell. It compares
    characters now: a wide one once, a mark after its letter, and a hit
    is whole cells (see Changed);
  - the search box and the names in the tab bar drew one glyph for each
    character. Both are laid out in cells now;
  - the hollow cursor of a pane that is not typed in was a box round
    one cell. On a wide character it is one box round both;
  - a letter with a combining mark on it was that letter to `url.c`,
    and an address went on through it. It ends there now, as at any
    character outside ASCII;
  - the tests b485d18 added drew with the renderer as it was before
    views (`test_wide.c`, `test_marks.c`, `check_lines`).
- `characters-split.script` is new: a tab, two panes, the search and the
  pointer over an address, with wide characters and marks in all of
  them.
- `make check` and `make check-asan` pass: 143 lines of `ok` (131
  before), 5065 unit checks (3609 before), 82 scenes fed in pieces (62
  before).
- Not done: lines are still not wrapped anew when the width changes,
  which b485d18 did not have either. The split still eats what is beyond
  the pane's new width (Known breakage).

### Web addresses under the pointer (2026-12-09)

- A web address is underlined while the pointer is over it. Nothing
  opens yet. The entries under Added, Changed and Known limits say more.
- Decided while doing it, each easy to change: which schemes count
  (`http`, `https`, `ftp`, `file`), what is taken off the end of an
  address, that a program which has the mouse gets no line without
  Shift, and that the pane under the pointer has the line whether it is
  focused or not.
- The wrap rule of the round before stays as it is, the narrower one:
  a command line that bash edits across the edge is one line, and a
  program that repaints a lower row the way bash does stays joined to
  the row above. That is unticked in section 6 of `FEATURES.md`.

Found while doing it, and left open:

- An address that vim breaks into rows is not one address. vim puts
  every row of a long line where it belongs by the row's number, so the
  rows are separate lines to the terminal: the first row is underlined
  alone, cut at the edge, and the rest is no address. less lets the line
  run over the edge, and there the address is whole. `url-alt.script`
  holds both; section 7 of `FEATURES.md` has it unticked.
- The other side of the wrap rule above: where a program repaints a
  lower row the way bash does, an address that ends the upper row is
  underlined on into the lower one.

Found about the tests:

- Every script starts with the display's own pointer on the cell in the
  middle of its window: the virtual display has the pointer in the
  middle of the screen, and SDL opens the window there. An address in
  that cell would be underlined in a script's pictures. None of the
  pictures kept here has one.
- When the pointer leaves the window, SDL 2.30 reports a last movement
  to the edge of the window before it says that the pointer has left.
  The edge is border, so either report takes the line away, and the test
  with the real pointer cannot tell which did. The script that sends
  only the second holds the code for it.
- A wait in a script could not be for something that only a redraw of
  the window brings; the loop now gives the script its turn again after
  each one. `expect-link` needs that, because it reads what the window
  was drawn with.
- `make check` and `make check-asan` pass with the two new scripts and
  the new helper in them: 131 lines of `ok`, 3609 unit checks. With
  three busy loops per processor the three passed 15 times in a row.

### Searching the scrollback (2026-12-09)

- Ctrl+Shift+F opens a search box; typing jumps to the nearest hit above
  and selects it. The entries under Added, Changed and Known limits say
  more.
- The work on characters outside ASCII (box drawing, wide characters,
  combining marks) is in this repository after all: commit b485d18 added
  it, and the commit after it, 246d993, which added the panes, took all
  of it out again, files and tests. The note below that it "is not in it"
  was true of the working tree and not of the history. It was not put
  back in this round. Until it is, the search compares one character for
  each cell, as the screen keeps them, and draws what the font lacks in
  the box as the stand-in box. Wrapping lines anew was not in that
  commit either.

- Found while answering how the search reads wrapped lines, and fixed:
  two rows were still read as one line after a program had painted over
  the lower one. See Fixed.

### The round of tabs and settings (2026-12-09)

What was done, in the order it was done. The entries under Added, Changed
and Known limits below say more about each.

- The window's title follows the title codes (OSC 0 and 2).
- Tabs: Ctrl+Shift+T opens the shell in a new tab under a tab bar one
  row high; Ctrl+Tab, Ctrl+Shift+Tab and a click change tabs. The bar
  takes the top row and the window keeps its size.
- Panes: Ctrl+Shift+E splits a tab into two panes side by side, each
  with its own shell; Alt+Left, Alt+Right and a click move the focus.
- Settings were planned for this round and have not been started.
- The work on characters outside ASCII and on wrapping lines anew was
  looked for in this repository (the stash, the branches, the worktrees,
  commits that nothing points to) and is not in it. It was not written
  again. Section 4 of `FEATURES.md` is unticked as before.

Found by looking at the window with three tabs open and one of them
split, and not fixed:

- All three tabs showed the same name, `mae@quartz: /home/mae/wor`. A
  name too long for its tab loses its end, and the end is where the
  folders differ.
- Only a scrollbar is between two panes: the left pane's own. Nothing
  else parts them.
- The split ate a line. `cd src`, typed after a prompt of 40 characters
  in a window of 80 columns, was gone from the pane once the split had
  made it 39 wide. It is under Known breakage.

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

- The window's title follows the program in the window (OSC 0 and
  OSC 2). With the prompt most systems give bash, the window is called
  `user@host: folder` and changes with every `cd`; before, it was
  always called `miniterm`, which it still is until a program names it
  and after one sets an empty title. A title can be put away and taken
  back (`ESC [ 22 ; 0 t`, `ESC [ 23 ; 0 t`), so vim with `set title`
  leaves the shell's title behind when it quits. Bytes in a title that
  are not UTF-8 become U+FFFD, control characters are left out, and a
  title is cut after 1023 bytes. However often a program sets the
  title, the window is renamed at most as often as it is drawn.
- Script mode: `expect-title TEXT` waits until the window is called
  that, and `title FILE` saves what it is called. A wait that runs out
  of time says what the window is called instead
  (`tests/e2e/script-waits.sh`).
- `codes-title.script` has six scenes for the codes, `title.script`
  runs bash with such a prompt and vim, and `tests/e2e/real-title.sh`
  reads the window's name from the display with a new helper,
  `tools/window-title.c`. With three busy loops per processor these
  passed 15 times in a row.

- Tabs. Ctrl+Shift+T opens your shell in a new tab, with its own screen,
  scrollback, selection and title. While there is more than one tab, a
  tab bar one row high is at the top of the window: the tab in front in
  the screen's colours, the others grey, each called what its program
  called the window or else by its command. Ctrl+Tab and Ctrl+Shift+Tab
  go to the next and the previous tab, and a click on a tab brings it to
  the front. A tab closes when its shell exits; the window closes with
  the last one, and closing the window ends every shell. The bar takes
  the top row of cells, so the shells have a row less while it is there.
  There can be 32 tabs.
- Script mode: `expect-tabs N`, `expect-tab N`, `expect-tab-name N TEXT`
  and `tab-click N`; `key ctrl+shift+t`, `ctrl+Tab` and `ctrl+shift+Tab`
  do what the keys do. A script looks at the tab in front.
- `tabs.script` and `many-tabs.script` open, name, change and close
  tabs, with seven pictures kept in the repository;
  `tests/e2e/real-tabs.sh` does it with the display's keyboard and
  mouse, compares a photograph of the window with two tabs to the saved
  picture, and closes a window with two tabs. With three busy loops per
  processor the three passed 15 times in a row.

- Panes. Ctrl+Shift+E splits the tab in front into two panes side by
  side, with your shell in the new one on the right. Each pane has its
  own screen, scrollback, selection, title and scrollbar, and they share
  the window's width equally: 80 columns become two panes of 39. What is
  typed goes to the focused pane; the other one's cursor is a hollow box
  that does not blink, and its scrollbar's thumb is darker. Alt+Left and
  Alt+Right, or a click in a pane, move the focus. The wheel scrolls the
  pane under the pointer. A pane closes when its shell exits and the
  other has the tab to itself again. A tab has two panes at most.
- Script mode: `expect-panes N`, `expect-pane N` and `pane-click N`;
  `key ctrl+shift+e`, `alt+Left` and `alt+Right` do what the keys do. A
  script looks at the focused pane of the tab in front.
- `split.script` splits a tab, moves the focus, resizes the window, opens
  a tab beside the split one and closes panes three ways, with five
  pictures kept in the repository; `tests/e2e/real-split.sh` does it
  with the display's keyboard and mouse, compares a photograph of the
  window with two panes to the saved picture, and closes a window with a
  split tab. With three busy loops per
  processor the two passed 15 times in a row.

- Searching. Ctrl+Shift+F opens a search box at the right end of the
  focused pane's first row. What is typed into it is looked for from the
  last row of the window upwards, through the grid and all the kept
  lines; the view jumps to the nearest hit, which is put in the middle
  row unless it was in the window already, and the hit is selected, so
  it is shown as selected text is and Ctrl+Shift+C copies it. Enter or
  Up goes to the next hit further up, Shift+Enter or Down to the next one
  down; Backspace takes a character off; Ctrl+Shift+V and Shift+Insert
  paste the first line of the clipboard into the box; Escape closes it
  and leaves the hit selected and the view on it. Small letters match
  capitals too, and a text with a capital in it matches as written. A
  hit can run over the right edge into the next row of a line that
  wrapped. When the text is nowhere the box turns red. While the box is
  open nothing typed reaches the shell, and the screen's cursor is a
  hollow box. Each pane has its own.
- Web addresses. While the pointer is over an address that begins with
  `http://`, `https://`, `ftp://` or `file://`, the whole address is
  underlined: across the right edge where the line wrapped, in the kept
  lines as in the grid, on the alternate screen, in the pane the pointer
  is over. The address ends where its characters end, less the full
  stop, comma or closing bracket of the sentence around it. The line
  goes when the pointer leaves the address or the window, while a mouse
  button is down, and where a program has the mouse, unless Shift is
  held or the view is scrolled back; it comes and goes without the
  pointer moving when the text under it changes. Nothing opens.
- `src/url.c`, with `tests/test_url.c`. `url.script` and
  `url-alt.script` go through the above with the pointer put into the
  event queue, six pictures kept in the repository; `tests/e2e/
  real-url.sh` moves the display's pointer, holds Shift, and compares
  four photographs of the window with the saved pictures.
- Script commands: `move-out` takes the pointer out of the window, and
  `expect-link TEXT` waits until the window has been drawn with TEXT as
  the address that is underlined, or with none.
- `src/search.c`, with `tests/test_search.c`. `search.script` goes
  through all of the above with 27 saved texts and eight pictures kept in
  the repository; `tests/e2e/real-search.sh` presses the keys on the
  display's keyboard and compares a photograph of the window, with the
  box open and a hit selected, to the saved picture.
- `--record FILE` and `--replay FILE`: a session written down while the
  window is used, and run through a terminal again with no window, which
  prints the last screen as text, or with `--until SECONDS` the screen
  that many seconds into the recording, or with `--bytes N` the screen
  after that many more bytes of output, inside a record. `src/session.c` is the file, with
  `tests/test_session.c`; `src/replay.c` is the replay. `tests/e2e/
  record.sh` records three sessions in a real window, one of them in vim
  from its start to its end, and replays them with no display.
- A conformance suite in `tests/conformance/`: cases of bytes in and
  the screen to expect, as text files, with `conformance.c` to run them
  (`make conformance`) and `tmux.sh` to put them to tmux. The cursor
  movement codes are in it, 126 cases, and EL and ED, 42.

### Changed

- The search compares what is typed with the characters of a line and
  not with its cells. A wide character is one character, and the hit
  takes both its cells; a combining mark is a character after its
  letter. A hit is whole cells, so `cafe` does not find `café`, however
  the accent is written. Backspace in the box takes a letter with its
  marks. `search_find` gives the edge after the second
  cell of a wide character that ends the hit.
- `render_view_search` lays the text of the box out in cells, and
  `RenderBox` and `RenderView` have the marks of each cell beside its
  character. `render_tabs` draws wide characters and marks in a name.
- Ctrl+Shift+F opens the search box and is no longer sent to the
  program, which used to get Ctrl+F for it. While the box is open, the
  keys that paste the clipboard paste into the box and not to the shell.
- `screen.c` keeps whether the cursor was put on its row by the row's
  number (`addressed`). `screen_move_to` says so; the new
  `screen_move_to_column`, which CHA and HPA use now, does not.
- `render.c`: a view can have a link (`render_view_link`), a stretch of
  text that `render_draw` underlines on top of the cells' own style, and
  only the rows it is in or was in are drawn for it.
  `render_search_covers` says which cells the search box lies over.
- `screen_runs_on` says whether a numbered line runs on into the next as
  the window shows it. The search had this to itself; `url.c` uses it
  too. The selection still has its own, which differs for a kept line
  wider than the window.
- The event loop gives a script its turn again after every picture, so
  that a wait can be for what the window shows (`expect-link`).
- `render.c`: a view can have a search box (`render_view_search`), which
  `render_draw` draws over the view's first or last row; a view with a
  box draws its cursor hollow, as a view that is not focused does.
- Ctrl+Shift+T opens a tab and is no longer sent to the program, which
  used to get Ctrl+T for it. Ctrl+Tab and Ctrl+Shift+Tab change tabs
  while there is more than one; with one tab they are Tab and Shift+Tab
  as before.
- Ctrl+Shift+E splits the tab and is no longer sent to the program,
  which used to get Ctrl+E for it. In a tab that is split, Alt+Left and
  Alt+Right move the focus and are not sent to the program; in a tab
  that is not, they are sent as before.
- `render.c` draws views: `render_draw` takes the view to draw in, which
  holds what the renderer used to remember about the one screen it drew.
  A view that is alone draws the pixels it always did. When everything
  is drawn anew the tab bar's rows are left to `render_tabs`, and are no
  longer blanked first.
- In a script, `resize` asks for the window in which the focused pane
  has the grid it names, which in a tab that is not split is the window
  it always asked for.
- The shell of a tab other than the first is started while miniterm has
  a window and threads. `pty.c` puts the shell's environment together
  before the new process exists, so that the process allocates nothing
  until it runs the shell.
- `tests/e2e/run.sh` runs the scripts with `SHELL=/bin/sh`: that is what
  a new tab runs, and it should not depend on who runs the tests.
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
- Window titles were among the sequences the tests used as examples of
  ones miniterm skips. The `unknown codes` scene of `codes-parser.script`
  and the unit tests send other strings in their place, an icon's name
  (OSC 1) and a text for the clipboard (OSC 52) among them; the saved
  screen is the same.

### Known breakage

- Splitting a tab cuts the rows on its screen at the pane's new width,
  and what is cut does not come back when the pane is wide again. Lines
  are not wrapped anew when the width changes, so a narrower window has
  always done the same; a split does it every time. Lines in the
  scrollback are kept whole.

The two entries that stood here before, about
full-screen programs having no screen of their own and their pages going
into the scrollback, are answered by the alternate screen above. Still
missing for such programs from section 2 of `FEATURES.md`: insert,
autowrap and origin mode, tab stops and the line-drawing character set.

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
  blinks (`ESC [ ? 12 $ p`), focus reporting (mode 1004), and keys with
  modifiers told apart (`ESC [ > 4 ; 2 m`) and what that is set to. vim
  shows nothing of this and works without. The first two it asks only since it is told which
  terminal this is and where the cursor is.
- While a program has the mouse, Shift with the middle button and Shift
  with the wheel paste and move the view by the same rule as Shift with
  a drag. Nothing tries them.
- Whether everything SDL has open closes by itself in the shell of a
  new tab on a real desktop, with an input method or a sound server
  running. It does on this machine.
- What xterm does with titles where this went by memory: an empty title
  (an empty title bar there, the window's own name here), how many it
  keeps put away (ten), and whether a full reset touches the title (not
  here).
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
- A line feed with a background colour in force colours the row it
  scrolls in, and `ESC [ K` after a row filled exactly erases the last
  column's character. Both are how xterm is remembered to do it, and
  both can look wrong: a red row under a line whose newline came
  before the reset, and ninja's status line a character short in a
  window with an odd number of columns.

### Fixed

- A line of text with a background colour that wrapped on the last row
  coloured the whole of the next row. The row a wrap scrolls in is plain
  now (`screen_put`); the pen is as it was, and so is the row a line
  feed brings in. `codes-colour.script` has a scene for both.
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
- A line that ran over the right edge was still read as one line with
  the row below after a program had drawn something else in that row:
  three clicks selected both rows, a copy joined them, and a search
  found a text that began in one and ended in the other (`0ZZ`, where
  `ZZ` had been drawn over the second row of a line of zeros). The two
  rows are now two lines when the lower one is painted over: written or
  erased at its first column by a program that put the cursor on that
  row by its number (CUP, HVP, VPA, a restored cursor), or erased whole
  or from its start to the cursor (EL 2, EL 1). `repaint.script`.
- The plain rule, "the start of the lower row is erased or written", was
  tried first and parted bash's own command lines: bash writes and
  erases the start of the second row of a long command itself, and a
  command typed past a full row copied as two lines. bash never names a
  row and erases only from the cursor on, which is what the rule now
  goes by; `joined-bash.script` holds eight ways of editing such a line.
  What is left: a program that repaints a lower row exactly as bash
  edits one (up by rows, carriage return, erase from the cursor, text)
  cannot be told from bash, and its rows stay one line.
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
- The window's title cannot be asked for (`ESC [ 21 t`), on purpose:
  the answer would be typed at the prompt. The icon's name (OSC 1) is
  skipped. The title has never been seen in a window manager's title
  bar: the tests read it from the display.
- Tabs: there is no key to close a tab or to move one, a new tab
  starts in the folder miniterm was started in and always runs your
  shell, and `-g 80x24` is 23 rows while the tab bar is shown. A name
  too long for its tab is cut without a mark, at its end, so tabs in
  folders of one checkout can all read the same. Never run under a
  window manager.
- Web addresses: nothing opens one or copies it. Only addresses with
  one of four schemes are seen, so not `www.example.com`, not `mailto:`,
  and not the links a program names itself (OSC 8). An address a program
  broke into rows itself, as vim does with a long line, is not one
  address. One a program underlined itself looks the same under the
  pointer. Longer than 2048 characters, it is not found. Where a program
  has the mouse, Shift has to be held.
- Searching shows one hit at a time, as the selection: what was selected
  before is given up, there is no count of hits and no mark on the
  others, and the search stops at the oldest and the newest hit instead
  of going round. Output that arrives while the box is open is below
  where the search stands, and is reached with Shift+Enter. Only A to Z
  match in either case. The text in the box is edited at its end only,
  and the box is empty each time it opens. The box lies over the right
  end of the pane's first row, or of its last when the hit is in the
  first.
- Panes: two in a tab at most, side by side only and of equal width.
  There is no key to close a pane, nothing is drawn between the panes
  but the left one's scrollbar, and in a split tab Alt+Left and
  Alt+Right do not reach the program. Splitting cuts the rows on the
  screen at the pane's new width for good, as making the window narrower
  always did: lines are not wrapped anew.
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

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

### Known breakage

- vim, less, top and other full-screen programs do not get a screen of
  their own, so what they drew stays in the window after they quit, with
  the prompt below it. This came with the switch of `TERM` from `dumb` to
  `xterm-256color`, which bash needs in order to wrap long lines: these
  programs now believe they are in an xterm and use the alternate screen,
  which is not implemented yet. The rest of section 2 of `FEATURES.md` is
  missing for them too: modes, tab stops, replies and the line-drawing
  character set.

### Open questions

Found along the way and not settled; each is an unticked item in
`FEATURES.md`.

- Which column IL and DL leave the cursor in: the first one here, its old
  one in tmux. xterm would decide it, and there is none on this machine.
- A program that asks for a palette colour or the cursor colour (OSC 4 and
  OSC 12 with a question mark) gets no answer; only the default text and
  background colours are answered.
- Ctrl+Z in the instant a command starts another process left the job
  hanging, neither stopped nor finished, in 4 of 6 runs on a busy machine.
  Whether miniterm has a part in that is not known; the test no longer
  presses the key at that moment.

### Fixed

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
- Characters outside ASCII are drawn as a box.
- Never run on a real display or under a window manager; the close button of
  a window manager is untested.

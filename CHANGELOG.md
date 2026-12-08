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

### Known breakage

- vim, less, top and other full-screen programs leave a mess. This came with
  the switch of `TERM` from `dumb` to `xterm-256color`, which bash needs in
  order to wrap long lines: these programs now believe they are in an xterm
  and send sequences that are not implemented yet. Seen so far:
  - none of them gets a screen of its own, so what they drew stays in the
    window after they quit, with the prompt below it;
  - less garbles the screen when scrolling back (paging forward is fine).

  Anything else that needs scroll regions, inserting and deleting lines or
  reverse scrolling will draw wrongly too. This stays broken until the
  escape codes in section 2 of `FEATURES.md` are implemented.

### Fixed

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
- No colours: colour sequences are skipped, so `ls --color` shows plain text.
- Characters outside ASCII are drawn as a box.
- Never run on a real display or under a window manager; the close button of
  a window manager is untested.

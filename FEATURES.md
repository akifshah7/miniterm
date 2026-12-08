# Features

`[x]` works and is tested. `[ ]` is planned. The order of the sections is
roughly the order of work.

## Known breakage

- [ ] vim, less, top and other full-screen programs leave a mess. `TERM` is
      `xterm-256color` already (bash needs that to wrap long lines), so these
      programs start and send escape codes that are not implemented yet.
      What they draw stays in the window after they quit, and less garbles
      the screen when scrolling back. Fixed when section 2 is done; the last
      item of that section is the check.

## Left as it is on purpose

- Output that stops in the middle of a control sequence (`ESC [` without
  its final letter) hides what follows up to the next letter. In `sh` that
  is the prompt and the first letter typed, and pressing Enter does not
  help; bash is not affected, because its prompt starts with an escape
  sequence. xterm does the same. Unfinished strings are given up after a
  second, but a timeout here would put stray characters into vim whenever
  a sequence is held up half way, so there is none (see `DESIGN.md`).

## 1. A window to type in

Under each ticked item is what would fail if it broke. Unit tests are
`tests/test_*.c`; scripts are `tests/e2e/*.script`, whose saved screens must
match the `.expected` files next to them; `make check` runs all of it. An
item nothing proves is unticked, even where the code for it is written.

Two things to know when reading the proofs:

- Keys in the scripts are put into miniterm's event queue; they are not
  pressed on the keyboard of the display. Real key presses are made by the
  helpers `ctrl-d.sh`, `wm-delete.sh`, `outside-resize.sh` and `real-keys.sh`
  in `tests/e2e/`, which `make check` runs after the scripts.
- The scripts read the screen from miniterm's memory, and the pictures they
  save are only checked to be readable PNG files. The one test that looks at
  the window on the display is `tests/e2e/window-picture.sh`: one screen,
  at scale 1 and 2.

- [x] A command on a pseudo-terminal (`-e command`)
      - every script runs with `-e sh` or `-e bash`; `test_pty.c`: the command
        has a terminal of the size and `TERM` it was given, and its exit
        status comes back
- [x] The default shell when there is no `-e`: `$SHELL`; and some shell still
      starts when `$SHELL` is not set or empty
      - `tests/e2e/default-shell.sh`
- [ ] Which shell that is without `$SHELL`: the password entry's, else `/bin/sh`
      - unproven: the test only sees that a shell runs a command
- [x] The shell's output drawn in a built-in 8x16 fixed-width font
      - `test_font.c`: every ASCII glyph is there, differs from the others and
        is the right way round; `test_render.c`: a letter's pixels land in
        its cell of the picture, at scale 1 and 2
- [x] The window on the display shows that picture
      - `tests/e2e/window-picture.sh`: a photograph of the window, taken with
        `xwd` after typing and a resize, is the same as the saved picture
        pixel for pixel
- [x] Typing: text, Enter, Backspace, Tab, Escape
      - `test_input.c`: the bytes each key sends; `typing.script`: text,
        Enter, Backspace; `shell.script`: Tab; as real key presses: text
        and Enter in `wm-delete.sh`, Backspace and Escape in `real-keys.sh`
- [x] Ctrl keys: Ctrl+A to Ctrl+Z, Ctrl+Space, Ctrl+[, Ctrl+\\, Ctrl+], Ctrl+/,
      Ctrl+^, Ctrl+_, Ctrl+@, Ctrl+? and Ctrl with the digits 2 to 8
      - `test_input.c` (also with Num Lock and Caps Lock on, and with the
        symbols typed as Shift plus another key); `real-keys.sh` presses Space,
        the symbols and the digits for real, except Ctrl+\\ and Ctrl+4, which
        would kill its `cat`; Ctrl+C, Ctrl+D, Ctrl+U in `typing.script`,
        Ctrl+Z in `shell.script`, Ctrl+A, Ctrl+E, Ctrl+L in
        `wrap-bash.script`; Ctrl+D for real in `ctrl-d.sh`
- [x] One key press sends one thing: a key sent as a control character does
      not type its letter as well (Ctrl+? used to send both)
      - `real-keys.sh`; this cannot be seen with script keys
- [x] Left Alt as Meta (sends ESC first); right Alt is left alone
      - `test_input.c`: with Backspace, Enter, Tab, Escape and Ctrl
        combinations; `real-keys.sh`: Alt+B, Alt+Shift+F and Alt+. pressed
        for real
- [x] Arrow keys, Home, End, Insert, Delete, Page Up, Page Down (plain xterm
      codes)
      - `test_input.c`; `real-keys.sh` presses all ten for real; Left, Up and
        Delete also in `wrap-bash.script`
- [x] CR, LF, backspace and tab in the output; tab stops every 8 columns
      - `test_term.c`, `test_screen.c`; `typing.script` (`printf 'a\tb\tc\n'`)
- [x] Wrapping at the right edge, xterm style
      - `test_screen.c` (the cursor waits on the last column), `typing.script`,
        `basics.script`, `wrap-sh.script` (a row filled exactly)
- [x] Scrolling when the screen is full
      - `test_screen.c`, `test_term.c`, `scroll.script`, `basics.script`
- [x] Block cursor
      - `test_render.c`: a filled cell at the cursor, the letter under it in
        reverse, the cell it left drawn again (in the picture, not on the
        display); where it is: `expect-cursor` in the wrap scripts
- [x] A change of the window's size resizes the terminal and tells the shell,
      when miniterm itself asks for the new size (`resize` in a script)
      - `resize.script`, `basics.script` (`stty size` after each change),
        `stress-sh.script`, `stress-bash.script`; `test_pty.c`: the program
        in front gets the signal and reads the new size; `test_screen.c`:
        the cursor's line stays in view
- [x] The same when another program changes the window's size
      - `tests/e2e/outside-resize.sh`: `xdotool` sets the size in pixels, to
        a whole number of cells and to one with pixels left over
- [ ] Dragging the window's edge under a real window manager: never tried,
      there is no window manager on the development machine
- [x] The window closes when the shell exits, for example on Ctrl+D
      - `tests/e2e/run.sh` ("closes when the shell exits", no script),
        `ctrl-d.sh` (real key press; exit status 0 and no window left on the
        display), `wait-exit` at the end of eight scripts
- [x] Job control from the keyboard: Ctrl+C kills, Ctrl+Z stops, `fg` resumes
      - `shell.script` with `shell-jobs.expected` (bash); Ctrl+C also in
        `typing.script` (`sh`) and `test_pty.c`
- [x] Tab completion in bash, with the line drawn again below the list of choices
      - `shell.script` with `shell-completion.expected`
- [x] A long typed line wraps onto the next row and rubs out cleanly back across
      the wrap, in bash and in a shell without a line editor (`sh`)
      - `wrap-sh.script`, `wrap-bash.script` (screens before and after, cursor
        position at each step); `test_screen.c`, `test_term.c`
- [x] Editing inside a wrapped line in bash: Left across the wrap, insert,
      Delete, Ctrl+A, Ctrl+E, Ctrl+U, Ctrl+L, Up for history
      - `wrap-bash.script`. Right and Down are not tried across a wrap
- [x] Survives abuse with the prompt usable afterwards: a binary file and
      random bytes on the screen, the window shrunk to 5x2 and 2x1 and back
      while output pours, thousands of keys typed faster than the shell reads
      - `stress-sh.script`, `stress-bash.script`, five `.expected` screens
        each (the 6600 keys are put in the event queue, not pressed);
        `test_pty.c`: 320 000 bytes written at once all arrive
- [x] Output that starts a window title or device control string and never
      ends it no longer swallows the prompt: the string is given up after a
      second of silence
      - `stress-sh.script` with `stress-sh-strings.expected`; `test_parser.c`,
        `test_term.c`
- [x] A mistake in the options, the script file or the `-e` command gives a
      message and a nonzero exit status before any window opens
      - `tests/cli.sh`, run with no display at all; `test_pty.c` for a command
        that cannot be run
- [x] A WM_DELETE_WINDOW message ends miniterm, the shell and its foreground command
      (sent directly by a test helper)
      - `tests/e2e/wm-delete.sh`
- [ ] The close button of a real window manager: never tried, there is no window
      manager on the development machine
- [x] UTF-8 decoding, one character per cell (outside ASCII a box is drawn for now)
      - `test_parser.c` (2, 3 and 4 bytes, bad bytes), `test_term.c` (cells
        taken), `test_font.c` (the box). Unit tests only: no script puts such
        a character in the window
- [x] Escape sequences are recognised and skipped, never shown as text
      - `test_parser.c`, `test_term.c`
- [x] `-g COLSxROWS` and `--scale N`
      - `resize.script` (`stty size` says 10 40 in a 40x10 window),
        `basics.script` (80x24); `window-picture.sh 2`: with `--scale 2` the
        window and the picture are twice as large and the grid is the same;
        bad values in `tests/cli.sh`
- [x] Script mode: keys from a file, screen saved as text and as PNG
      - all nine scripts; `test_png.c` reads a written file back byte by
        byte. Apart from the one in `window-picture.sh`, the saved pictures
        are only checked to be readable
- [x] Unit tests and end-to-end tests on a virtual display
      - `make check`

## 2. Escape codes: full-screen programs work

- [x] Cursor movement: CUU, CUD, CUF, CUB, CUP, HVP
- [ ] Cursor movement, the rest: CHA, VPA, CNL, CPL
- [x] Erasing: ED, EL
- [ ] Erasing, the rest: ECH
- [x] Inserting and deleting characters: ICH, DCH
- [ ] Inserting and deleting lines: IL, DL
- [ ] Scroll region and scrolling (DECSTBM, SU, SD, IND, RI, NEL)
- [ ] Save and restore cursor (DECSC, DECRC)
- [ ] Alternate screen (modes 47, 1047, 1049)
- [ ] Modes: insert, autowrap, origin, show/hide cursor, application cursor keys and keypad
- [ ] Settable tab stops (HTS, TBC, CHT, CBT)
- [ ] Replies: device attributes, cursor position, status (DA, DSR)
- [ ] Full and soft reset (RIS, DECSTR)
- [ ] Line-drawing character set (ESC ( 0)
- [ ] Window title (OSC 0 and 2)
- [ ] Bracketed paste mode
- [x] `TERM=xterm-256color`. Programs are told this already, so that bash
      edits long lines properly; until the rest of this section is done,
      full-screen programs start but draw wrongly
- [x] Backspace at the left edge goes back up onto a row that wrapped (xterm
      calls this reverse wraparound and has it off by default; tmux has it on)
- [ ] Switching reverse wraparound off and on (mode 45)
- [ ] vim, less, top and tmux run correctly, checked by scripts

## 3. Colours and text styles

- [ ] 16 colours, 256 colours, 24-bit colour (SGR 30-37, 90-97, 38, 48)
- [ ] Bold, dim, italic, underline, reverse, strikethrough, hidden
- [ ] Background colour erase
- [ ] Changing and querying palette colours (OSC 4, 10, 11, 12)

## 4. Text

- [ ] Glyphs beyond ASCII: Latin-1, box drawing, block elements
- [ ] Double-width characters (CJK, emoji) taking two cells
- [ ] Combining characters
- [ ] Bold drawn from the built-in font

## 5. Scrollback

- [ ] Lines that scroll off the top are kept
- [ ] Scrolling back with Shift+PageUp/PageDown and the mouse wheel
- [ ] Jump back to the bottom on typing or new output
- [ ] Scrollbar or position indicator
- [ ] Text reflows when the window width changes
- [ ] Search in the scrollback

## 6. Selection and clipboard

- [ ] Select with the mouse: drag, double click for a word, triple click for a line
- [ ] Selection across scrollback, joining wrapped lines
- [ ] Copy to the clipboard and the X primary selection
- [ ] Paste (Ctrl+Shift+V, Shift+Insert, middle click), bracketed when asked

## 7. Mouse and keyboard, the rest

- [ ] Mouse reporting to programs (modes 1000, 1002, 1003, 1006)
- [ ] Function keys F1-F12
- [ ] Modifiers on arrows and editing keys (Shift, Ctrl, Alt)
- [ ] Focus in and out reporting (mode 1004)
- [ ] Choice of which Alt key is Meta
- [ ] Ctrl combinations on non-Latin keyboard layouts: not checked yet; the
      key's position should decide, not the letter printed on it
- [ ] Keys that SDL has no name for, such as Linefeed, never reach miniterm

## 8. Tabs

- [ ] Several shells in one window, each with its own screen and scrollback
- [ ] Tab bar with titles
- [ ] Keys to open, close, switch and move tabs
- [ ] New tab starts in the directory of the current one

## 9. Look and behaviour

- [ ] Cursor shapes (block, bar, underline) and blinking; hollow when unfocused
- [ ] Bell: visible flash or window urgency hint
- [ ] Colour scheme and settings in a config file
- [ ] Choosing the scale from the display's size
- [ ] Window snaps to whole character cells

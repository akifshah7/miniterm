# Features

`[x]` works and is tested. `[ ]` is planned. The order of the sections is
roughly the order of work.

## Known breakage

- [ ] vim, less, top and other full-screen programs do not get a screen of
      their own: the alternate screen is not implemented yet, so what they
      drew stays in the window after they quit, with the prompt below it.
      While they run, vim and less now draw correctly as far as the scripts
      try them (`vim.script`, `less.script`), and less no longer garbles the
      screen when scrolling back. Still missing for them: everything
      unticked in section 2. Fixed when section 2 is done; the last item of
      that section is the check.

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
        display), `wait-exit` at the end of twenty scripts
- [x] Job control from the keyboard: Ctrl+C kills, Ctrl+Z stops, `fg` resumes
      - `shell.script` with `shell-jobs.expected` (bash); Ctrl+C also in
        `typing.script` (`sh`) and `test_pty.c`
- [ ] Ctrl+Z pressed in the instant a command starts another process can
      leave the job hanging: `^Z` shows, but bash never says `Stopped` and
      the job never finishes. Seen in 4 of 6 runs on a machine kept busy,
      with `sh -c 'echo asleep; sleep 2; echo woke up'` and the key sent
      the moment `asleep` showed; never seen with the key half a second
      later, or since the test stops a single process (`exec sleep`). Not
      known whether miniterm has any part in it. The guess is that the stop
      signal reaches `sh` while it forks, which would happen in any
      terminal. To settle it: the same key at the same moment on a plain
      pseudo-terminal, without miniterm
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
      - `test_parser.c`, `test_term.c` (58 kinds leave the screen and the
        cursor alone); `codes-parser.script` with
        `codes-parser-unknown.expected`
- [x] `-g COLSxROWS` and `--scale N`
      - `resize.script` (`stty size` says 10 40 in a 40x10 window),
        `basics.script` (80x24); `window-picture.sh 2`: with `--scale 2` the
        window and the picture are twice as large and the grid is the same;
        bad values in `tests/cli.sh`
- [x] Script mode: keys from a file, screen saved as text and as PNG
      - every script; `test_png.c` reads a written file back byte by
        byte. Apart from the one in `window-picture.sh` and those with an
        `.expected.png`, the saved pictures are only checked to be readable
- [x] A script waits until given text is on the screen (`expect`,
      `expect-row`). When the text does not come in the time allowed
      (`timeout`, 5 seconds unless set), the run fails and says which line
      waited, how long, and for what text, and prints the screen as it was
      - `tests/e2e/script-waits.sh`: the message and exit status when the
        text never comes and when the shell exits meanwhile, that giving up
        does not happen early, and that text arriving after a second and a
        half is waited for; every script relies on it to pass
- [x] The scripts do not wait an amount of time for a program to get
      ready; they wait for what it shows, and for the prompt before typing
      the next command. The `wait`s that are left are in the `stress-*`
      scripts, where the time is what is tried (see `DESIGN.md`)
      - `grep -n '^wait [0-9]' tests/e2e/*.script` lists them: ten, all in
        the two `stress-*` scripts. That the scripts hold on a busy machine
        was tried by hand, not by `make check`: all of them three times
        over with three busy loops per processor
- [x] Unit tests and end-to-end tests on a virtual display
      - `make check`

## 2. Escape codes: full-screen programs work

Each code that is ticked has a scene of its own in the `codes-*.script`
files: `tests/e2e/fixtures/codes.sh` fills a 20x7 window with a pattern,
sends the code, and marks where the cursor ended up; the screen saved for
the scene must match `codes-GROUP-NAME.expected`. The unit tests for the
codes are in `test_term.c`, those for the screen operations behind them in
`test_screen.c`.

- [x] A sequence may arrive in any number of pieces
      - `test_scenes.c`: every scene of the `codes-*` scripts, 48 of them,
        is fed to the terminal whole, one byte at a time, cut in two at every
        offset and in pieces of every length. Each time the terminal must end
        in the same state as when fed whole (every cell with its colours and
        attributes, the cursor, the scroll region, the saved cursor), and
        fed whole it must show the screen the script saved from the real
        window. The bytes come from the same fixture the scripts run. Every
        run of the unit tests says how many bytes and cuts that was;
        `build/unit-tests -v` lists them scene by scene
      - `test_term.c`: the same for one stream that uses every code;
        `test_parser.c` feeds every case whole and byte by byte;
        `codes-parser.script`: two sequences sent in five pieces with pauses
        between (`codes-parser-split.expected`)
- [x] Cursor movement: CUU, CUD, CUF, CUB, CUP, HVP
      - `codes-cursor.script` (`-cuu`, `-cud`, `-cuf`, `-cub`, `-cup`, `-hvp`,
        and `-edges` for stopping at the edges of the screen)
- [x] Cursor movement, the rest: CHA, HPA, VPA, CNL, CPL, HPR, VPR
      - `codes-cursor.script` (`-cha`, `-hpa`, `-vpa`, `-cnl`, `-cpl`, `-hpr`,
        `-vpr`)
- [x] Erasing: ED, EL
      - `codes-erase.script` (`-el0`, `-el1`, `-el2`, `-ed0`, `-ed1`, `-ed2`)
- [x] Erasing, the rest: ECH
      - `codes-erase.script` (`-ech`)
- [x] Inserting and deleting characters: ICH, DCH
      - `codes-edit.script` (`-ich`, `-dch`)
- [x] Inserting and deleting lines: IL, DL
      - `codes-edit.script` (`-il`, `-dl`); inside a scroll region:
        `codes-scroll.script` (`-il-region`, `-dl-region`)
- [ ] Which column IL and DL leave the cursor in. Here it goes to the first
      column, which is how the VT102 and xterm are remembered to do it;
      tmux leaves it where it was, so four screens differ in
      `tmux-reference.sh` (`codes-edit-il`, `-dl`, `codes-scroll-il-region`,
      `-dl-region`). Open until it is tried in xterm, which is not on this
      machine; the `.expected` files hold the first-column version
- [x] Scroll region and scrolling (DECSTBM, SU, SD, IND, RI, NEL)
      - `codes-scroll.script` (`-decstbm`, `-su`, `-sd`, `-su-region`,
        `-sd-region`, `-ind`, `-ri`, `-nel`, and `-margins` for CUU and CUD
        stopping at the region's edges)
- [x] Save and restore cursor (DECSC, DECRC, and the other pair, SCOSC and
      SCORC). The place, an owed wrap, and the colours and attributes in
      force are saved; character set and origin mode will join them when
      they exist
      - `codes-save.script` (`-decsc`, `-scosc`); the colours and attributes:
        `codes-colour.script` (`-attrs`, row 7), `test_term.c`
- [x] vim and less draw correctly while they run: opening and deleting
      lines, scrolling both ways, two windows in vim
      - `vim.script`, `less.script` (seven screens). `tmux-reference.sh`
        gets the same seven screens from tmux
- [x] Repeating the character just printed (REP, `ESC [ n b`). The
      `xterm-256color` description promises it, so programs built on curses
      may send it
      - `codes-rep.script` (`-count`, `-wrap`, and `-nothing` for when there
        is nothing to repeat); `test_term.c`
- [ ] Alternate screen (modes 47, 1047, 1049)
- [ ] Modes: insert, autowrap, origin, show/hide cursor, application cursor keys and keypad
- [ ] Settable tab stops (HTS, TBC, CHT, CBT)
- [ ] Replies: device attributes, cursor position, status (DA, DSR). The
      way back to the program exists: the two colour questions in section 3
      are answered through it
- [ ] Full and soft reset (RIS, DECSTR)
- [ ] Line-drawing character set (ESC ( 0)
- [ ] Window title (OSC 0 and 2)
- [ ] Bracketed paste mode
- [x] `TERM=xterm-256color`. Programs are told this ahead of the rest of
      this section, so that bash edits long lines properly. What the
      description promises and is still unticked below, programs may use
      and get nothing for
      - `basics.script`: `echo $TERM` in the window says `xterm-256color`;
        `test_pty.c`: the command gets the `TERM` it is given
- [x] Backspace at the left edge goes back up onto a row that wrapped (xterm
      calls this reverse wraparound and has it off by default; tmux has it on)
      - `wrap-sh.script`: in `sh`, where the kernel does the rubbing out,
        25 Backspaces go back across the wrap (`wrap-sh-after.expected`,
        with the cursor's position checked after each step) and Ctrl+U
        across two; `test_screen.c`, `test_term.c`
- [ ] Switching reverse wraparound off and on (mode 45)
- [ ] vim, less, top and tmux run correctly, checked by scripts

## 3. Colours and text styles

`codes-colour.script` saves three things for each of its five scenes: the
text, the colours and attributes of every cell (`-cells.expected`), and the
picture, which must equal the `.expected.png` next to it pixel for pixel.

- [x] 16 colours, 256 colours, 24-bit colour (SGR 30-37, 40-47, 90-97,
      100-107, 38, 48, 39, 49), with semicolons and with colons
      - `codes-colour.script` (`-16`, `-256`, `-rgb`); `test_term.c`: every
        form, and colours cut short or out of range; `test_render.c`: the
        pixel colour of the sixteen, of the colour cube, the greys and of
        colours given directly
- [x] Bold, dim, italic, underline, reverse (SGR 1, 2, 3, 4, 7 and 22, 23,
      24, 27 to end them)
      - `codes-colour.script` (`-attrs`); `test_term.c`; `test_render.c`:
        which pixels each one changes
- [ ] Strikethrough, hidden, blink
- [x] Background colour erase: erased cells and blank cells that scroll in
      take the background colour in force. The `xterm-256color` description
      promises this, and programs that colour whole rows rely on it
      - `codes-colour.script` (`-erase`); `test_term.c`
- [x] A program that asks for the default text or background colour gets
      an answer (OSC 10 ; ? and OSC 11 ; ?). vim asks at start and takes its
      colours for a dark background
      - `colour-query.script`: a shell script asks and prints what came back;
        `syntax-vim.script`: vim's status line turns to `background=dark`
        once it has read the answer, and the colours of every cell and the
        picture are the dark set; `test_term.c`
- [ ] The same questions about a colour of the palette and about the
      cursor colour (OSC 4 ; n ; ? and OSC 12 ; ?). They get no answer, so
      a program that asks has to wait until it gives up
- [ ] Changing the default colours, the palette and the cursor colour
      (OSC 4, 10, 11, 12 with a colour instead of the question mark)
- [ ] Bold text in the bright version of its colour: xterm does this for the
      first eight colours by default; here bold only makes the letters
      thicker

## 4. Text

- [ ] Glyphs beyond ASCII: Latin-1, box drawing, block elements
- [ ] Double-width characters (CJK, emoji) taking two cells
- [ ] Combining characters
- [x] Bold and italic drawn from the built-in font: bold by drawing every
      pixel twice, italic by leaning the glyph
      - `test_render.c`; `codes-colour-attrs.expected.png`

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

# Features

`[x]` works and is tested. `[ ]` is planned. The order of the sections is
roughly the order of work.

## Known breakage

- Splitting a tab eats what is on its screen beyond the pane's new
  width, and it does not come back. Seen in a window of 80 columns: a
  prompt of 40 characters with `cd src` typed after it was a prompt and
  nothing else once the pane was 39 columns wide. Making the window
  narrower has always done this, because lines are not wrapped anew when
  the width changes ("Text reflows" in section 5), but a split halves
  the width every time. Lines already in the scrollback are kept whole.
  See section 8.

## Left as it is on purpose

- top's last picture stays in the window when it quits, with the prompt
  below it, and its first line goes into the scrollback. top does not ask
  for the alternate screen, as vim and less do: what it sends has no
  `ESC [ ? 1049 h` in it, and tmux, asked whether top is on its alternate
  screen, says no. When it quits it moves the screen up a line itself. A
  terminal that put top on another screen would be guessing which program
  is running. `tput smcup; top; tput rmcup` does it properly, and
  `tests/e2e/top.sh` tries that too.
- The keypad's `/ * - +` are always typed text and its Enter is always
  Enter. xterm has other codes for these five when a program has asked
  for the application keypad, as vim, less and top all do; tried with all
  three, less does nothing with the codes for the signs and top answers
  "Unknown command" to the one for Enter. The 5 with Num Lock off sends
  nothing: vim knows neither of the two codes it could send, and takes
  one of them for Escape, O and E, which opens a line and types an E.
  What xterm itself sends with Num Lock on is from memory.

- Output that stops in the middle of a control sequence (`ESC [` without
  its final letter) hides what follows up to the next letter. In `sh` that
  is the prompt and the first letter typed, and pressing Enter does not
  help; bash is not affected, because its prompt starts with an escape
  sequence. xterm does the same. Unfinished strings are given up after a
  second, but a timeout here would put stray characters into vim whenever
  a sequence is held up half way, so there is none (see `DESIGN.md`).

- A character that is cut short at the very end of the output shows
  nothing until something follows: the rest may still be on its way, and
  the shell's output can be cut into reads in the middle of a character.
  The next byte brings the replacement character, the prompt's first for
  one. A time limit, as there is for strings, would turn a character
  that is held up half way into replacement characters.
- U+0080 to U+009F written as UTF-8 show nothing and do nothing. xterm,
  from memory, takes them for the C1 control characters, so that `C2 9B`
  starts a control sequence like `ESC [`; here only ESC does.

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
  save are only checked to be readable PNG files. Seven helpers look at the
  window on the display: `tests/e2e/window-picture.sh` (one screen, at
  scale 1 and 2), `real-cursor.sh` (the cursor blinking), `real-title.sh`
  (the window's name), `real-tabs.sh` (a window with two tabs),
  `real-split.sh` (a tab with two panes), `real-search.sh` (the search
  box and a hit) and `real-url.sh` (the line under a web address).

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
      codes; with Shift, Ctrl and Alt see section 7)
      - `test_input.c`; `real-keys.sh` presses all ten for real; Left, Up and
        Delete also in `wrap-bash.script`
- [x] The arrow keys, Home and End as `ESC O` and a letter when a program
      has asked for application cursor keys (DECCKM). less knows them in
      that form only
      - `test_input.c`; `fullscreen-less.script`, `fullscreen-vim.script`;
        `real-keypad.sh` presses them for real after `ESC [ ? 1 h`
- [x] The keypad follows Num Lock. On: its digits and its point are typed.
      Off, or on with Shift held: 7 Home, 8 Up, 9 Page Up, 4 Left, 6 Right,
      1 End, 2 Down, 3 Page Down, 0 Insert, the point Delete, each sending
      what that key sends; 5 nothing. `/ * - +` are typed and Enter is
      Enter either way
      - `test_input.c`; `real-keypad.sh` presses every key of the keypad on
        the display's keyboard with Num Lock off, on, and with Shift;
        `fullscreen-vim.script` and `fullscreen-less.script` move with it,
        type with it and search with it; `top.sh`: top knows every one
- [x] CR, LF, backspace and tab in the output; tab stops every 8 columns
      - `test_term.c`, `test_screen.c`; `typing.script` (`printf 'a\tb\tc\n'`)
- [x] Wrapping at the right edge, xterm style
      - `test_screen.c` (the cursor waits on the last column), `typing.script`,
        `basics.script`, `wrap-sh.script` (a row filled exactly)
- [x] Scrolling when the screen is full
      - `test_screen.c`, `test_term.c`, `scroll.script`, `basics.script`
- [x] Block cursor (other shapes, and blinking: section 9)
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
- [x] UTF-8 decoding, one character per cell, or two for a wide one
      (section 4). What the font has no glyph for is drawn as a box
      (section 4 says what it has)
      - `test_parser.c`: 2, 3 and 4 bytes, the first and last character of
        each length, and every character from U+00A0 to U+10FFFF encoded
        and read back; `test_term.c` (cells taken); `codes-utf8.script`
        with `codes-utf8-characters.expected` and its picture, and
        `codes-utf8-reads.expected` for two characters that arrive in four
        reads; `test_scenes.c` cuts those scenes at every byte
- [x] Bytes that are not UTF-8 show as the replacement character U+FFFD,
      and nothing after them is lost: a character that is cut short is one
      U+FFFD, and the byte that cut it short is read as what it is, a
      letter, another character or the start of an escape sequence. A byte
      that can stand nowhere is one U+FFFD each, and so is each byte of
      what UTF-8 forbids (overlong forms, surrogates, past U+10FFFF). This
      is the rule the Unicode standard recommends
      - `test_parser.c`: the cases one by one, and 732540 strings of up to
        four bytes with a letter after each, compared with a second
        decoder written another way; the letter is there every time.
        `codes-utf8.script` with `codes-utf8-short.expected` and
        `codes-utf8-bad.expected`
- [ ] Whether xterm shows the same number of U+FFFD for the forbidden
      forms: there is none here to ask. miniterm itself showed one for
      `E0 80 80` before and shows three now, as the standard recommends
- [x] The kernel is told that input is UTF-8 (`IUTF8`): Backspace in a
      program that leaves editing the line to it, `cat` or `sh`, takes a
      whole character off the line. Before, it took the last byte, and
      half of an accented letter was left in what the program read
      - `test_pty.c`: `stty` says so, and of four characters typed and two
        rubbed out the program reads the other two and no stray byte;
        `utf8-typing.script` in `sh`
- [x] Escape sequences are recognised and skipped, never shown as text
      - `test_parser.c`, `test_term.c` (61 kinds leave the screen and the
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
- [x] `--record FILE` writes a session down while the window is used:
      what the programs in it print, every size its terminal has, and
      the moments an unfinished string is given up. Each record is in
      the file as soon as it happens. What is typed is not recorded
      - `test_session.c`: every record read back as written, output of
        any bytes, more output at once than one record holds;
        `record.sh`: the records of a window made smaller, of a pane
        halved, of a row lost to the tab bar and of a string given up
        are in files recorded from a real window, and the shell of a
        second pane does not have the file open; `tests/cli.sh`: a file
        that cannot be written is said before a window opens
- [x] `--replay FILE` opens no window: it runs a recorded session
      through a terminal again and prints the screen it ends with, as
      text. It needs no display. The screen is the one the window had,
      also while vim or another program has the alternate screen
      - `record.sh`: a session in vim from start to end in a shell, one
        that ends while vim is showing, and a command's last words,
        each recorded in a window and replayed with no display; the
        replay prints what the script in the window saved last.
        `test_session.c`: the whole state of the replayed terminal is
        that of one given the same directly. `tests/cli.sh`: sessions
        written by hand, the screen and exit status 0
- [x] A recording that was cut short is replayed as far as it goes and
      the screen printed, with a message and exit status 1. A file that
      is not a recording, was recorded in another format or has a
      record that is not one prints no screen and says which it is
      - `test_session.c`: the file cut after every byte, and 22 files
        that are turned away; `tests/cli.sh`: the messages and the exit
        status, and `--replay` with another option
- [ ] Only the pane the window opens with is recorded. A second pane or
      tab is not in the file
- [x] `--replay FILE --until SECONDS` stops the replay that many seconds
      into the recording, decimals allowed, and prints the screen as it
      was then: the terminal has been given every record up to that
      time and none after it. A time later than the last record prints
      the last screen and says when the last record was
      - `record.sh`: the script in the window saves vim's screen 300 ms
        before it makes the window smaller, and the replay, stopped a
        millisecond before the record of the new size, prints that
        screen; `test_session.c`: stopped at the time of each record and
        a millisecond before, the whole state is that of a terminal
        given the records up to there, and a cut or damage further on
        in the file is not minded; `tests/cli.sh`: sessions written by
        hand stopped before, at and between their records and past the
        last, seconds with and without decimals, and what is not a
        number of seconds
- [x] `--bytes N` with `--replay` stops inside a record: from the stop
      of `--until`, or from the start of the recording without it, the
      replay goes on through N bytes of what was printed and prints the
      screen as it is after the last of them, a line half drawn if that
      is where it is. A size or a given-up string before that byte is
      given to the terminal, one after it is not. Inside an escape
      sequence or a character, the screen is as before it. More bytes
      than there are print the last screen and say how many there were
      - `test_session.c`: every number of bytes from none to past the
        last, from the start and from a stop by time before each record,
        more than 5000 stops, the whole state compared; a file cut
        short or damaged after the last byte is not minded.
        `record.sh`: in a recording made in a real window, vim's first
        message as far as its fifteenth character and nothing else on
        the screen, found a byte at a time; a command's last line as
        far as its third letter. `tests/cli.sh`: a session written by
        hand stopped in a record, across two, inside an escape sequence
        and inside a character, with `--until` and without, past the
        end, and what is not a number of bytes
- [ ] Nothing says where a stop by bytes is in the file, or which byte
      of a record drew what: the place is found by trying numbers
- [ ] A recording does not say when it ended, only when each thing in
      it was read: a time past the last record gets the last screen and
      is told when the last record was. Two things less than a
      millisecond apart can have the same time
- [ ] A replay prints the screen, never a view that was scrolled back.
      Of 60 screens that 15 of the scripts save while vim, less, tmux
      and bash run, a replay stopped at that place printed 58; the other
      two are saved with the view scrolled back into the shell's lines
- [ ] A replay prints the text of a screen only: not the colours of the
      cells (a script's `cells`), the scrollback or a picture
- [ ] A disk that fills up while a session is being recorded is reported
      when miniterm ends, with exit status 1; nothing tries that. (One
      that is full from the start is reported before the window opens:
      `tests/cli.sh` with `/dev/full`)
- [x] A script waits until given text is on the screen (`expect`,
      `expect-row`); to `expect`, a line that wraps at the right edge is
      one line. When the text does not come in the time allowed
      (`timeout`, 5 seconds unless set), the run fails and says which line
      waited, how long, and for what text, and prints the screen as it was
      - `tests/e2e/script-waits.sh`: the message and exit status when the
        text never comes and when the shell exits meanwhile, that giving up
        does not happen early, and that text arriving after a second and a
        half is waited for; every script relies on it to pass.
        `wrap-sh.script` expects `EFGHIJ`, of which `EFG` ends the first
        row and `HIJ` starts the second; `test_screen.c`: across a wrap in
        the grid and in the scrollback, not across two lines that only
        stand under each other, not for `expect-row`
- [x] The scripts do not wait an amount of time for a program to get
      ready; they wait for what it shows, and for the prompt before typing
      the next command. The `wait`s that are left are in the `stress-*`
      scripts, where the time is what is tried (see `DESIGN.md`)
      - `grep -n '^wait [0-9]' tests/e2e/*.script` lists them: ten, all in
        the two `stress-*` scripts
- [x] One window is opened, and it stays. (SDL used to open one, close
      it and open another, to draw through OpenGL.)
      - `tests/e2e/one-window.sh` with `tools/count-windows.c`: the windows
        that came and went on the display while miniterm ran
- [x] Started where no display can be reached, miniterm says so and exits
      with status 1. (SDL falls back to a video driver without a window,
      and the shell used to run unseen.)
      - `tests/cli.sh` ("no display")
- [x] An X error about a window that no longer exists does not end
      miniterm: not when the program it answers has been closed, not when
      its own window is closed while SDL's wake-up message for it is on
      the way. (The second made miniterm exit with status 1 and an X error
      now and then when its window was closed.)
      - `real-select.sh`: `x-selection leave` asks for the selection and
        destroys its window with the display held, so the answer is
        certain to come too late; the selection is read again afterwards.
      - `late-x-error.sh`: a stand-in program that sets `xerror.c` up as
        miniterm does survives an error read while SDL shuts down, and
        does not without it. miniterm's own case cannot be brought about
        for certain; tried by hand on a busy machine, closing the window
        failed 6 times in 4000 before and never in 5000 after
- [x] `make check` holds on a busy machine. What used to fail there, and
      why (`DESIGN.md` has the reasoning):
      - "the window never appeared": the virtual display started itself
        afresh whenever its last client left and turned miniterm away
        when it connected just then. `tools/headless` starts it with
        `-noreset`;
      - the window found was gone a moment later: see "one window" above;
      - miniterm exited with status 1 and a BadWindow error when its
        window was closed: see above;
      - `stress-sh.script`, on a quiet machine too, about one run in
        twenty: `count=600` fell across the right edge, and `expect` read
        row by row;
      - `stress-sh.script` and `stress-bash.script`, one run in a hundred
        or so: the random bytes left a scroll region of three rows, which
        `clear` does not undo, and the next five lines of output scrolled
        in them. The scripts reset the terminal after the binary file and
        after the random bytes now, which needed the full reset of
        section 2;
      - `bash-paste.script`: the cursor was where the script waited for it
        after two of the three pasted lines as well as after all three,
        and the screen was saved in between when bash's drawing came in
        two pieces. The third line is now longer than the other two;
      - `window-picture.sh` typed a command before the prompt had come,
        so its output stood behind the prompt. `default-shell.sh` could
        have done the same, though it was not seen to;
      - `wrap-bash.script`: bash lost a Ctrl+C sent while it was drawing
        its line (3 runs in 100); the script uses Ctrl+U there now;
      - the helpers gave the window two seconds to appear and a file two
        seconds to be written, and slept a fixed time before photographing
        the window. None of these was seen to fail by itself; they wait
        for the thing itself now (`tests/e2e/lib.sh`), half a minute at
        most.
      - Tried by hand, not by `make check`: with three busy loops per
        processor (twelve on four), `make check` passed 20 times in a row
        and `make check-asan` 4 times. Two trials of 20 before the last
        three of these fixes passed 19 and 18. Twenty runs cannot show a
        failure that comes once in a few hundred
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
      - `test_scenes.c`: every scene of the `codes-*` scripts, 83 of them,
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
        and `-edges` for stopping at the edges of the screen); the
        conformance suite below, a file for each code
        (`tests/conformance/cursor-cuu.txt` and so on)
- [x] Cursor movement, the rest: CHA, HPA, VPA, CNL, CPL, HPR, VPR
      - `codes-cursor.script` (`-cha`, `-hpa`, `-vpa`, `-cnl`, `-cpl`, `-hpr`,
        `-vpr`); the conformance suite below, a file for each code
- [x] A conformance suite: cases that are the bytes going in and the
      screen to end up with, in text files (`tests/conformance/`, with a
      `README.md` on how a case is written), run by `make conformance`
      and by `make test`. So far the thirteen cursor movement codes
      above, 126 cases: each code with a number, with none and with 0,
      at the edge it stops at, after a character in the last column,
      and for the codes that move by rows inside, above and below a
      scroll region. And EL and ED, 42 cases: each way of erasing, the
      cursor's own cell and the cursor staying, the first and last cell,
      a number that means nothing, after a character in the last
      column, and for ED a scroll region
      - `build/conformance` itself; `tests/cli.sh`: a case with a wrong
        screen fails the run and is shown, and files that are not cases
        are refused. With the stop at the scroll region taken out of
        miniterm, four cases fail
- [ ] The screens of the suite are xterm's as remembered and read, not
      as tried: there is no xterm here. tmux 3.4, asked by
      `tests/conformance/tmux.sh`, shows another screen for 27 of the
      168: it has no HPR and VPR (16), and it differs after a character
      in the last column for CUB (2), VPA (1), EL (4) and ED (4). The
      cases side with xterm there. Least sure of those: that the
      character after an EL or ED that took in the last column is
      written in that column
- [ ] The suite has nothing but the cursor movement codes, EL and ED yet
- [x] Erasing: ED, EL
      - `codes-erase.script` (`-el0`, `-el1`, `-el2`, `-ed0`, `-ed1`, `-ed2`);
        the conformance suite above, `tests/conformance/erase-el.txt` and
        `erase-ed.txt`
- [ ] Erasing from the cursor on (`ESC [ K`) straight after a line that
      fills the row exactly takes the character in the last column with
      it: the cursor is still on that column, waiting to wrap, and its
      own cell goes. `printf '%s\033[K\n' 12345678901234567890` in a
      window of 20 columns shows 19 of them. A program that cuts its
      status line to the window's width and ends it with that code
      loses the last character: ninja does, in a window with an odd
      number of columns (in an even one its line is a column short).
      Seen with ninja 1.11 at 41 columns. xterm does the same, from
      memory, with none here to compare with, so it is left; keeping the
      character would mean guessing that the program did not aim at it.
      tmux 3.4 keeps the character (seen with `tests/conformance/
      tmux.sh`): to it the cursor is past the last column
      - held as it is by `test_screen.c` ("The cursor's own cell goes
        too"), and by two cases each in `tests/conformance/erase-el.txt`
        and `erase-ed.txt`, which have it as what xterm does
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
- [x] Alternate screen (modes 1049, 1047 and 47, and 1048 for the cursor
      alone). A program that fills the window goes to a second screen and
      comes back: the shell's screen, its colours, the cursor and the
      scrollback are as they were. The second screen keeps no lines, and
      from it the shell's lines cannot be scrolled into view. The cursor's
      place, the pen, the scroll region and whether the cursor is shown go
      along from one screen to the other; 1049 saves the cursor on the way
      there and restores it on the way back. A selection is given up when
      the screen changes. A window resized meanwhile resizes both
      - `codes-alt.script` (seven scenes; `test_scenes.c` feeds them in
        pieces); `test_term.c`, `test_screen.c`; `fullscreen-vim.script`,
        `fullscreen-less.script` (the shell's screen, cells and scrollback
        saved before and after, pictures of both), `fullscreen-resize.script`
        (the window made smaller and larger under vim), `top.sh` (top
        between `tput smcup` and `tput rmcup`)
      - `tmux-reference.sh codes-alt`: tmux shows the same for five of the
        seven scenes. It blanks the other screen every time it is gone to,
        where 47 here keeps what was left there, and it has no 1048
- [ ] Whether xterm does the same in the corners. All of this is from
      memory of xterm, which is not on this machine, and tmux can settle
      only the third:
      - 47 neither blanks the other screen nor moves the cursor, so what
        a program left there is shown again the next time (tmux blanks
        it every time);
      - 1047 blanks the other screen on the way back, not on the way
        there;
      - the scroll region is one for both screens (tmux agrees);
      - 1048 saves and restores into the same place as DECSC and DECRC,
        so the two overwrite each other; each screen has a place of its
        own, and 1049 uses the shell's screen's. tmux has no 1048 to
        compare with;
      - `ESC [ ? 1049 l` on the shell's screen does nothing here; xterm
        may restore the cursor.
      vim and less send 1049 only, so none of this shows in them
- [x] Show and hide the cursor (DECTCEM, mode 25). top hides it while it
      runs; vim while it draws
      - `test_term.c`, `test_render.c` (a hidden cursor is not drawn, and
        only its row is drawn again)
- [x] Application cursor keys (DECCKM, mode 1): see section 1
- [x] The keypad modes (DECKPAM, DECKPNM) are taken, and change nothing:
      see "Left as it is on purpose"
      - `test_term.c`
- [ ] Modes: insert, autowrap, origin
- [ ] Settable tab stops (HTS, TBC, CHT, CBT)
- [x] A program that asks which terminal this is gets an answer in
      xterm's words. To `ESC [ c` (DA1): `ESC [ ? 1 ; 2 c`, a VT100 with
      advanced video, which is what xterm says when set up as a VT100. To
      `ESC [ > c` (DA2): `ESC [ > 0 ; 277 ; 0 c`, kind of terminal 0,
      version 277. Each also with a 0 for its number; with any other
      number it is not the question and gets no answer
      - `device-attributes.script`: a shell script asks both and prints
        what came back; vim, which asks the second at start, writes what
        it was told into its first line (`device-attributes.expected`,
        `-vim.expected`); `test_term.c`: both questions, cut into pieces,
        and nine things that are not the question
- [ ] Which answers, where xterm has several. An xterm of today, left as
      it comes, says it is a VT420 and lists what it can do
      (`ESC [ ? 64 ; 1 ; 2 ; 6 ; ...c`, from memory) and gives 41 as its
      kind; miniterm has little of that list and says VT100. The version
      is xterm's patch number, which programs compare with the patch in
      which xterm learned something: 277 is where vim takes the SGR mouse
      to begin, from memory of its source. With no xterm here, none of
      this is compared with the real thing
- [ ] An answer nobody reads is on the command line afterwards, as if
      typed, without an Enter: `printf '\033[c'` at a prompt leaves
      `^[[?1;2c` there, and so can a binary file or line noise on the
      screen, in which the three bytes of the question turn up (27 times
      in 64 MB of random bytes, tried once). xterm is the same. Ctrl+U
      or Ctrl+C clears it
      - `device-attributes.script` shows it and clears it; the `stress-*`
        scripts press Ctrl+U before the command that follows the noise
- [ ] The third question of the kind (`ESC [ = c`, DA3) gets no answer
- [x] A program that asks where the cursor is (DSR 6, `ESC [ 6 n`) is
      told, in xterm's form: `ESC [ row ; column R`, both counted from 1,
      on whichever screen is in use. After a character in the last
      column the cursor is still in that column, and that is the answer.
      And one that asks whether the terminal is well (DSR 5, `ESC [ 5 n`)
      is told that it is: `ESC [ 0 n`
      - `cursor-report.script`: a shell script asks where the cursor is,
        puts it in three places and asks again, fills a row and asks,
        asks for the status, and prints each answer
        (`cursor-report.expected`); `test_term.c`: the same, the other
        screen, a window of 300 columns, the question cut into pieces,
        and eight things that are not the question
- [ ] The same question with a question mark (`ESC [ ? 6 n`), which xterm
      answers with a question mark in the answer, is skipped. So are the
      other numbers of DSR
- [ ] Whether xterm gives the same column after a character in the last
      column: from memory, it does
- [ ] Two more questions get no answer: the terminal's own names for
      keys and colours (XTGETTCAP, `DCS + q` and a name in hex) and
      whether a mode is set (DECRQM, `ESC [ ? n $ p`). vim asks both
      once it has the answers above
- [x] Full reset (RIS, `ESC c`): a blank screen, the cursor in the top
      left corner, the default style, the whole screen as the scroll
      region, nothing saved, no scrollback, no bracketed paste. It is what
      `reset` sends, and the way out after a binary file on the screen
      - `codes-scroll.script` (`codes-scroll-ris.expected` and its cells:
        six lines after a reset fill rows 1 to 6 where a region of rows 2
        to 5 and a reversed pen had been set); `test_term.c`; the
        `stress-*` scripts depend on it
- [ ] Whether xterm's full reset empties the scrollback too: it does
      here, from memory
- [ ] Soft reset (DECSTR)
- [ ] Line-drawing character set (ESC ( 0). Programs use it for frames
      when the language settings do not say UTF-8, and the frame then
      shows as letters: `LC_ALL=C whiptail --msgbox x 8 30` has `lqqqk`
      for its top edge. With UTF-8 settings they send box drawing
      characters, which are drawn (section 4)
- [x] The window's title follows the program in the window (OSC 0 and
      OSC 2, ended by BEL or by ST). bash's usual prompt names the window
      `user@host: folder`, and it changes with every `cd`. Until a
      program names it the window is called `miniterm`. Both screens
      have the one title, and a full reset leaves it alone
      - `real-title.sh`: another program reads the window's name from
        the display (`tools/window-title.c`, both properties) after bash
        is given Debian's prompt with real keys, after `cd`, and after a
        command sets a title of its own; `title.script`: the same from
        miniterm's side, with a prompt, a command that runs, and vim
        (`title-start`, `-prompt`, `-moved`, `-command.expected`);
        `codes-title.script` (`-osc0`, `-osc2`, each with the screen,
        on which nothing shows, and the title); `test_term.c`;
        `test_scenes.c` cuts the scenes at every byte; `script-waits.sh`:
        a script that waits for a title the window never gets fails and
        says what the window is called
- [x] A title put away and taken back (`ESC [ 22 ; 0 t` and
      `ESC [ 23 ; 0 t`, with 2 or no number for the 0, and with the
      third number vim adds). vim with `set title` names the window
      after its file and leaves the shell's title behind when it quits.
      Ten are kept; an eleventh pushes the oldest out
      - `title.script` (`title-vim`, `title-after-vim.expected`);
        `codes-title.script` (`-back`, `-two`); `test_term.c`: eleven
        put away and ten taken back, nothing put away, the other screen
- [x] A title is made safe before the window gets it: bytes that are
      not UTF-8 become U+FFFD, control characters are left out, and
      what is past 1023 bytes is cut off at the end of a character.
      Characters outside ASCII arrive whole
      - `test_term.c`; a title with é and € in `real-title.sh`,
        `title.script` and `codes-title.script`
- [x] An empty title gives the window its own name back
      - `codes-title.script` (`-empty`), `real-title.sh`, `test_term.c`
- [ ] A program that sets a title with every line does not send the
      display one request for each: the window is renamed as often as
      it is drawn, a hundred times a second at most
      - unproven: no test counts the requests. Tried by hand: 200000
        titles in 2.4 seconds renamed the window 242 times, counted by
        a program listening on the display, and the last title was the
        one left
- [ ] The icon's name (OSC 1) is skipped, and so is `ESC [ 22 ; 1 t`:
      there is no icon to name
- [ ] The title cannot be asked for (`ESC [ 21 t`). Left out on purpose:
      the answer would be typed at the prompt, so a file on the screen
      could set a title and have it typed. xterm's other window
      operations (`ESC [ n t`: resize, move, report the size) are
      skipped as well
- [ ] Where this may differ from xterm, from memory, with none here to
      try: an empty title shows an empty title bar there; ten titles
      put away is its limit; a full reset leaves the title alone; what
      the third number of `ESC [ 22 ; 0 ; 0 t` does is not known, and it
      is passed over here
- [ ] The older of the window's two name properties, `WM_NAME`, gets
      the title as UTF-8 although its type says Latin-1. SDL writes it
      that way. A program that reads only that one shows é as two
      characters; window managers read `_NET_WM_NAME`
- [ ] The title under a real window manager, in a title bar: never
      seen, there is no window manager on the development machine
- [x] Bracketed paste mode (DECSET and DECRST 2004): pasted text goes
      between `ESC [ 200 ~` and `ESC [ 201 ~` while the program asks for it
      - `paste.script`: `cat -v` shows the marks after asking and none after
        it stops (`paste-bracketed.expected`); `bash-paste.script`: bash
        keeps three pasted lines on the command line; `test_term.c` (the
        mode), `test_input.c` (the bytes)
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
- [x] vim and less run on a screen of their own and leave the shell's
      as it was: the text, the colours, the cursor, and a scrollback with
      nothing of theirs in it
      - `fullscreen-vim.script`, `fullscreen-less.script`: the screen,
        the cells and the scrollback saved before and after, and the
        pictures `fullscreen-*-before`, `-open` and `-after.expected.png`
- [ ] top on a screen of its own. It runs and its keys work, but it
      draws on the shell's screen, its last picture stays there when it
      quits and its first line goes into the scrollback, because it never
      asks for the other screen. Left so on purpose (see the top of this
      file); unticked because it is not what was wanted. What would
      change it is a rule for programs that do not ask, and none is
      known that is not a guess at which program is running
      - `top.sh` holds what does work: nothing of top's in the
        scrollback while it runs, one line when it quits, every key
        known to it, and the shell's screen as it was between
        `tput smcup` and `tput rmcup`
- [x] tmux inside miniterm, as far as tried: a window split into three
      panes, each with a shell that runs a command, the borders drawn as
      lines, and the server ended from inside
      - `frames.script` with `frames-tmux.expected` and its picture. tmux
        is started with `-u` there; without UTF-8 in the language
        settings it draws its borders with the line-drawing character
        set, which is missing (above)
- [ ] The rest of tmux inside miniterm: its status line, copy mode, the
      mouse, a resize, and what it asks the terminal at start. Not tried
- [ ] vim asks more questions at start that get no answer, and goes on
      without them. It is now told where the cursor is (it asks twice,
      to see how wide a character is and whether a string it sent was
      skipped) and which terminal this is. Told which terminal, it asks
      for ten of the terminal's own names for keys and colours
      (`DCS + q`); told where the cursor is as well, it also asks
      whether the cursor blinks (`ESC [ ? 12 $ p`). Tried with a
      stand-in for the terminal that gave one answer, the other, both
      and neither. Nothing that vim shows was seen to change
- [ ] A key pressed in the moment vim starts can make vim show a piece
      of the terminal's answer about its background colour
      (`6/1616/161`) in the corner where it shows a command being typed.
      It is gone at vim's next redraw, within half a second, and nothing
      is typed into the text. Seen in 2 of 3 runs of a script that
      pressed End as soon as the file's name showed; whether vim does
      this in any terminal that answers is not known
- [ ] What else vim sends at start that is skipped, from a recording of
      it inside miniterm: focus reporting (`ESC [ ? 1004 h`, section 7),
      xterm's way to tell keys with modifiers apart
      (`ESC [ > 4 ; 2 m`, section 7) and the question what that is set
      to (`ESC [ ? 4 m`), and the blinking cursor switched on and off
      again (`ESC [ ? 12 h`, section 9). The window title it puts away
      is now put away (above)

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
      - `codes-colour.script` (`-erase`, and `-scroll` for a line feed);
        `test_term.c`
- [x] The row that a wrap at the right edge scrolls in is the exception:
      it is plain. A line of text with a background colour that is longer
      than the window, written on the last row, used to colour the next
      row from end to end; now the colour ends with the text. xterm
      colours the row
      - `codes-colour.script` (`codes-colour-scroll.expected`, `-cells`
        and the picture); `test_screen.c` (`test_styles`): on the last
        row, on the last row of a scroll region, with a wide character
        that goes to the next row whole, and the line feed beside each
- [ ] A line feed on the last row with a background colour in force
      still brings in a coloured row, as in xterm (from memory): a
      program that sends the newline before it resets the colour,
      `printf '\033[41mFAILED\n\033[m'`, leaves red on the next row
      wherever what is written next does not cover it. A program that
      scrolls a coloured screen by line feeds depends on this, and the
      two cannot be told apart. The red row in the build log was a line
      that wrapped; whether that tool also sends its newline before the
      reset is not known
      - held as it is by `codes-colour.script` (`-scroll`) and
        `test_screen.c` (`test_styles`: the line feed beside each wrap)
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

- [x] Glyphs for Latin-1, U+00A0 to U+00FF: accented letters, and signs
      such as the pound, the degree and the fractions. The soft hyphen is
      drawn as a hyphen
      - `codes-utf8-latin1.expected.png`: all 96 in the window, pixel for
        pixel; `test_font.c`: each has a glyph that no other character
        has, none is blank but the no-break space, none uses the last row,
        only accented capitals use the first, and an accented lowercase
        letter is its ASCII letter from row 5 down
- [x] A glyph of its own for the replacement character U+FFFD, a question
      mark in a diamond, so that bytes that were no character can be told
      from a character the font does not have
      - `test_font.c`; `codes-utf8-bad.expected.png`, and the boxes in
        `codes-utf8-characters.expected.png`
- [x] Box drawing, U+2500 to U+257F, all 128: light, heavy and double
      lines and their mixtures, dashed lines, rounded corners, diagonals
      and half lines. A line goes on from cell to cell without a gap or
      a step, whichever characters meet
      - `test_boxes.c`: every glyph reaches each edge of its cell with
        what its name says it has there, at the same pixels as every
        other, and reaches no other edge (500 edges); 35 glyphs compared
        with their whole picture. `test_render.c`: a frame of nine cells
        is one closed rectangle, pixel by pixel, at scale 1 and 2.
        `codes-boxes-all.expected.png` and
        `codes-boxes-joined.expected.png`; in real programs,
        `frames-dialog.expected.png` (whiptail) and
        `frames-tmux.expected.png`
- [x] Block elements, U+2580 to U+259F, all 32: halves, eighths from the
      bottom and from the left, quadrants and three shades, filling the
      cell to its edges
      - `test_boxes.c`: the eighths by arithmetic, halves and quadrants
        that add up to the full block, the shades by their share of
        pixels and by going on evenly from cell to cell; the two
        `codes-boxes` pictures
- [x] Bold and italic leave box drawing and block elements as they are:
      thicker to one side or leaning, they would not join
      - `test_render.c`: the frame in bold italic is the same picture,
        and a letter in the same pen is not
- [ ] mc: not on this machine, so not tried. It draws with the same
      characters as the dialog in `frames.script`
- [ ] Whether xterm draws them alike: none here to compare with. Where a
      light line sits in the cell, how thick a heavy one is and how a
      rounded corner turns are this font's own choices
- [ ] Glyphs beyond these: the euro sign, curly quotes and dashes,
      arrows, the geometric shapes after U+259F; Latin Extended (the oe
      ligature of French is not in Latin-1). All of these are the box
      today
- [x] Wide characters take two cells: Chinese, Japanese and Korean,
      fullwidth forms, most emoji. Which characters those are is taken
      from the C library, which is what a shell asks, so the cursor and
      what is printed after them are where the shell thinks they are
      - `test_wide.c`: the table against the C library's `wcwidth` for
        all 1114047 characters; the cells and the cursor after writing
        them; the terminal's answer to "where is the cursor" after three
        of them, an emoji, and a family of three emoji with joiners.
        `codes-wide.script` with `codes-wide-characters.expected`, its
        cells and its picture. `wide-programs.script`: in bash, the cursor
        after typing them, after Left, Home and End, after a letter put
        in between and after Backspace, and the row as it should read
        each time
- [x] At the right edge a wide character is never cut in half: with one
      cell left it goes to the next line whole, and a command line in
      bash that is longer than the window wraps where bash expects
      - `test_wide.c`; `codes-wide-edge.expected` with its cells and
        picture; `wide-programs.script`: a command of 12 wide characters
        in a window of 24 columns, with the ninth not fitting, then
        shifted two cells so that the eighth just fits, and its output,
        which fills a row exactly (`wide-programs-bash.expected`)
- [x] Half a wide character does not stay behind: when one of its cells
      is written over, erased, deleted, pushed off the edge or cut off by
      a narrower window, the other becomes a blank
      - `test_wide.c` (21 cases, as rows before and after);
        `codes-wide-over.expected`, `codes-wide-erased.expected`,
        `codes-wide-moved.expected`
- [x] The cursor on a wide character is as wide as the character; a
      selection takes it whole; a double click takes a run of them as a
      word, also across the right edge; copied text has each once
      - `test_wide.c`; `wide-programs.script` with
        `wide-programs-drag.expected` and `wide-programs-word.expected`
- [x] REP repeats a wide character
      - `test_wide.c`; `codes-wide-rep.expected`
- [x] vim with wide characters: the cursor at the end of a line, on a
      wide character, after deleting one, and past an emoji, where vim's
      ruler says it is
      - `wide-programs.script` with `wide-programs-vim.expected`
- [ ] Glyphs for wide characters: there are none. Each is a hollow box
      two cells wide (`codes-wide-characters.expected.png`). A real glyph
      for each of some tens of thousands of characters is not something
      to draw by hand, and no font can be loaded on this machine
- [x] A character that takes no cell (a combining accent, the joiner in
      an emoji, a variation selector) takes none: what follows is where
      the shell thinks it is. Before, it took a cell and showed a box
      - `test_wide.c`; `codes-wide-none.expected`
- [x] A combining mark stays with the character before it, in that
      character's cell: `e` and a combining accent are an accented e in
      one cell. A cell keeps two marks. The mark goes on the character
      before the cursor: also on one in the last column, on a wide one,
      and after the cursor was moved there
      - `test_marks.c`; `codes-marks-kept.expected`,
        `codes-marks-edge.expected` and `codes-marks-moved.expected`,
        each with its cells; `marks-programs.script`: in bash, the row
        and the cursor after typing the letter and its accent, after
        Left, after a letter put in before it, and after Backspace
- [x] The marks come back out with their character: in the copied
      selection, the text of the screen and the scrollback, after the
      character and in the order they came
      - `test_marks.c`; `marks-programs.script` with
        `marks-programs-word.expected` (a double click),
        `marks-programs-drag.expected` and `marks-programs-line.expected`
        (a letter with two marks)
- [x] The marks go where their cell goes and are gone with it: written
      over, erased, moved by ICH and DCH, at a new window size, into the
      scrollback
      - `test_marks.c`; `codes-marks-change.expected`
- [x] The mark is drawn on its letter: as the hand-drawn character where
      Latin-1 has one for the pair, and by rule for 24 marks otherwise:
      over, under and through the letter. Capitals and tall letters make
      room for a mark over them, i and j lose their dot, a second mark
      goes over the first. Bold, italic, colours and the cursor take the
      mark with the letter
      - `test_marks.c`: the 53 pairs of Latin-1, each rule for every
        letter and mark it is about, and a row of `e` with the accent in
        eight styles against a row of `é`, pixel for pixel, at scale 1
        and 2. `codes-marks-accents.expected.png` and
        `codes-marks-styles.expected.png`
- [x] vim and tmux with combining marks: vim's cursor at the end of a
      line with one, on the letter that has it, after deleting that
      letter, and past a letter with two; a file shown through tmux
      - `marks-programs.script` with `marks-programs-vim.expected`,
        `marks-programs-tmux.expected` and its picture
- [ ] More than two marks on a character: the third and later ones are
      not kept. Text piled with marks for effect loses them, and so
      does a flag written as a black flag and six tag characters
- [ ] Marks the font has no picture of are kept and copied but not
      drawn: the rest of U+0300 to U+036F (the phonetic ones, the Greek
      ones, ring and tilde below), and those of every other script. No
      mark is drawn on a wide character
- [ ] Two marks over a capital are drawn onto each other; a mark under
      g, p, q or y runs into the descender
- [ ] Characters that are a letter and a mark as one character outside
      Latin-1 (`š`, `ő`, `ę`) are still the box, although the same
      letter sent as letter and mark is drawn. Drawing them from their
      parts needs a table of which parts
- [ ] An emoji made of several joined together shows as its parts side
      by side, each a box; the joiners between them are kept, so it
      copies whole
- [ ] In a program that leaves editing the line to the kernel (`sh`,
      `cat`), Backspace after a letter with a combining mark takes only
      the mark off the line but rubs out the letter's cell, so the row
      shows one letter less than the line has. The kernel sends "back,
      blank, back" for every character it removes, whatever its width.
      bash and other line editors do it themselves and are right
- [ ] Whether xterm puts a mark on the same cell in every case, and how
      many it keeps: none here to compare with. Here a mark with nothing
      before the cursor on its line is dropped, and REP repeats a letter
      without the marks put on it
- [ ] In a program that leaves editing the line to the kernel (`sh`,
      `cat`), Backspace over a wide character rubs it out and leaves the
      cursor one cell too far right: the kernel sends "back, blank,
      back" for one cell, whatever the character's width. xterm has the
      same, from memory; bash and other line editors do it themselves
      and are right
- [ ] Emoji that terminals disagree about: a sign made an emoji by a
      variation selector is one cell here, as to the C library, and a
      flag is two cells of one each. Programs with tables of their own
      (vim, tmux) may count some characters differently from the C
      library, mostly ones new to Unicode; only what is in
      `fixtures/wide.txt` was tried
- [ ] A character the C library does not know (one Unicode has not
      given out, or one newer than the library) is one cell and a box
      here. bash takes it for part of the letter before it, with no
      width: Left and Backspace take the two together and end up right,
      but Right over the two leaves bash's cursor one cell short of
      where the text is. Seen with U+0378; which of the two is right
      for a terminal was not settled
- [ ] After an upgrade of the C library the table may be behind it:
      `test_wide.c` then fails, on purpose, until `make width-table` has
      made the table again
- [x] Bold and italic drawn from the built-in font: bold by drawing every
      pixel twice, italic by leaning the glyph
      - `test_render.c`; `codes-colour-attrs.expected.png`

## 5. Scrollback

The proofs are `scrollback.script`, which runs `seq 1 20000` in a window of
24 rows and saves six screens on the way back and forth, the helper
`tests/e2e/real-scroll.sh`, and the unit tests named.

- [x] Lines that scroll off the top are kept: the last 10000
      - `scrollback.script`: scrolled back as far as it goes, the top row
        is 9978, the oldest of 10000 (`scrollback-top.expected`);
        `test_screen.c`: the oldest line makes room for the newest, and the
        cells keep their colours, attributes and wrap mark
- [x] Which lines: those that leave the top by a line feed, a wrap, IND, NEL
      or SU, with the scroll region starting at the first row, and those a
      shrinking window pushes out. Not lines that are deleted or erased, or
      that scroll out of a region further down
      - `test_screen.c`, `test_term.c`; `test_scenes.c`: the kept lines are
        part of the state that must be the same however a scene's bytes
        are cut up
- [ ] Whether xterm keeps the same lines, in particular those SU pushes
      out: done from memory, there is no xterm on this machine
- [x] Scrolling back and forward with Shift+PageUp and Shift+PageDown, a
      page less one line at a time
      - `scrollback.script` (`scrollback-page.expected`: the old top row is
        the new last row); as real key presses in `real-scroll.sh`, which
        also checks that plain PageUp and PageDown still go to the program
- [x] The same with the mouse wheel, three lines a notch
      - `scrollback.script` (`scrollback-wheel.expected`); the wheel of the
        display's mouse turned for real in `real-scroll.sh`
- [x] The view stops at the oldest kept line and at the bottom
      - `scrollback.script`: 500 pages up and 2400 notches down;
        `test_screen.c`
- [x] The view stays where it is put while new output arrives
      - `scrollback.script`: 5400 lines up, 301 lines arrive, and the
        screen saved after them is the one saved before
        (`scrollback-partway.expected`, `scrollback-still.expected`, and the
        picture `scrollback-partway.expected.png`); `test_screen.c`;
        `test_render.c`: the picture does not change and nothing is drawn
- [x] Unless the lines in view are the oldest and are dropped to make room:
      then the view moves on with the rest
      - `test_screen.c`. Unit test only
- [x] Typing takes the view back to the bottom. New output does not: that
      would undo the item before last
      - `scrollback.script` (`scrollback-bottom.expected`); a real key press
        in `real-scroll.sh`
- [x] The cursor is drawn where its line is in the view, and not at all
      when that is below the last row
      - `test_render.c`; `scrollback-partway.expected.png` has no cursor
- [x] ED 3 empties the scrollback (`clear` sends it)
      - `test_term.c`. Unit test only
- [x] A narrower window shows the start of kept lines, and all of them again
      when widened
      - `test_screen.c`. Unit test only
- [ ] A window made taller gets its lines back from the scrollback. It gets
      empty rows at the bottom instead, as before
- [ ] Keys to jump to the top and the bottom without typing
- [ ] Choosing how many lines are kept (an option or the config file)
- [x] A scrollbar at the right edge, beside the columns and not on one:
      `-g 40x10` gives the shell 40 columns in a window six pixels wider
      - `scrollbar.script`: `stty size` says 10 40 and the pictures are 330
        pixels wide; `test_render.c`: the sizes both ways, and no cell is
        drawn on the strip; `outside-resize.sh`: a window of 490 pixels has
        60 columns; `window-picture.sh`: the window on the display is the
        saved picture, strip included
- [x] Its thumb shows where the view is and how much is kept: the height is
      the window's share of all lines (twelve pixels at least), the place
      is the view's, at the bottom when not scrolled back; with nothing
      kept it fills the strip
      - `test_render.c`: heights and places, and the pixels drawn;
        `scrollback.script`: with 10000 lines kept, the pictures at the
        bottom, 5400 lines back and at the top
        (`scrollback-bottom`, `-partway`, `-top.expected.png`) have the thumb
        at pixel rows 376, 173 and 0; `scrollbar.script`: five pictures
- [x] Dragging the thumb moves the view; past either end it stops at the
      oldest kept line and at the bottom
      - `scrollbar.script` (`scrollbar-dragged`, `scrollbar-top.expected`);
        `test_render.c`: the view each place of the thumb stands for; a
        real drag in `real-scrollbar.sh`
- [x] A click on the strip above or below the thumb moves a page
      - `scrollbar.script`; real clicks in `real-scrollbar.sh`
- [x] The mouse on the scrollbar selects nothing
      - `scrollbar.script` (`scrollbar-selection.expected`, empty),
        `real-scrollbar.sh`
- [ ] Holding the button on the strip does not go on paging
- [ ] The thumb does not light up under the pointer or while it is held
- [ ] Text reflows when the window width changes

Searching. The proofs are `search.script`, whose keys are put into
miniterm's event queue; the helper `tests/e2e/real-search.sh`, which
presses the display's keys and photographs the window; `test_search.c`
(new) for what is found and where the view goes; and `test_render.c`
(`check_search_box`) for the pixels.

- [x] Ctrl+Shift+F opens a search box over the focused pane: 24 cells at
      the right end of its first row, in a colour of its own, with the
      word "Find:", what has been typed and a mark where the next
      character goes. The key is the terminal's own and is not sent to
      the program. Nothing is selected and the view does not move until
      something is typed
      - `search.script` (`search-open.expected`, empty, and the picture);
        `real-search.sh`: the key pressed on the display's keyboard, and
        the window on the display is the saved picture, box included;
        `test_render.c`: which cells the box takes and what is in each,
        at scale 1 and 2, that it keeps off the scrollbar, and that it is
        drawn again when its row is
- [x] Typing jumps to the nearest hit above: what is typed is looked for
      from the last row of the window upwards, through the grid and the
      kept lines. A hit in the window is selected where it is; for one
      above it the view goes there, with the hit in its middle row
      - `search.script`: `5` is in the window and the view stays
        (`search-near.expected` and the picture); `50` is not, and the
        view is seven lines back with 50 in its sixth row (`search-jump`,
        `search-jump-view.expected`); `needle`, 58 lines back
        (`search-first`, `search-first-view.expected`); `real-search.sh`:
        typed for real, 48 lines back; `test_search.c`: the last place at
        or before a cell, in the grid, in the kept lines, wherever the
        view is, and the view after each hit
- [x] The hit is highlighted: it is the selection, drawn with its two
      colours swapped. It stays on its text like any selection, is given
      up when its text changes, and Ctrl+Shift+C copies it
      - the pictures `search-near`, `search-first`, `search-wrapped`,
        `search-under.expected.png`; `search-copied.expected`;
        `test_search.c`: a hit written over or dropped from a full
        scrollback is no longer selected, and the search starts over
        from where it stood; writing beside it leaves it
- [x] Enter and the Up key go to the next hit further up, Shift+Enter
      and the Down key to the next one down. Where there is none the hit
      stays; the search does not go round
      - `search.script` (`search-wrapped`, `-third`, `-top`, `-down`,
        `-down-key`, `-up-key.expected`); `real-search.sh`: Enter and
        Shift+Enter for real, to 42 and back to 142; `test_search.c`
- [x] Backspace takes the last character off. More typing, and less,
      looks again from the hit the search stands at, so a hit that still
      fits stays
      - `search.script` (`search-shorter`, `-emptied`, `-longer`,
        `-again.expected`); `real-search.sh`; `test_search.c`
- [x] A text that is not found: nothing is selected, the view stays, and
      the box changes colour
      - `search.script` (`search-failed.expected`, empty, and the
        picture); `test_search.c`; `test_render.c`
- [x] A hit can run over the right edge, from one row into the next, when
      the line did. It never reaches from one line into another, and
      blanks after the end of a line are not text
      - `search.script` (`search-wrapped.expected`: `NEEDLE`, of which
        `NEED` ends a row, and the picture); `repaint.script`: not when
        the lower row has been painted over since (section 6);
        `test_search.c`: also a line
        with its first row kept and its second in the grid, and a kept
        line wider than the window, which is shown without its end and
        does not run on
- [x] Small letters match capitals too; with a capital in it, the text
      matches as written
      - `search.script`: `needle` finds `Needle`, `NEEDLE` and `needle`,
        `Needle` only the first (`search-exact`,
        `search-exact-only.expected`); `test_search.c`
- [x] The box has the keyboard while it is open: nothing typed reaches
      the shell, and the cursor on the screen is a hollow box. Escape
      closes it; the hit stays selected and the view where it is, and
      what is typed then goes to the shell and takes the view to the
      bottom
      - `search.script`: after all that was typed into the box, Enters
        among it, the command line holds only what was typed after Escape
        (`search-after.expected`, `search-closed.expected` and the
        picture); `real-search.sh`: with real keys, where a key brings
        its text as a second event, an `x` typed after Escape is alone on
        the command line; `test_render.c`: the hollow cursor, which does
        not blink
- [x] Ctrl+Shift+V and Shift+Insert paste the first line of the
      clipboard into the box
      - `search.script` (`search-pasted.expected`)
- [x] A hit in the first row, where the box is, is not hidden: the box
      is drawn over the last row then
      - `search.script` (`search-under.expected.png`); `test_render.c`:
        selected cells under the box, beside it and in another row, and
        a window of one row
- [x] Each pane has its own box, which stays open while another pane is
      typed in
      - `search.script` (`search-pane`, `-pane-left`,
        `-pane-right.expected`, `search-panes.expected.png`);
        `test_render.c`: a box in the second of two views
- [x] On the alternate screen the search is of what the window shows;
      when the program changes screens under an open box, the text is
      looked for on the screen now shown
      - `test_search.c`. Unit test only: no script searches in vim or
        less
- [x] The search compares characters, not cells. A wide character is
      one character and the hit takes both its cells; a combining mark is
      a character after the letter it is on, so `e` and an accent typed
      after it find the letter with that accent. What is found is whole
      cells: `cafe` does not find `café`, and a mark alone finds
      nothing. A hit can go across the right edge where a wide character
      did not fit and left a cell empty. In the box a wide character
      takes two cells and a mark is drawn on its letter, and Backspace
      takes a letter off together with its marks
      - `test_search.c` (`test_characters`); `test_render.c`
        (`check_characters`): the box's cells, a wide character that the
        room for the text would cut in half; `characters-split.script`:
        `日本` three times in a file, `café` written three ways, each
        found by what is typed and by nothing else
        (`characters-split-wide`, `-second`, `-three`, `-retyped`,
        `-plain`, `-mark-first`, `-mark`, `-whole.expected`, and the box
        in `characters-split-wide` and `-mark.expected.png`)
- [ ] A letter with a combining accent and the one character Unicode has
      for the two are different to the search, as they are to the
      screen: `é` typed as one character does not find `e` with the
      accent after it, and the other way round. Nothing is normalised
- [ ] All hits marked at once, and a count of them ("3 of 17"). One hit
      is shown, as the selection
- [ ] A mark for the hit that is not the selection: searching gives up
      what was selected before, and a click gives up the hit
- [ ] Going round from the oldest hit to the newest, and back
- [ ] Output that arrives while the box is open is not searched until
      the next key, and the search stands where it stood: lines that came
      after the box was opened are reached with Shift+Enter, not by
      typing
- [ ] Capitals and small letters of characters outside ASCII are
      different characters to the search
- [ ] Whole words only, regular expressions, a choice of matching case
- [ ] The box covers the right end of the first row (or of the last, for
      a hit in the first), in a pane narrower than 24 columns all of it.
      It cannot be moved, and the mouse does nothing to it: a click on it
      is a click on the cell under it
- [ ] The text in the box cannot be edited except at its end: no Left,
      Right, Home, End or Delete, and no selecting in it. The box is
      empty each time it is opened; the last text is not kept
- [ ] The part of a kept line that a narrower window does not show is not
      searched
- [ ] The search box under a real window manager, and with an input
      method that composes characters: never tried

## 6. Selection and clipboard

The proofs are `select.script`, `paste.script` and `bash-paste.script`,
whose mouse events are put into miniterm's event queue; the helper
`tests/e2e/real-select.sh`, which moves the display's mouse and has another
program read and own the X selections; and the unit tests named
(`test_select.c` is new).

- [x] Dragging with the left button selects by characters, forwards or
      backwards, from the edge between two cells nearest the press to the
      one nearest the pointer
      - `select.script` (`select-chars`, `-rows`, `-backwards.expected`);
        `test_select.c`; a real drag in `real-select.sh`
- [x] Selected text is shown with its two colours swapped
      - `test_render.c`; the pictures `select-line`, `select-across`,
        `select-moved` and `bash-paste-selected.expected.png`
- [x] A double click selects a word: letters, digits, characters outside
      ASCII and `-_.,/~:@%+=?&#`, so a path, an option or a web address is
      one word. Blanks select as a run, other characters alone
      - `select.script` (`select-word`, `-option`, `-bracket.expected`);
        `test_select.c`; a real double click in `real-select.sh`
- [x] A triple click selects a line with its newline
      - `select.script` (`select-line.expected`), `paste.script` (the pasted
        line runs); `test_select.c`; a real triple click in `real-select.sh`
- [x] Dragging on after a double or triple click selects by words or lines;
      a fourth click starts over
      - `test_select.c`. Unit test only
- [x] The newline at the end of a line is selected by going past the end of
      its text, and the rest of the row is highlighted then; a selection
      that stops at the last letter has no newline
      - `test_select.c`; `paste.script`: part of a line pasted does not run
- [x] A line that wrapped at the right edge is one line: no newline at the
      wrap, a word across it is one word, a triple click takes all its rows
      - `select.script` (`select-wrapped-word`, `select-line.expected` and
        the picture); `test_select.c`
- [x] Two rows stop being one line when a program paints over the lower
      one: when it names the row (CUP, HVP, VPA, a restored cursor) and
      writes or erases at its first column, and when it erases the row
      whole or from its start to the cursor (EL 2, EL 1), however it got
      there. (A search used to find `0ZZ` where `ZZ` had been drawn over
      the second row of a line of zeros, and three clicks took both rows.)
      - `repaint.script` (`repaint-named`, `-erased.expected`: the upper
        row alone; `-named-found`, `-erased-found.expected`, empty; and
        `repaint-wrapped`, `-wrapped-found.expected` for a line that was
        left alone); `test_screen.c` (`test_painted_over`): each way of
        naming a row and of leaving it, each erase, at the first column
        and further in; `test_term.c`: the codes; `test_search.c`
- [x] A command line in bash that takes several rows stays one line
      while it is edited. bash writes and erases the start of the lower
      rows itself, but never names a row and erases only from the cursor
      on
      - `joined-bash.script`: three clicks on the first row select the
        whole line after typing past a full row a character at a time,
        after Backspace, an insert, Delete and Ctrl+K at the start of
        the second row, after Delete in the first row and after Ctrl+L
        (eight saved selections); `test_term.c`: the sequences of a
        recording of bash, one by one
- [ ] A program that draws over the lower row the way bash edits its
      line stays one line with the row above: up by rows, a carriage
      return, erase from the cursor on, text (`ESC [ A`, CR, `ESC [ K`),
      as some progress displays do. Nothing sent tells the two apart.
      Inserting or deleting characters at the start of the lower row
      (ICH, DCH) parts nothing either. So a search can still find a text
      across two such rows, three clicks take both, and a web address
      that ends the upper row is underlined on into the lower one. Left
      so on purpose for now: the plain rule that would part them splits
      bash's own command lines, which is worse
      - `test_term.c` holds it as it is
- [ ] A program that names a row and goes on there with a line that did
      wrap parts the two rows. tmux may do that when it draws one row
      of a wrapped line again; not tried
- [ ] Whether xterm keeps such rows together: from memory it takes the
      mark off only when the end of the upper row is erased
- [x] Selecting in the scrollback, and from the scrollback into the grid
      - `select.script` (`select-across.expected`), `bash-paste.script`;
        `test_select.c`
- [x] The selection stays on its text: in the same rows while the view is
      scrolled back and output arrives, moving up with its line when the
      view is at the bottom, in other rows when the view is moved
      - `select.script`: `select-still.expected` is the text of
        `select-across`, and their pictures have the same rows (the
        scrollbar differs by the five lines that arrived);
        `select-moved.expected` and its picture; `test_select.c`
- [x] More than the window shows: with the button down, the wheel moves
      the view and the selection reaches the text now under the pointer
      - `select.script` (`select-long-held.expected`, with the button still
        down, and `select-long.expected`: 21 lines in a window of 10)
- [ ] The same with a real mouse: `real-select.sh` does not turn the wheel
      while it holds the button
- [ ] The view scrolls by itself when a drag goes past the top or bottom edge
- [x] A selection is given up when its text changes (written over, erased,
      moved by an insert or delete, scrolled within the grid, a new window
      size) and by a click; changes beside it leave it alone
      - `test_select.c`: fifteen kinds of change, each alone;
        `select.script` (`select-erased`, `select-click.expected`)
- [x] When its first line is dropped from a full scrollback the selection
      is given up whole, and no row stays marked: with the view on the
      oldest lines, the rows it was in show other lines by then. A
      selection that begins further down stays on its text
      - `dropped.script`: ten thousand lines kept, the two oldest selected,
        one more line of output (`dropped-gone.expected`, empty, and the
        pictures `dropped-selected` and `dropped-gone.expected.png`); then
        a selection in row 5 that is in row 2 and still selected three
        lines later (`dropped-kept.expected` and its picture);
        `test_select.c`: also an emptied scrollback, no scrollback at all,
        and a drag still going on when the line of its press is dropped
- [x] Letting go of the button gives the selection to the X primary
      selection, and does not touch the clipboard, as in xterm
      - `real-select.sh`: after a drag, a click with Shift, a double click
        and a triple click another program reads the selected text from
        the primary selection, and from the clipboard the text it put
        there itself; `select.script` (`select-word-primary`, and
        `select-word-clipboard`, `select-long-clipboard.expected`: what
        `set-clipboard` put there before anything was selected),
        `select-erased-primary.expected`: the primary selection outlives
        the selection on screen; `copy-keys-other.expected`,
        `dropped-clipboard.expected`
- [x] The middle button pastes the primary selection, Shift+Insert the
      clipboard; the view returns to the bottom
      - `real-select.sh`: text owned by another program, a different one in
        each, arrives in `cat`; `paste.script`, `bash-paste.script`
- [x] Ctrl+Shift+C copies the selection to the clipboard, the only way
      it gets there; with nothing selected the clipboard is left alone.
      The shell is not sent a Ctrl+C
      - `copy-keys.script` (`copy-keys-other`, `-copied`, `-nothing`, and
        `-pasted.expected` without a `^C` in it); `paste.script`: what
        Shift+Insert pastes is what the key copied; `dropped.script`: the
        command that waits there is not interrupted; `real-select.sh`:
        another program that owned the clipboard reads the selection from
        it after the real key press, and `cat` runs on
- [x] Ctrl+Shift+V pastes the clipboard, by the rules of every paste
      - `copy-keys.script`: a Ctrl+C and an escape in the text do not
        arrive (`copy-keys-pasted.expected`), and `cat -v` that asked for
        bracketed paste gets the marks, with the end mark inside the text
        made harmless (`copy-keys-bracketed.expected`); a real key press
        in `real-select.sh`
- [x] Shift and a click carry the selection on to the pointer: the nearer
      end moves there, by characters, words or lines as the selection was
      made, and the result is the primary selection
      - `extend.script` (`extend-forward`, `-backward`, `-inside`, `-words`,
        `-lines`, `-primary`, `-nothing.expected` and two pictures);
        `test_select.c`; a real Shift and click in `real-select.sh`
- [x] Pasted text: the end of a line is sent as Enter, control characters
      other than tab are left out, and it is marked as pasted when the
      program asked (bracketed paste, section 2)
      - `test_input.c`; `paste.script`, `bash-paste.script`
- [ ] Texts so long that X hands them over in pieces (INCR): left to SDL
      and not tried; the test program does not speak it either
- [ ] A program that takes more than a second to hand over its text:
      SDL gives up after that long and nothing is pasted, if its source
      is remembered rightly. Not tried
- [ ] Extending a selection with the right button, as xterm does
- [ ] Selecting a rectangle
- [ ] Whether xterm selects the same: the newline rules and the triple
      click are from memory, there is no xterm on this machine

## 7. Mouse and keyboard, the rest

- [x] Mouse reporting: a program that asks for the mouse gets it. With
      `set mouse=a` in vim a click puts the cursor on the cell clicked, a
      drag selects in vim and the wheel scrolls the file. Mode 1000
      reports the three buttons going down and coming up and each notch
      of the wheel; 1002 also the pointer moving while a button is down;
      1003 every movement; a movement is reported once for each cell the
      pointer comes to. While a program has the mouse, miniterm selects
      and pastes nothing with it and the wheel does not move the view.
      A press on the scrollbar is always miniterm's
      - `mouse-vim.script`: the cursor after two clicks, a drag that vim
        deletes, the wheel both ways (`mouse-vim-clicked`, `-deleted`,
        `-wheel.expected`, and `mouse-vim-nothing.expected`, empty: nothing
        was selected in miniterm); `mouse-reports.script`: what
        `cat -v` is sent in each of the three modes
        (`mouse-reports-clicks`, `-forms.expected`); `real-mouse.sh`: the
        display's mouse in vim, click, wheel and drag, and what a program
        that asked for every movement is sent (`real-mouse.expected`);
        `test_term.c` (the modes), `test_input.c` (the bytes)
- [x] The reports in xterm's SGR form when the program asks for it (mode
      1006, as vim does): `ESC [ < b ; column ; row M`, and `m` for a
      button coming up. Otherwise the old form, `ESC [ M` and three
      bytes. b is the button (0 left, 1 middle, 2 right, 64 and 65 the
      wheel), plus 8 for left Alt, 16 for Ctrl and 32 for a movement
      - `test_input.c`: both forms, every button and modifier;
        `mouse-reports.script` (`mouse-reports-forms.expected` has the old
        form); `real-mouse.sh` clicks with Ctrl and with Alt held
- [x] With Shift held the mouse is miniterm's whatever the program asked:
      a drag selects and a click carries the selection on, as in xterm
      - `mouse-reports.script` (`mouse-reports-shift.expected`),
        `mouse-vim.script` (`mouse-vim-shift.expected`, and vim's cursor
        has not moved); a real drag with Shift in vim in `real-mouse.sh`,
        read from the primary selection by another program
- [ ] Shift with the middle button and with the wheel while a program
      has the mouse: they paste and move the view by the same rule, and
      nothing tries them
- [x] While the view is scrolled back the mouse is miniterm's too: the
      lines in the window are not the ones the program is drawing on.
      The mouse selects there and the wheel moves the view; back at the
      bottom the program has it again. This is miniterm's own rule
      - `mouse-reports.script` (`mouse-reports-scrolled.expected`)
- [x] When the program stops asking, or after a full reset, the mouse
      selects again
      - `mouse-reports.script` (`mouse-reports-after.expected`),
        `mouse-vim.script` (`mouse-vim-after.expected`: after vim has
        quit); `test_term.c`
- [ ] In the old form a column or row past 223 cannot be sent, and
      nothing is sent for a click there. xterm sends something for
      those, from memory. Programs that ask for the SGR form are not
      affected
- [ ] The other ways to ask for the mouse and to have it reported: mode 9
      (presses only), 1005 and 1015 (two more forms for large windows),
      1001. They are skipped
- [ ] Whether xterm does the same in the corners; from memory, with none
      here to try: each of 1000, 1002 and 1003 taking the place of the
      last, and any of them switched off switching the mouse off; a
      movement with no button reported as button 3; Shift never reported
      because it is what keeps the mouse for the terminal
- [x] The wheel on the alternate screen scrolls a program that has not
      asked for the mouse: less, and vim without `set mouse=a`. There
      are no kept lines to move the view through there, so each notch is
      sent as three Up or Down keys, as many as the lines a notch moves
      the view on the shell's screen, in the form the program asked the
      arrow keys to have. This is xterm's alternate scroll
      - `wheel-alt.script`: less scrolls three lines a notch, down, up
        and down again (`wheel-alt-less-down`, `-more.expected`), and
        nothing of it is in the scrollback; vim's cursor goes down
        three lines a notch and up; `cat -v` on the alternate screen
        shows the keys, `ESC [ B` and after `ESC [ ? 1 h` `ESC O B`
        (`wheel-alt-keys.expected`); `real-mouse.sh` turns the display's
        wheel in less
- [x] A program can switch that off and on (mode 1007). It is on from
      the start and after a full reset
      - `wheel-alt.script`: after `ESC [ ? 1007 l` two notches send
        nothing, after `h` they send keys again; `test_term.c`
- [ ] Where this differs from xterm, or may: xterm has alternate scroll
      off until a program or a setting switches it on, from memory; here
      it is on, as in most newer terminals, because less does not ask.
      How many keys xterm sends for a notch is not known here. Shift and
      the wheel on the alternate screen send nothing
- [ ] The wheel in top scrolls the shell's scrollback, since top is on
      that screen
- [ ] Shift with the keypad's Insert, Page Up and Page Down goes to the
      program; with the keys beside the keypad it pastes and scrolls
- [x] Function keys F1 to F12 send what xterm sends: `ESC O P`, `Q`, `R`,
      `S` for F1 to F4 and `ESC [ 15 ~`, `17`, `18`, `19`, `20`, `21`,
      `23`, `24` for F5 to F12. With Shift, left Alt or Ctrl held the
      modifier goes along as xterm writes it: `ESC [ 1 ; m P` and
      `ESC [ 15 ; m ~`, where m is 1, plus 1 for Shift, 2 for Alt and 4
      for Ctrl. Application cursor keys change nothing for them
      - `test_input.c`: all twelve, plain and with five sets of modifiers;
        `real-keys.sh` presses all twelve on the display's keyboard, and
        nine more with Shift, Alt, Ctrl and Ctrl+Shift, for `cat -v`;
        `function-keys.script`: vim, with a mapping for each of F2 to F12
        alone and with Shift, Ctrl and Alt, types the name of the key it
        was given 44 times (`function-keys-vim.expected`), and F1 opens
        its help
      - The codes are those of the `xterm-256color` description on this
        machine (`kf1` to `kf63`), which is written from what xterm sends;
        there is no xterm here to press the keys in
- [ ] Keys past F12 (F13 to F24, where a keyboard has them) send nothing
- [x] Shift, Ctrl and left Alt with the arrows and the editing keys send
      what xterm sends: `ESC [ 1 ; m` and the letter for the arrows, Home
      and End, `ESC [ n ; m ~` for Insert, Delete, Page Up and Page Down,
      where m is 1, plus 1 for Shift, 2 for Alt and 4 for Ctrl. Always
      with `ESC [`, also after a program has asked for application cursor
      keys. So Ctrl+Left and Ctrl+Right in bash move by a word.
      Shift+PageUp, Shift+PageDown and Shift+Insert are miniterm's own
      and are not sent; with Ctrl or Alt as well they are
      - `test_input.c`: the ten keys with eleven sets of modifiers, in
        both forms of the cursor keys; `real-keys.sh` presses 28 of them
        on the display's keyboard for `cat -v`; `modifier-keys.script`:
        bash moves two words back and one forward
        (`modifier-keys-bash.expected`), and vim names 37 keys it was
        given, with Shift, Ctrl, Alt and Ctrl+Shift
        (`modifier-keys-vim.expected`)
      - The codes are those of the `xterm-256color` description on this
        machine (`kUP5`, `kDC3`, `kHOM6` and the like, up to m = 7);
        there is no xterm here to press the keys in
- [ ] Shift with a key of the keypad is not sent as a modifier: Shift and
      the keypad's 4 is Left, not Shift+Left, with Num Lock on or off.
      Ctrl and Alt are. What xterm sends there is not known
      - `test_input.c`; `real-keypad.sh` presses the keypad with Shift
Web addresses. The proofs are `url.script` and `url-alt.script`, whose
pointer movements are put into miniterm's event queue and whose
`expect-link` waits read which address the window was last drawn with a
line under; the helper
`tests/e2e/real-url.sh`, which moves the display's pointer and
photographs the window; `test_url.c` (new) for what an address is; and
`test_render.c` (`check_link`, `check_search_covers`) for the pixels.

- [x] A web address is underlined while the pointer is over any part of
      it, and plain again when the pointer is somewhere else. Nothing
      opens, and the pointer keeps its shape
      - `url.script`: the first, a middle and the last character of
        `https://example.com/docs/page.html`, the comma after it and the
        word before it (`url-none`, `url-hover.expected.png`);
        `real-url.sh`: the display's pointer, and all 272 pixels of the
        line in the photograph; `test_render.c`: the line is the row of
        pixels a program's underline is in, under exactly the cells of
        the link, and only the rows it is in or was in are drawn
- [x] An address begins with `http://`, `https://`, `ftp://` or
      `file://`, in capitals or small letters, and not in the middle of
      a word: `xhttps://` is none
      - `test_url.c` (`test_schemes`); `url.script`: `FTP://`, `file:///`
        and `xhttps://not.one`
- [x] It ends where the characters of an address end: at a blank, a
      quote, an angle bracket. A full stop, comma, colon, semicolon,
      question or exclamation mark or apostrophe at its end is not part
      of it, and neither is a closing bracket without an opening one:
      `(http://example.org/wiki/Terminal_(emulator))` gives the address
      with `_(emulator)` and without the last bracket
      - `test_url.c` (`test_ends`); `url.script`
- [x] An address that runs over the right edge is one address: the
      pointer on either row underlines it in both. Rows that only sit
      under each other are not joined (the `wrapped` mark, by the same
      rule as the search)
      - `url.script` (`url-wrapped.expected.png`, and the last line of
        the fixture, which ends in the next row); `real-url.sh`: both
        rows in the photograph; `test_url.c` (`test_wrapped`,
        `test_kept`): four rows, kept lines, a row painted over, a full
        row that does not run on
- [x] The line follows the text and not the pointer's last movement:
      when output or the wheel brings an address under a pointer that is
      still, it is underlined, and when the text moves away the line
      goes
      - `url.script`: the wheel, twice; `test_render.c`: the line stays
        on its text when the lines move up and when the view goes back
- [x] The pointer leaving the window takes the line away
      - `url.script` (`move-out`, `url-left.expected.png`, equal to the
        picture from before the pointer came); `real-url.sh`: the
        display's pointer, and no line in the photograph. Only the
        script proves that the word "the pointer has left" is acted on:
        for the real pointer SDL also reports a last movement to the
        window's edge, which is border and would do alone
- [x] While a mouse button is down and selecting, nothing is underlined;
      when it comes up over an address, that is. Selected cells of an
      address have the line too
      - `url.script` (`url-selected.expected.png`); `test_render.c`
- [x] A program that has asked for the mouse has it, and nothing is
      underlined; with Shift held, or the view scrolled back, the mouse
      is miniterm's and the address under it is underlined. When the
      program stops asking, the address under the pointer is underlined
      without the pointer moving
      - `url.script`: mode 1000 on, the view scrolled back and forward
        again, mode 1000 off; `real-url.sh`: Shift down and up on the
        display's keyboard, with a photograph of each
- [x] The pane under the pointer has the line, focused or not
      - `url.script` (`url-panes.expected.png`)
- [x] An address under the search box is not pointed at; when the box
      moves to the last row for a hit, it is again
      - `url.script`; `test_render.c` (`check_search_covers`)
- [ ] Nothing opens an address, and nothing copies it
- [ ] `www.example.com` and other addresses without a scheme,
      `mailto:`, and file names are not addresses
- [ ] Links a program names itself (OSC 8) are not known
- [x] On the alternate screen as on the shell's: in less, which lets a
      long line run over the right edge, an address across it is one
      address
      - `url-alt.script`
- [ ] An address a program broke into rows itself is not one address:
      a long line in vim, a table cell. Its first row is underlined
      alone when it still looks like an address
      - `url-alt.script`: vim, where the first row gives
        `https://example.net/a/long/path/that/runs/over/` and the second
        nothing
- [ ] An address in a kept line that is wider than the window is
      underlined as far as the window shows it, and that is all of it
      that is found
      - `test_url.c` (`test_kept`)
- [ ] An address of more than 2048 characters is not found
      - `test_url.c` (`test_long`): 2047 and 2048 are, 2049 is not
- [ ] An address a program underlined itself looks the same with the
      pointer over it
- [ ] An address with characters outside ASCII in it ends at the first
      of them: a wide character, and a letter with a combining mark on
      it, which is not the letter
      - `test_url.c` (`test_characters`); `characters-split.script`: the
        pointer on `http://a.ex/日本` and on `http://b.ex/café`
- [ ] Never tried with a window manager, or with a mouse in a hand: the
      display's pointer is moved by `xdotool`, which puts it in one
      place after another without the way between

- [ ] Focus in and out reporting (mode 1004). vim asks for it when it
      starts
- [ ] Keys that have no code of their own with a modifier, such as
      Ctrl+Shift with a letter or Ctrl+Enter, sent so that a program can
      tell them apart (xterm's modifyOtherKeys, `ESC [ > 4 ; 2 m`). vim
      asks for it when it starts. Skipped: such keys send what they sent
      before
- [ ] Choice of which Alt key is Meta
- [ ] Ctrl combinations on non-Latin keyboard layouts: not checked yet; the
      key's position should decide, not the letter printed on it
- [ ] Keys that SDL has no name for, such as Linefeed, never reach miniterm

## 8. Tabs and panes

The proofs are `tabs.script` and `many-tabs.script`, whose keys and clicks
are put into miniterm's event queue and which read the tab in front from
miniterm's memory; the helper `tests/e2e/real-tabs.sh`, which presses the
display's keys, clicks with its mouse and photographs the window; and
`test_render.c` for the bar's pixels. The scripts are run with
`SHELL=/bin/sh`, so a new tab runs `sh`.

- [x] Ctrl+Shift+T opens the user's shell in a new tab, at the end of the
      bar and in front. The key is the terminal's own and is not sent to
      the program
      - `tabs.script`: the new tab has an empty screen and a prompt, and
        what is typed goes to its shell; `real-tabs.sh`: the key pressed
        on the display's keyboard, and two shells with different process
        numbers answer afterwards
- [x] Several shells in one window, each with its own screen, scrollback,
      selection and title
      - `tabs.script`: `tabs-second`, `tabs-first.expected` (two screens);
        `tabs-counted`, `tabs-second-scrollback.expected` against
        `tabs-untouched` and `tabs-first-scrollback.expected`, which is
        empty; a word selected in one tab is selected when the tab comes
        back and not in the other (`tabs-selected`, `-not-selected`,
        `-still-selected.expected`); the window's title is that of the
        tab in front
- [x] A tab bar on top while there is more than one tab: one cell high,
      the tabs sharing its width, the one in front in the screen's
      colours and the others grey. With one tab there is no bar and
      nothing looks different from before
      - `tabs.script`: the pictures `tabs-one`, `tabs-two`, `tabs-named`,
        `tabs-late`, `tabs-three` and `tabs-closed.expected.png`;
        `many-tabs.expected.png`: 32 tabs; `test_render.c`: which pixels
        the bar, each tab, its name and the line between two tabs take,
        at scale 1 and 2, and that the grid and the scrollbar start
        below it; `real-tabs.sh`: the window on the display is the saved
        picture
- [x] The bar takes the top row of cells: the window keeps its size, every
      tab has a row less while the bar is there, and the shells are told
      both times. The mouse finds the cells where they now are
      - `tabs.script`: `stty size` says 10 40 with one tab, 9 40 in both
        tabs with two, and 10 40 when one is left; `many-tabs.script`:
        the window made smaller with two tabs, and both say 7 100;
        `real-tabs.sh`: a double click with the display's mouse on a
        word under the bar selects that word; `test_render.c`
- [x] A tab is called what its program called the window, and until then
      by the command it runs. A name too long for its tab is cut
      - `tabs.script`: both tabs are `sh`, then `one` and `two`
        (`tabs-named.expected.png`); `test_render.c`: a name of 64
        letters stops half a cell before its tab ends, and a character
        the font lacks is the stand-in box
- [x] A name in the tab bar is drawn as the screen draws text: a wide
      character takes the room of two cells, a combining mark is drawn
      on the letter before it, and a wide character that does not fit
      whole ends the name
      - `test_render.c` (`check_characters`); `characters-split.script`:
        a tab called `日本 café tab` (`characters-split-near.expected.png`)
- [x] Ctrl+Tab goes to the next tab and Ctrl+Shift+Tab to the one before,
      round at the ends; a click on a tab brings it to the front. With
      one tab the two keys are Tab and Shift+Tab, as they were
      - `tabs.script`: both keys with two and with three tabs, clicks,
        and Ctrl+Tab typing a tab with one tab (`tabs-one.expected`);
        `many-tabs.script`: from the 32nd round to the first and back;
        `real-tabs.sh`: the keys and the clicks for real
- [x] What a program does while its tab is not in front is not lost, and
      a new name shows in the bar at once
      - `tabs.script`: thirty lines and the name `counted` arrive in the
        second tab with the first in front (`tabs-late.expected.png`,
        `tabs-counted.expected`)
- [x] A tab goes when its shell exits, in front or not; the tab to its
      right comes to the front, or the one to its left. With one tab left
      the bar goes and the shell has its row back. When the last shell
      exits, the window closes
      - `tabs.script`: the shell of the middle one of three tabs exits,
        and one in a tab that is not in front; `many-tabs.script`: 31
        shells exit one after the other; `tabs-closed.expected.png`
- [x] A shell that exits and leaves a program behind on its terminal:
      the tab still goes, though the terminal does not close. (The word
      that a child has exited is one for all tabs, and every tab's shell
      is asked when it comes.)
      - `tabs.script`: `fixtures/tab-hold.sh` is left behind by a shell
        whose tab is not in front
- [x] Closing the window ends the shells of all tabs
      - `real-tabs.sh`: two tabs, a WM_DELETE_WINDOW message, and neither
        shell is left
- [x] When the shell for a new tab cannot be run, miniterm says so on
      standard error and the window stays as it was, without a bar
      - `real-tabs.sh`, with `SHELL=/no/such/shell`
- [x] The shell of a new tab gets its terminal and none of miniterm's
      other descriptors, although miniterm has a window and threads by
      then; and it gets `TERM` and the rest of the environment as the
      first shell does
      - `real-tabs.sh`: the new shell lists what it has open; every
        script that runs a command in a second tab relies on `TERM`
- [ ] The same on a desktop, where SDL may have more open (an input
      method, a sound server): not known. On this machine nothing of
      SDL's or Xlib's reaches the shell
- [x] 32 tabs at most; Ctrl+Shift+T does nothing after that
      - `many-tabs.script`
- [ ] A key to close a tab. A tab closes when its shell exits (Ctrl+D,
      `exit`)
- [ ] Moving a tab along the bar, by key or by dragging it
- [ ] New tab starts in the directory of the current one. It starts in
      the one miniterm was started in
- [ ] A new tab always runs the user's shell, never the `-e` command,
      and there is no way to say what it should run
- [ ] The names in the bar: a name that is cut has no mark to say so,
      and it is its end that is cut, which for `user@host: folder` in a
      narrow tab is the folder. Seen with three tabs in a window of 80
      columns, each in another folder of the same checkout: all three
      read `mae@quartz: /home/mae/wor`, the 25 characters a tab has room
      for, and cannot be told apart. A tab that is not in front does not
      show that something happened in it; the tabs are not numbered
- [ ] Going to a tab by its number (Alt+1 and so on), the wheel over the
      bar, a click with the middle button to close: nothing
- [ ] Ctrl+PageUp and Ctrl+PageDown, which change tabs in several other
      terminals, go to the program here, as before
- [ ] `-g 80x24` is 23 rows once there is a second tab. The window does
      not grow to make room for the bar
- [ ] The bar under a real window manager, and a window that is resized
      by its edge with tabs open: never seen

Panes. The proofs are `split.script`, which like the tab scripts works
through miniterm's event queue and reads the focused pane from miniterm's
memory; the helper `tests/e2e/real-split.sh`, which presses the display's
keys, works its mouse and photographs the window; and `test_render.c`
(`check_views`) for the pixels. A new pane runs `sh` there as a new tab
does.

- [x] Ctrl+Shift+E splits the tab in front into two panes side by side:
      the user's shell in a new pane to the right of the one that was
      there, with the focus. The key is the terminal's own and is not
      sent to the program
      - `split.script`: the new pane has an empty screen and a prompt,
        and what is typed goes to its shell (`split-right.expected`);
        `real-split.sh`: the key pressed on the display's keyboard, and
        two shells with different process numbers answer afterwards
- [x] The panes share the window's width equally. Each has its own grid,
      the border around it and its own scrollbar on its right, and its
      shell is told its size: when the tab is split, when the window is
      resized, when the tab bar comes or goes, and when the other pane
      goes
      - `split.script`: `stty size` says 10 60 before the split and
        10 29 in both panes after it, 6 20 in both in a smaller window,
        9 29 in both under a tab bar, and 10 59 in the one that is left
        at the end; `test_render.c`: which pixel columns each of two
        views has, also when the width is odd, that the cells and the
        scrollbar of each are inside them, and that drawing one view
        leaves the other's pixels alone
- [x] Each pane has its own screen, scrollback, view into it, selection
      and title
      - `split.script`: `split-counted` and
        `split-right-scrollback.expected` against `split-untouched` and
        `split-left-scrollback.expected`, which is empty; one pane
        scrolled back six lines and the other none
        (`split-scrolled.expected.png`); a word selected in one pane is
        selected when the focus comes back and not in the other
        (`split-selected`, `-not-selected`, `-still-selected.expected`)
- [x] The keyboard goes to the focused pane, and the other pane shows
      that it is not the one: its cursor is a hollow box, whatever shape
      the program asked for, and does not blink, and the thumb of its
      scrollbar is darker
      - `split-two.expected.png` (the left pane focused) and
        `split-right.expected.png` (the right one); `test_render.c`:
        the box is a line one font pixel wide round the cell with the
        character inside it, a hidden cursor stays hidden, only the
        focused view's cursor goes dark when it blinks, and when the
        focus changes the two cursors and thumbs are drawn again and
        nothing else; `real-split.sh`: the window on the display is the
        saved picture
- [x] On a wide character the hollow box is one box round both its
      cells, on whichever of the two the cursor is
      - `test_render.c` (`check_characters`): no line where the two cells
        meet; `characters-split-far.expected.png`, beside
        `characters-split-near.expected.png` with the same pane focused
- [x] Frames in a pane: box drawing joins from cell to cell in a pane
      as in a window that is not split
      - `characters-split.script`: three rows of `fixtures/boxes.txt` in
        a pane of 40 columns (`characters-split-right.expected` and the
        pictures)
- [x] Alt+Left and Alt+Right give the focus to the pane on that side,
      and do nothing when there is none. A click in a pane gives it the
      focus too, and then does there what a click does. In a tab that is
      not split the two keys go to the program, as before
      - `split.script`: both keys, both at the end of the row, where
        they are not sent to the shell either; `cat -v` shows what they
        send before the split (`split-one.expected`); `pane-click`;
        `real-split.sh`: the keys and a click for real
- [x] The mouse wheel is for the pane under the pointer, focused or not,
      and does not move the focus
      - `real-split.sh`: the wheel turned over the right pane with the
        left one focused; what is typed next goes to the left pane,
        which has not scrolled, and the right one is three lines back
- [x] The mouse finds a pane's cells where they are drawn
      - `real-split.sh`: a double click with the display's mouse on a
        number in the right pane selects that number
- [x] The window and the tab are called what the program in the focused
      pane called the window
      - `split.script`: `right`, `left` and back, in the window's title
        and in the tab's name
- [x] What a program does in a pane that is not focused is shown as it
      happens and is not lost
      - `split.script`: thirty lines and a title arrive in the right
        pane with the left one focused (`split-counted.expected`; the
        right half of `split-scrolled.expected.png`)
- [x] A pane goes when its shell exits, focused or not. The pane that
      stays has the focus and the whole width again, and nothing shows
      that the tab was split. A tab's last pane takes the tab with it,
      and the last pane of all the window
      - `split.script`: a shell exits in the pane that is not focused,
        leaving a program behind on its terminal
        (`split-stays.expected`); the shell of a tab's only pane, beside
        a tab that is split; and the shell of the focused pane
        (`split-closed.expected.png`)
- [x] Tabs and panes together: a new tab is one pane, a tab that is
      split is still split when it comes back to the front, and each tab
      remembers which of its panes is focused
      - `split.script`; `split-tabs.expected.png`
- [x] Closing the window ends the shells of both panes
      - `real-split.sh`: a split tab, a WM_DELETE_WINDOW message, and
        neither shell is left
- [x] When the shell for a new pane cannot be run, miniterm says so on
      standard error and the window stays as it was
      - `real-split.sh`, with `SHELL=/no/such/shell`
- [x] The shell of a new pane gets its terminal and none of miniterm's
      other descriptors
      - `real-split.sh`: the new shell lists what it has open
- [x] Two panes in a tab at most; Ctrl+Shift+E does nothing in a tab
      that is split
      - `split.script`
- [ ] More than two panes in a tab, and panes one above the other
- [ ] A key to close a pane. A pane closes when its shell exits
- [ ] Panes of unequal width: a divider to drag, a key to make one wider.
      Swapping the two; one pane filling the tab for a while
- [ ] A new pane starts in the folder miniterm was started in and always
      runs the user's shell, like a new tab
- [ ] Alt+Left and Alt+Right do not reach the program in a tab that is
      split
- [ ] Only a scrollbar is between the panes: the left pane's own, six
      pixels wide. There is no line or gap that belongs to neither, and
      the right pane's text begins two pixels from it. The text of the
      pane that is not focused is not dimmed, and the tab bar does not
      show that a tab is split
- [ ] `-g 80x24` is two panes of 39 columns once split: each pane needs
      its own border and scrollbar, and the window does not grow
- [ ] Splitting a tab cuts what is on its screen (see "Known breakage"
      at the top). The pane becomes half as wide, and lines are not
      wrapped anew when the width changes (section 5): what a row of the
      screen had beyond the new width is gone, a `cd src` after a long
      prompt for one, and does not come back when the pane is wide
      again. Lines kept in the scrollback are shown whole again
- [ ] A split under a real window manager, and a window dragged narrower
      than two panes need: never seen. The smallest window miniterm asks
      for is two columns wide, which is a pane of one column each with
      part of it cut off

## 9. Look and behaviour

- [x] The cursor's shape, as a program asks for it (DECSCUSR,
      `ESC [ n SP q`): a block (n 1 or 2), an underline (3 or 4) or a bar
      (5 or 6). The underline is the last two rows of the cell, the bar
      its first two columns, both in the text colour. So vim can have a
      bar while inserting (`let &t_SI = "\e[6 q"`). The shape is the
      terminal's: it goes along from one screen to the other, and stays
      when the program that set it quits
      - `cursor-shape.script`: pictures of the three in bash, and of
        vim's bar while inserting and underline while replacing
        (`cursor-shape-bar`, `-underline`, `-block`, `-vim-insert`,
        `-vim-replace.expected.png`); `test_render.c`: which pixels each
        shape fills; `test_term.c`: every number, numbers that mean
        nothing, the two screens, a full reset; `real-cursor.sh`: the
        window on the display shows the picture with the bar
- [x] A cursor that blinks, when the program asks for one (n 1, 3 or 5):
      shown for 600 ms and gone for 300, and shown from the start again
      whenever a key is typed or the program writes something. Only then
      does miniterm wake up without anything having happened
      - `real-cursor.sh`: photographs of the window show the cursor there,
        gone, there and gone again; `cursor-shape.script` waits for the
        same four in miniterm's own account of it, and for the cursor to
        show when a letter is typed; `test_render.c`: the times, that a
        dark cursor is not drawn, and that only its row is drawn again
- [x] `ESC [ 0 SP q`, or with no number, gives the cursor miniterm starts
      with: a block that does not blink. A full reset does too
      - `cursor-shape.script`, `test_term.c`
- [ ] Where this may differ from xterm, from memory: there 0 may mean a
      block that blinks; the times of the blinking (600 and 300 ms are
      xterm's, if remembered rightly); whether typing makes the cursor
      show
- [ ] The other code for blinking, mode 12 (`ESC [ ? 12 h`), is skipped.
      vim sends it when it starts, so acting on it would make vim's
      cursor blink for everyone who has not asked for that
- [ ] A hollow cursor when the window is not the one typed in. (A pane
      that is not focused has one: section 8)
- [ ] The cursor's colour (OSC 12): it is the text colour of its cell
- [ ] Bell: visible flash or window urgency hint
- [ ] Colour scheme and settings in a config file
- [ ] Choosing the scale from the display's size
- [ ] Window snaps to whole character cells

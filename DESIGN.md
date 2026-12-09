# miniterm design

A native xterm-style terminal emulator in C. SDL2 opens the window, delivers
keys and puts pixels on screen; zlib compresses screenshots. Everything else
is written here: the pseudo-terminal handling, the escape code parser, the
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

## Code layout

| File | What it does | Depends on |
|---|---|---|
| `src/main.c` | Command line options, choosing the shell | app |
| `src/app.c` | Window, event loop, glue between all the parts | SDL, everything below |
| `src/script.c` | Script mode: keys from a file, saving the screen | app |
| `src/input.c` | Key press to bytes for the shell | SDL key names only |
| `src/pty.c` | Start the shell on a pseudo-terminal, read, write, resize, notice exit | libc |
| `src/term.c` | Meaning of control characters and escape sequences | parser, screen |
| `src/parser.c` | Where each character and escape sequence starts and ends; UTF-8 | nothing |
| `src/screen.c` | Grid of cells, cursor, wrapping, scrolling, resizing | nothing |
| `src/render.c` | Grid to pixels in a plain memory buffer | font |
| `src/font.c` | The 8x16 font, drawn as text pictures in the source | nothing |
| `src/png.c` | Pixel buffer to PNG file | zlib |

SDL is called from `app.c` only; `main.c`, `script.c` and `input.c` just use
its type and key names. The rest can be built and tested without a display,
which is what the unit tests do.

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
shell has no more, and tells the helper to wait again.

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

**The scroll region belongs to the screen, and three things follow xterm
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

**One saved cursor.** DECSC/DECRC and SCOSC/SCORC share it. It holds the
position, whether a wrap was owed, and the colours and attributes in force;
restoring when nothing was saved goes to the top left corner, and on a
screen that has shrunk since, to the nearest place that still exists.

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
- There is one font, so the attributes are made from it. Bold draws every
  pixel twice, the second time one to the right. Italic pushes the top of
  the glyph one pixel right and its foot one left. Dim is the text colour
  half way to the background. Underline is a line two rows under the feet
  of the letters. Bold does not switch to the bright colours, as xterm does
  by default for the first eight.
- The cursor is the cell with its two colours swapped, after reverse has
  had its say.

**REP repeats only what was printed last, and writes the copies like
typed characters.** After a control character or any other sequence there
is nothing to repeat, which is the reading of the standard that cannot
surprise: the terminal description sends the character and REP right after
it. The copies take the style in force and wrap at the right edge. tmux
repeats ASCII characters only and stops at the end of the line; xterm is the
model here, from memory, with none on this machine to check.

**Two questions are answered so far: the default text and background
colour** (OSC 10 ; ? and OSC 11 ; ?). The answer has xterm's form, `rgb:`
with four hex digits per colour, and ends the way the question ended, BEL
or ST. `term.c` is told the two colours by the app, which has them from the
renderer. vim asks for the background at start; without an answer it
assumes a white one and picks colours that are hard to read on ours.

**`TERM` is `xterm-256color`, ahead of the implementation.** Programs ask
`TERM` what the terminal can do. bash will only wrap a long input line, and
edit it across the wrap, on a terminal that can move the cursor up; with
`TERM=dumb` it slides the line sideways instead. So `TERM` already names the
terminal miniterm is becoming. The price, until the remaining sequences are
implemented: full-screen programs (vim, less, top) believe they are in an
xterm and use what is not there yet. They draw correctly while they run now,
but without the alternate screen what they drew stays in the window when
they quit, where under `dumb` they held back.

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

**The shell is started before the window system.** At that point the process
has no threads and no display connection for the child to inherit. A command
that cannot be started (`-e nosuchcommand`) is reported there and then: the
child sends the reason back through a pipe that closes by itself when the
command does start, so no window ever opens for it. Exit is
noticed two ways: the pseudo-terminal closing, and SIGCHLD (through a pipe),
which also covers a shell that exits while a background job keeps the
terminal open.

**Left Alt is Meta** and sends ESC before the key. Right Alt is left alone
because it is AltGr on many keyboard layouts.

**One key press sends one thing.** A key arrives twice: as a key press, and
as the text it types. Control characters, Enter, arrows and the like are sent
from the key press, ordinary text from the text. For some keys both would
fire: Ctrl+? is DEL as a key press and still brings the text `?`. So text
that follows a key press which was already sent is dropped.

**The font is a picture in the source.** `src/font.c` holds 95 ASCII glyphs
and a stand-in box, each 8x16, drawn with `#` and `.` and decoded at start.
`--scale N` draws every font pixel N times as large.

## Script mode

`miniterm --script FILE` runs without a person. The script types text and
presses keys by putting SDL events on the same queue a real keyboard uses,
waits for text to appear on the screen, resizes the window, and saves the
screen as text, as a list of the colours and attributes of its cells, or as
PNG. Every wait has a time limit, and the program exits
when the script ends. The commands are listed in `src/script.h`.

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
  lands in the middle of the output of the one before.
- Where a program gives no sign on its own, make it give one.
  `syntax-vim.script` has to know that vim has read the terminal's answer
  about its background colour, so it puts vim's `background` option in a
  status line and waits for `background=dark` to show there.
- vim puts the cursor back into the file after everything else, so a
  script that saves a picture waits for the cursor to be there.

`tools/headless` runs any command on a virtual display (`xvfb-run`) with a
time limit and returns only when the display server is gone. The command
gets an empty home folder inside `scratch/`, so test runs never read or
write the real one.

## Tests

- `make test`: unit tests for the parser, screen, terminal, font, renderer,
  PNG writer, key mapping and pseudo-terminal, then `tests/cli.sh`, which
  makes mistakes on the command line and checks the message and exit status
  of each. No display needed.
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
- `make e2e`: scripts in `tests/e2e/` drive the real program in a real
  window on a virtual display; the saved screen text must match the
  `.expected` files next to each script. The `stress-*` scripts send a
  binary file and random bytes to the screen, resize the window to almost
  nothing while output pours, and type faster than the shell reads; after
  each, a command at the prompt has to work.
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
    `.expected.png` next to it pixel for pixel. Those pictures are the only
    ones kept in the repository; they were looked at when they were made.
  - `vim.script` and `less.script` run the real programs: opening and
    deleting lines, scrolling both ways, two windows in vim.
    `syntax-vim.script` turns vim's syntax colours on and checks that vim
    found out the background is dark, by the colours of every cell and by
    the picture.
  - `colour-query.script`: a shell script asks the terminal for its default
    colours and prints what came back.
- After the scripts, `make e2e` runs checks that need more than a script
  can do. Each is a helper in `tests/e2e/`:
  - the window closes when the program in it ends;
  - `ctrl-d.sh`: it closes when Ctrl+D is pressed, as a real key press;
  - `wm-delete.sh`: miniterm shuts down cleanly when
    `tools/send-wm-delete.c` sends its window a WM_DELETE_WINDOW message;
  - `default-shell.sh`: without `-e`, the program named by `SHELL` runs;
  - `window-picture.sh`: a photograph of the window (`xwd`) equals the
    picture miniterm saved, pixel for pixel, at scale 1 and with `--scale 2`.
    Everything else reads the screen from miniterm's memory; this is the one
    test that looks at the display;
  - `outside-resize.sh`: `xdotool` changes the window's size from outside
    and the shell sees the new size;
  - `script-waits.sh`: a script whose `expect` cannot come true fails when
    its time is over, with a message that names the text, and at once when
    the shell exits; text that comes late but in time is waited for;
  - `real-keys.sh`: `xdotool` presses the editing keys, Alt combinations and
    the rarer Ctrl combinations on the display's keyboard, and `cat -v` in
    the window writes down what arrived. Script keys skip the X server and
    SDL's own key handling; these do not.
- `make check`: both.
- `make check-asan`: the same again with a second build in `build/asan`,
  compiled with the address and undefined behaviour sanitizers.
- `tests/e2e/tmux-reference.sh NAME...`: a second opinion, run by hand. It
  replays a script's key presses into the same shell inside tmux, which has a
  terminal emulator of its own, and compares tmux's screen and cursor with
  ours at every step. Only the text is compared, not the colours. For the
  `codes-*`, `vim` and `less` scripts tmux shows the same 55 screens except
  eight: it does not implement HPR and VPR (xterm does); it leaves the
  cursor's column alone after IL and DL (see above), which makes four; and
  its REP does not repeat an accented letter and does not go on past the
  end of the line.

Not tested: anything a window manager does. There is none on the development
machine, so windows on the virtual display have no frame: no close button to
click and no edge to drag. The WM_DELETE_WINDOW and outside-resize checks
cover miniterm's reaction to what a window manager would send, not the
window manager's side of it.

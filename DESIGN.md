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
the pixels to the window. Keys go the other way as bytes.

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
the screen as text. `term.c` is where sequences are given their meaning.
Today it acts on BS, HT, LF, VT, FF and CR, and on the control sequences a
shell's line editor uses: cursor movement (CUU, CUD, CUF, CUB, CUP, HVP),
erasing (ED, EL) and inserting and deleting characters (ICH, DCH).

**`TERM` is `xterm-256color`, ahead of the implementation.** Programs ask
`TERM` what the terminal can do. bash will only wrap a long input line, and
edit it across the wrap, on a terminal that can move the cursor up; with
`TERM=dumb` it slides the line sideways instead. So `TERM` already names the
terminal miniterm is becoming. The price, until the remaining sequences are
implemented: full-screen programs (vim, less, top) believe they are in an
xterm, start, and then draw wrongly, where under `dumb` they held back.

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
screen as text or PNG. Every wait has a time limit, and the program exits
when the script ends. The commands are listed in `src/script.h`.

`tools/headless` runs any command on a virtual display (`xvfb-run`) with a
time limit and returns only when the display server is gone. The command
gets an empty home folder inside `scratch/`, so test runs never read or
write the real one.

## Tests

- `make test`: unit tests for the parser, screen, terminal, font, renderer,
  PNG writer, key mapping and pseudo-terminal, then `tests/cli.sh`, which
  makes mistakes on the command line and checks the message and exit status
  of each. No display needed.
- `make e2e`: scripts in `tests/e2e/` drive the real program in a real
  window on a virtual display; the saved screen text must match the
  `.expected` files next to each script. The `stress-*` scripts send a
  binary file and random bytes to the screen, resize the window to almost
  nothing while output pours, and type faster than the shell reads; after
  each, a command at the prompt has to work.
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
  ours at every step.

Not tested: anything a window manager does. There is none on the development
machine, so windows on the virtual display have no frame: no close button to
click and no edge to drag. The WM_DELETE_WINDOW and outside-resize checks
cover miniterm's reaction to what a window manager would send, not the
window manager's side of it.

# miniterm

A terminal emulator, built from scratch in C. `DESIGN.md` explains how it is
put together, `FEATURES.md` lists what works and what is planned.

    make                 # builds build/miniterm
    ./build/miniterm     # opens a window running your shell

    ./build/miniterm -g 100x30 --scale 2       # bigger grid, font twice as large
    ./build/miniterm -e bash --norc            # run a command instead of the shell

The last 10000 lines that scroll off the top are kept. Shift+PageUp and
Shift+PageDown move through them a page at a time, the mouse wheel three
lines at a time. New output does not move a view that is scrolled back;
typing returns it to the bottom. The scrollbar at the right edge shows
where the view is and how much is kept: the thumb's height is the window's
share of all lines, its place is the view's. Drag the thumb, or click above
or below it to move a page. It stands beside the columns, not on one: with
`-g 80x24` the shell has 80.

Dragging with the left mouse button selects text by characters; a double
click selects a word, a triple click a line, and dragging on from either
selects by words or lines. To select more than the window shows, turn the
wheel while the button is down. Shift and a click carry the selection on
to the clicked place. As in xterm, what is selected is in the X primary
selection, which the middle button pastes, and the clipboard is left
alone: Ctrl+Shift+C copies the selection to the clipboard, and
Shift+Insert and Ctrl+Shift+V paste it. Pasted text is sent as bracketed
paste when the program in the window has asked for that.

A program that asks for the mouse gets it: in vim with `set mouse=a` a
click puts the cursor there, a drag selects in vim and the wheel scrolls
the file. Hold Shift to select and paste with the mouse as usual while
such a program runs. In a program that fills the window and has not asked
for the mouse, such as less, the wheel scrolls three lines a notch: it is
sent as arrow keys.

The cursor is a block that does not blink until a program asks for
something else: `printf '\033[6 q'` makes it a bar, 4 an underline, 2 a
block again, and 5, 3 and 1 the same three blinking. In vim,
`let &t_SI = "\e[6 q"` and `let &t_EI = "\e[2 q"` give a bar while
inserting.

Programs that fill the window, such as vim and less, get a screen of their
own, the alternate screen. While one runs, the shell's screen and its
scrollback are put aside; when it quits they are back as they were, and
nothing the program showed is in the scrollback. top does not ask for that
screen, in any terminal: it draws over the shell's screen, leaves its last
picture there and pushes one line of it into the scrollback when it quits.
`tput smcup; top; tput rmcup` gives it the alternate screen.

Text is UTF-8 both ways. The built-in font has ASCII and Latin-1, so
accented letters of western European languages show, and the box drawing
and block characters, whose lines join from cell to cell: tmux's pane
borders and the frames of dialogs are unbroken lines. Chinese, Japanese
and Korean characters and emoji take two cells, as the shell expects, so
the cursor and the text after them are in the right place; there are no
glyphs for them, and each is drawn as a hollow box two cells wide. Any
other character takes its cell and is drawn as a hollow box. A
combining accent stays on the letter before it, in the same cell, and is
copied with it; the accents and other marks of the Latin alphabet are
drawn, two to a letter at most. Bytes that are not UTF-8 show
as a question mark in a diamond, one for a character that was cut short,
and what follows them is not touched. A program whose language settings
do not say UTF-8 draws its frames another way, which is not supported
yet, and they show as letters; `LANG=C.UTF-8`, or `tmux -u`, helps.

Ctrl+Shift+T opens your shell in a new tab. While there is more than one
tab, a tab bar is at the top of the window, one row high, and the shells
have a row less. Click a tab, or press Ctrl+Tab and Ctrl+Shift+Tab, to go
from one to another. A tab is called what its program calls the window,
or else by its command, and it closes when its shell exits.

Ctrl+Shift+E splits the tab into two panes side by side, with your shell
in the new one on the right. Each pane has its own scrollbar. What you
type goes to the focused pane; the other one's cursor is a hollow box.
Click a pane, or press Alt+Left and Alt+Right, to give it the focus. The
wheel scrolls the pane the pointer is over. A pane closes when its shell
exits, and the other has the tab to itself again.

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

A web address is underlined while the pointer is over it: one that begins
with `http://`, `https://`, `ftp://` or `file://`, as far as it goes,
across the right edge too. Nothing opens yet. Where a program has asked
for the mouse, hold Shift.

The window is called what the program in it says (the title codes, OSC 0
and OSC 2): with bash's usual prompt that is `user@host: folder`. It is
called `miniterm` until a program names it. Try
`printf '\033]0;hello\007'; sleep 3`.

The arrow keys, Home and End are sent in the form a program asks for. The
keypad follows Num Lock: with it on it types its digits, with it off its
keys are Home, End, the arrows, Page Up, Page Down, Insert and Delete.
F1 to F12 send xterm's codes, also with Shift, Ctrl and left Alt held, and
so do the arrow and editing keys with those three: Ctrl+Left moves by a
word in bash. Shift+PageUp, Shift+PageDown and Shift+Insert are kept for
scrolling and pasting.

Without a screen:

    make demo            # scripted ls and echo; saves scratch/demo.txt and .png
    make test            # unit tests and command line mistakes
    make e2e             # the real window on a virtual display, driven by scripts
    make check           # both
    make check-asan      # both again, built with the sanitizers (build/asan)

    KEEP=1 tests/e2e/run.sh basics     # one script; keep its dumps in scratch/e2e/
    tools/headless build/miniterm --script examples/demo.script

Everything started through `tools/headless` gets an empty home folder inside
`scratch/` instead of yours.

miniterm exits with status 0 when the shell exits or the window is closed, 1
when something fails (a command that cannot be run, no display to open the
window on, a script that fails) and 2 for a mistake in the options. Mistakes
are reported before a window opens.

The script commands are listed in `src/script.h`.

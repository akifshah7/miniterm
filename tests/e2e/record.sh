#!/bin/sh
# Run on a virtual display (tools/headless). --record writes down what the
# terminal of the window's first pane is given, and --replay runs that
# file through a terminal again with no window, and prints the screen it
# ends with. Each recording here is made by a script in a real window
# that saves its screen as its last step; then, with no display to open a
# window on, the replay must print that same screen:
#   - a session in vim from its start to its end, in a shell: the window
#     made smaller while vim is in it, and afterwards a title that never
#     ends, which the terminal gives up when a second has passed. Both
#     are records of their own in the file. Stopped with --until a
#     millisecond before the window was made smaller, the replay prints
#     the screen vim had then, which the script saved at that moment.
#     Stopped with --bytes, it prints a screen the window never showed:
#     vim's first message half drawn, found by going on a byte at a time
#     until the message is there as far as its fifteenth character;
#   - a recording that ends while vim is showing, in a pane that was
#     halved by a second pane and lost a row to the tab bar. What the
#     shells of the second pane and the second tab printed is not in the
#     file, and the file is not open in them;
#   - with no script: what a command prints as it exits is in the file,
#     and --bytes stops in the middle of its last line.
build=${BUILD:-build}
fixtures=tests/e2e/fixtures
mkdir -p scratch/e2e
got=scratch/e2e/record
rm -f "$got"-*
result=0

wrong() {
    echo "$1"
    result=1
}

# replay NAME: replays $got-NAME.session where there is no display.
replay() {
    env -u DISPLAY -u WAYLAND_DISPLAY "$build"/miniterm --replay "$got-$1.session" \
        >"$got-$1-replayed.txt" 2>"$got-$1-replay.log"
    status=$?
    if [ "$status" -ne 0 ] || [ -s "$got-$1-replay.log" ]; then
        wrong "$1: the replay exited with status $status and said:"
        sed 's/^/    | /' "$got-$1-replay.log"
    fi
}

# session NAME GRID: runs fixtures/record-NAME.script in a window of that
# size while recording, and compares the replay with the screen it saved.
session() {
    if ! PS1='$ ' SHELL=/bin/sh "$build"/miniterm -g "$2" --record "$got-$1.session" \
        --script "$fixtures/record-$1.script" -e sh; then
        wrong "$1: the script did not run to its end"
        return
    fi
    diff -u "tests/e2e/record-$1.expected" "$got-$1.txt" ||
        wrong "$1: the window did not end with the screen it should"
    replay "$1"
    diff -u "$got-$1.txt" "$got-$1-replayed.txt" ||
        wrong "$1: the replay did not print the screen the window ended with"
}

# has NAME PATTERN WHAT: the recording has exactly one such line.
has() {
    [ "$(grep -a -c -x "$2" "$got-$1.session")" = 1 ] ||
        wrong "$1: the recording should have one record of $3"
}

session vim 60x12
has vim 'size 0 60 12' "the size the window began with"
has vim 'size [0-9]* 44 9' "the window made smaller"
has vim 'give-up [0-9]*' "the string given up"


# Part way: the script saved vim's screen and then did nothing for 300 ms
# before it made the window smaller.
at=$(grep -a -x 'size [0-9]* 44 9' "$got-vim.session" | cut -d' ' -f2)
at=$((${at:-1} - 1))
env -u DISPLAY -u WAYLAND_DISPLAY "$build"/miniterm --replay "$got-vim.session" \
    --until "$((at / 1000)).$(printf '%03d' $((at % 1000)))" \
    >"$got-vim-typed-replayed.txt" 2>"$got-vim-replay.log"
status=$?
if [ "$status" -ne 0 ] || [ -s "$got-vim-replay.log" ]; then
    wrong "vim: the replay that stops part way exited with status $status and said:"
    sed 's/^/    | /' "$got-vim-replay.log"
fi
diff -u tests/e2e/record-vim-typed.expected "$got-vim-typed.txt" ||
    wrong "vim: the window did not have the screen it should while vim was showing"
diff -u "$got-vim-typed.txt" "$got-vim-typed-replayed.txt" ||
    wrong "vim: stopped before the window was made smaller, the replay did not print the screen vim had then"

# Inside a record: vim clears its screen and writes the name of the file
# on the last row, all in one go. A byte at a time from where the shell
# has echoed the command (58 bytes: the prompt, the command, a new line),
# there has to be a count at which the row is the name's first fifteen
# characters and nothing else is on the screen.
half='"scratch/e2e/rec'
bytes=58
found=
while [ "$bytes" -lt 600 ] && [ -z "$found" ]; do
    bytes=$((bytes + 1))
    env -u DISPLAY -u WAYLAND_DISPLAY "$build"/miniterm --replay "$got-vim.session" \
        --bytes "$bytes" >"$got-vim-half-replayed.txt" 2>"$got-vim-replay.log" || break
    [ "$(sed -n 12p "$got-vim-half-replayed.txt")" != "$half" ] || found=yes
done
{
    printf '\n\n\n\n\n\n\n\n\n\n\n'
    printf '%s\n' "$half"
} >"$got-vim-half.txt"
if [ -z "$found" ] || [ -s "$got-vim-replay.log" ]; then
    wrong "vim: no number of bytes up to $bytes at which vim's first message is half drawn"
    sed 's/^/    | /' "$got-vim-replay.log"
elif ! diff -u "$got-vim-half.txt" "$got-vim-half-replayed.txt"; then
    wrong "vim: stopped after $bytes bytes, the screen is not vim's first message half drawn and nothing else"
fi

# More bytes than there are: the last screen, and a line that says so.
env -u DISPLAY -u WAYLAND_DISPLAY "$build"/miniterm --replay "$got-vim.session" \
    --bytes 100000000 >"$got-vim-all-replayed.txt" 2>"$got-vim-replay.log"
status=$?
if [ "$status" -ne 0 ] || ! grep -q -x \
    "miniterm: $got-vim.session has only [0-9]* bytes of output: this is its last screen" \
    "$got-vim-replay.log"; then
    wrong "vim: asked for more bytes than there are, the replay exited with status $status and said:"
    sed 's/^/    | /' "$got-vim-replay.log"
fi
diff -u "$got-vim.txt" "$got-vim-all-replayed.txt" ||
    wrong "vim: asked for more bytes than there are, the replay did not print the last screen"

session split 60x10
has split 'size [0-9]* 29 10' "the pane halved"
has split 'size [0-9]* 29 9' "the row lost to the tab bar"
if grep -a -q -e 'in the second pane' -e 'in the second tab' "$got-split.session"; then
    wrong "split: what another pane or tab printed is in the recording"
fi
if [ ! -s "$got-fds.txt" ] || grep -e 'session' "$got-fds.txt"; then
    wrong "split: the shell of the second pane has the recording open, or did not say"
fi

# The last of a command's output is read after it has exited.
if ! "$build"/miniterm -g 20x3 --record "$got-exit.session" \
    -e sh -c 'printf "one\ntwo\nlast words"'; then
    wrong "exit: miniterm did not end well when the command did"
fi
replay exit
printf 'one\ntwo\nlast words\n' >"$got-exit.txt"
diff -u "$got-exit.txt" "$got-exit-replayed.txt" ||
    wrong "exit: the replay did not print what the command wrote before it exited"
# Its last line half drawn, wherever the reads cut the output.
env -u DISPLAY -u WAYLAND_DISPLAY "$build"/miniterm --replay "$got-exit.session" --bytes 13 \
    >"$got-exit-half-replayed.txt" 2>"$got-exit-replay.log"
status=$?
if [ "$status" -ne 0 ] || [ -s "$got-exit-replay.log" ]; then
    wrong "exit: the replay that stops after 13 bytes exited with status $status and said:"
    sed 's/^/    | /' "$got-exit-replay.log"
fi
printf 'one\ntwo\nlas\n' >"$got-exit-half.txt"
diff -u "$got-exit-half.txt" "$got-exit-half-replayed.txt" ||
    wrong "exit: stopped after 13 bytes, the replay did not print the last line as far as its third letter"

[ "$result" -eq 0 ] || exit 1
rm -f "$got"-*

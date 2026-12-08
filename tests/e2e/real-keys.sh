#!/bin/sh
# Run on a virtual display (tools/headless). The scripts put their keys into
# miniterm's event queue; here keys are pressed on the display's keyboard
# with xdotool, so they come the whole way: X server, SDL, miniterm, shell.
# "cat -v" in the window writes what arrived to a file, which has to match
# tests/e2e/real-keys.expected.
mkdir -p scratch/e2e
got=scratch/e2e/real-keys.txt
rm -f "$got"

give_up() {
    echo "$1"
    kill "$miniterm" 2>/dev/null
    wait "$miniterm"
    exit 1
}

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 -e sh &
miniterm=$!

window=
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    window=$(xdotool search --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ] && break
    sleep 0.1
done
[ -n "$window" ] || give_up "the window never appeared"
xdotool mousemove --window "$window" 20 20
xdotool type --delay 5 "cat -v > $got"
xdotool key Return
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    [ -e "$got" ] && break
    sleep 0.1
done
[ -e "$got" ] || give_up "cat did not start"

press() {
    xdotool key --delay 20 "$@" Return
}
# Editing keys and arrows.
press Insert Next Prior Home End
press Up Down Right Left Delete
# Escape, and left Alt with printing keys.
press Escape alt+b alt+F alt+period
# Ctrl with Space, the symbols and the digits that stand in for them.
press ctrl+asciicircum ctrl+underscore ctrl+at ctrl+space
press ctrl+2 ctrl+3 ctrl+5 ctrl+6 ctrl+7
press ctrl+a ctrl+e ctrl+bracketleft ctrl+bracketright ctrl+slash
# Three ways to rub out the X: Backspace, Ctrl+?, Ctrl+8.
press a b X BackSpace c
press a b X ctrl+question c
press a b X ctrl+8 c
# Ctrl+D ends cat, and once more ends the shell.
xdotool key --delay 100 ctrl+d ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
if ! diff -u tests/e2e/real-keys.expected "$got"; then
    echo "the keys did not arrive as expected"
    result=1
else
    rm -f "$got"
fi
exit $result

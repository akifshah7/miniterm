#!/bin/sh
# Run on a virtual display (tools/headless). mouse-vim.script and
# mouse-reports.script put their mouse events into miniterm's event queue;
# here the display's mouse is moved and its buttons are pressed with
# xdotool, so everything comes the whole way: X server, SDL, miniterm, and
# the program in the window that asked for the mouse.
#   - in vim with "set mouse=a": a click puts the cursor on the cell, the
#     wheel scrolls the file, a drag starts Visual mode, and a drag with
#     Shift held selects in miniterm, which another program
#     (tools/x-selection.c) reads from the primary selection;
#   - then fixtures/mouse.sh asks for every movement and writes down what
#     it is sent: the pointer's way without a button, a click, a click
#     with Ctrl and one with Alt held, and the wheel. That has to match
#     tests/e2e/real-mouse.expected.
#   - in less, which does not ask for the mouse, the wheel scrolls the
#     file: on the alternate screen it is sent as arrow keys.
build=${BUILD:-build}
mkdir -p scratch/e2e
got=scratch/e2e/real-mouse
rm -f "$got"-* "$got".txt

PS1='$ ' "$build"/miniterm -g 80x24 --script tests/e2e/fixtures/real-mouse.script -e sh &
miniterm=$!
. tests/e2e/lib.sh

# The pointer goes to a cell, counted from 1: to its middle, or to its left
# or right edge. The grid starts 2 pixels in and a cell is 8 by 16.
at() { # ROW COL [left|right]
    case ${3:-middle} in
    left) x=$((2 + ($2 - 1) * 8)) ;;
    right) x=$((2 + $2 * 8 - 1)) ;;
    *) x=$((2 + ($2 - 1) * 8 + 4)) ;;
    esac
    echo mousemove --window "$window" "$x" $((2 + ($1 - 1) * 16 + 8))
}
saved() {
    wait_for test -s "$got-$1.txt" ||
        give_up "the script never saw what should have come of '$1'"
}

saved ready
find_window
xdotool $(at 5 10) click 1
saved clicked
xdotool click 5
saved wheel
xdotool $(at 3 6) mousedown 1 $(at 3 9) $(at 3 13) mouseup 1
saved visual

# Shift and a drag over the first row, which shows line 4 of the file
# since the wheel was turned: that selection is miniterm's.
xdotool keydown shift $(at 1 1 left) mousedown 1 $(at 1 6) $(at 1 13 right) mouseup 1 keyup shift
holds() {
    [ "$("$build"/x-selection get primary 2>/dev/null; echo .)" = "$1." ]
}
if ! wait_for holds "line number 4"; then
    echo "after the drag with Shift the primary selection is:"
    "$build"/x-selection get primary | sed 's/^/    | /'
    give_up "and not the first row of the window"
fi

# Out of vim, and a program that asks for every movement.
xdotool key Escape
xdotool type --delay 5 ":q!"
xdotool key Return
saved quit
xdotool type --delay 5 "sh tests/e2e/fixtures/mouse.sh 1003 1006 > $got.txt"
xdotool key Return
wait_for grep -q 'asked for' "$got.txt" || give_up "the program did not ask for the mouse"
xdotool $(at 2 3) $(at 2 4) $(at 3 4) click 1 key Return
xdotool keydown ctrl $(at 4 7) click 1 keyup ctrl key Return
xdotool keydown alt $(at 5 8) click 3 keyup alt key Return
xdotool $(at 6 9) click 4 click 5 click 2 key Return
xdotool key --delay 100 ctrl+d
wait_for grep -q 'stopped asking' "$got.txt" || give_up "the program did not stop"

# less does not ask for the mouse. On its screen the wheel is sent as
# arrow keys, which scroll it.
xdotool type --delay 5 "less tests/e2e/fixtures/sixty.txt"
xdotool key Return
saved less
xdotool click 5
saved less-down
xdotool click 4 click 4
saved less-up
xdotool key q
xdotool key --delay 100 ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
if ! diff -u tests/e2e/real-mouse.expected "$got.txt"; then
    echo "the program was not sent what was expected"
    result=1
else
    rm -f "$got".txt "$got"-*.txt
fi
exit $result

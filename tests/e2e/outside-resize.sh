#!/bin/sh
# Run on a virtual display (tools/headless). Another program (xdotool)
# changes the size of miniterm's window, the way a window manager does when
# an edge is dragged, and the shell is asked what size it sees. No script:
# the question is typed with real key presses.
#
# This is not a drag with the mouse: the virtual display has no window
# manager, so the window has no edge to take hold of.
mkdir -p scratch/e2e
answer=scratch/e2e/outside-resize.txt
rm -f "$answer"

PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 -e sh &
miniterm=$!
. tests/e2e/lib.sh

find_window

# size_after WIDTH HEIGHT: what stty says once the window has that many
# pixels. miniterm takes its events in the order they happened, so it has
# told the shell's terminal the new size before it passes the keys on.
size_after() {
    xdotool windowsize --sync "$window" "$1" "$2"
    rm -f "$answer"
    xdotool type --delay 5 "stty size > $answer"
    xdotool key Return
    wait_for test -s "$answer"
    cat "$answer" 2>/dev/null
}

result=0
# 60 columns by 15 rows of 8x16 cells, with 2 pixels around them and 6
# for the scrollbar beside them.
got=$(size_after 490 244)
if [ "$got" != "15 60" ]; then
    echo "after 490x244 pixels the shell saw '$got', not '15 60'"
    result=1
fi
# Smaller, and not a whole number of cells: part of a cell does not count.
got=$(size_after 335 109)
if [ "$got" != "6 40" ]; then
    echo "after 335x109 pixels the shell saw '$got', not '6 40'"
    result=1
fi
rm -f "$answer"

xdotool key ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
exit $result

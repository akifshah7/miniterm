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

give_up() {
    echo "$1"
    kill "$miniterm" 2>/dev/null
    wait "$miniterm"
    exit 1
}

PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 -e sh &
miniterm=$!

window=
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    window=$(xdotool search --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ] && break
    sleep 0.1
done
[ -n "$window" ] || give_up "the window never appeared"
xdotool mousemove --window "$window" 20 20

# size_after WIDTH HEIGHT: what stty says once the window has that many pixels.
size_after() {
    xdotool windowsize --sync "$window" "$1" "$2"
    sleep 0.3
    rm -f "$answer"
    xdotool type --delay 5 "stty size > $answer"
    xdotool key Return
    for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
        [ -s "$answer" ] && break
        sleep 0.1
    done
    cat "$answer" 2>/dev/null
}

result=0
# 60 columns by 15 rows of 8x16 cells, with 2 pixels around them.
got=$(size_after 484 244)
if [ "$got" != "15 60" ]; then
    echo "after 484x244 pixels the shell saw '$got', not '15 60'"
    result=1
fi
# Smaller, and not a whole number of cells: part of a cell does not count.
got=$(size_after 331 109)
if [ "$got" != "6 40" ]; then
    echo "after 331x109 pixels the shell saw '$got', not '6 40'"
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

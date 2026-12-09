#!/bin/sh
# Run on a virtual display (tools/headless). scrollbar.script puts its
# clicks and drags into miniterm's event queue; here the display's mouse
# is moved onto the scrollbar and its left button pressed, with xdotool,
# so they come the whole way: X server, SDL, miniterm. A script in the
# window prints 200 lines and then waits for the view to be where each
# click and drag should put it, saving the screen each time; what it saved
# has to match tests/e2e/real-scrollbar-*.expected. The mouse on the
# scrollbar must select nothing.
#
# The window is 80x24: 650 pixels wide, the strip being the last 6, and
# 388 high. With 178 lines kept the thumb is 46 pixels high and at the
# bottom its top edge is at 342.
mkdir -p scratch/e2e
saved=scratch/e2e/real-scrollbar
rm -f "$saved"-*

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 --script tests/e2e/fixtures/real-scrollbar.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

# saved NAME: waits until the script has saved that screen.
saved() {
    wait_for test -e "$saved-$1.txt" ||
        give_up "the script never saw the view where '$1' should have put it"
}

saved ready
find_window
xdotool mousemove --window "$window" 647 100 click 1
saved above
xdotool mousemove --window "$window" 647 380 click 1
saved below
# Hold of the thumb in its middle, 23 pixels below its top edge, and up.
xdotool mousemove --window "$window" 647 365 mousedown 1 \
    mousemove --window "$window" 647 300 mousemove --window "$window" 647 200 mouseup 1
saved dragged
# The thumb is under the pointer where it was let go. Past the top it stops.
xdotool mousedown 1 mousemove --window "$window" 647 100 mousemove --window "$window" 647 2 \
    mouseup 1
saved top
saved selection
xdotool key ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
for name in above below dragged top selection; do
    if ! diff -u "tests/e2e/real-scrollbar-$name.expected" "$saved-$name.txt"; then
        echo "the view after '$name' is not the expected one"
        result=1
    fi
done
[ "$result" -eq 0 ] && rm -f "$saved"-*
exit $result

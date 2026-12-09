#!/bin/sh
# Run on a virtual display (tools/headless). scrollback.script puts its keys
# and wheel turns into miniterm's event queue; here Shift+PageUp and
# Shift+PageDown are pressed on the display's keyboard and the wheel of the
# display's mouse is turned (buttons 4 and 5, as X has it), with xdotool, so
# they come the whole way: X server, SDL, miniterm. A script in the window
# prints 200 lines and then waits for the view to be where each of these
# should put it, saving the screen each time; what it saved has to match
# tests/e2e/real-scroll-*.expected. Plain PageUp must not scroll, and must
# reach the program in the window instead.
mkdir -p scratch/e2e
saved=scratch/e2e/real-scroll
rm -f "$saved"-*

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 --script tests/e2e/fixtures/real-scroll.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

# saved NAME: waits until the script has saved that screen.
saved() {
    wait_for test -s "$saved-$1.txt" ||
        give_up "the script never saw the view where '$1' should have put it"
}

saved ready
find_window
xdotool key shift+Prior
saved pageup
xdotool click 4 click 4
saved wheelup
xdotool click 5
saved wheeldown
xdotool key shift+Next
saved pagedown
xdotool key x
saved typed
# Plain PageUp is for the program in the window: cat -v shows what it got.
xdotool key BackSpace
xdotool type --delay 5 "cat -v > $saved-plain.txt"
xdotool key Return
wait_for test -e "$saved-plain.txt" || give_up "cat did not start"
xdotool key --delay 20 Prior Next Return
xdotool key --delay 100 ctrl+d ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
for name in pageup wheelup wheeldown pagedown typed plain; do
    if ! diff -u "tests/e2e/real-scroll-$name.expected" "$saved-$name.txt"; then
        echo "the view after '$name' is not the expected one"
        result=1
    fi
done
[ "$result" -eq 0 ] && rm -f "$saved"-*
exit $result

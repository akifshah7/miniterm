#!/bin/sh
# Run on a virtual display (tools/headless). Opens miniterm without a script
# and presses Ctrl+D with a real X key event. The shell takes that as the end
# of its input and exits; miniterm has to exit with status 0 and its window
# has to be gone from the display.
PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 -e sh &
miniterm=$!

window=
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    window=$(xdotool search --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ] && break
    sleep 0.1
done
if [ -z "$window" ]; then
    echo "the window never appeared"
    kill "$miniterm"
    wait "$miniterm"
    exit 1
fi
echo "before Ctrl+D: window $window is on the display"
xdotool mousemove --window "$window" 20 20
sleep 0.2
xdotool key ctrl+d

# From here on nobody helps: miniterm must go away by itself.
wait "$miniterm"
status=$?
echo "after Ctrl+D: miniterm exited with status $status"
left=$(xdotool search --name '^miniterm$' 2>/dev/null)
if [ -n "$left" ]; then
    echo "window $left is still on the display"
    exit 1
fi
echo "after Ctrl+D: no miniterm window on the display"
[ "$status" -eq 0 ]

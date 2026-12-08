#!/bin/sh
# Run on a virtual display (tools/headless). Opens miniterm with a shell that
# is busy running a command, then sends the window a WM_DELETE_WINDOW message
# (tools/send-wm-delete.c). miniterm has to exit by itself with status 0, and
# neither the shell nor its command may survive.
#
# This is not a click on a close button: the virtual display has no window
# manager, so there is no button. It checks miniterm's answer to the message
# a window manager would send.
mkdir -p scratch/e2e
pids=scratch/e2e/close.pids
rm -f "$pids"

# Stops miniterm after a failed step and lets it finish before the display goes.
give_up() {
    echo "$1"
    kill "$miniterm"
    wait "$miniterm"
    exit 1
}

PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 -e sh &
miniterm=$!

# Wait for the window, then start a long command in it from the keyboard.
window=
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    window=$(xdotool search --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ] && break
    sleep 0.1
done
[ -n "$window" ] || give_up "the window never appeared"
xdotool mousemove --window "$window" 20 20
xdotool type --delay 5 "echo \$\$ > $pids; sh -c 'echo \$\$ >> $pids; exec sleep 300'"
xdotool key Return
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    [ "$(wc -l <"$pids" 2>/dev/null)" = 2 ] && break
    sleep 0.1
done
shell=$(sed -n 1p "$pids")
sleeper=$(sed -n 2p "$pids")
rm -f "$pids"
if ! kill -0 "$shell" 2>/dev/null || ! kill -0 "$sleeper" 2>/dev/null; then
    give_up "the shell and its command did not start (pids: '$shell' '$sleeper')"
fi

"${BUILD:-build}"/send-wm-delete "$window" || give_up "the message could not be sent"

# From here on nobody helps: miniterm must go away by itself.
wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
sleep 0.2
for pid in "$shell" "$sleeper"; do
    if kill -0 "$pid" 2>/dev/null; then
        echo "process $pid outlived the window"
        kill "$pid"
        result=1
    fi
done
exit $result

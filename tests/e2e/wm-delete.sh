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

PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 -e sh &
miniterm=$!
. tests/e2e/lib.sh

# Wait for the window, then start a long command in it from the keyboard.
find_window
xdotool type --delay 5 "echo \$\$ > $pids; sh -c 'echo \$\$ >> $pids; exec sleep 300'"
xdotool key Return
both_started() {
    [ "$(wc -l <"$pids" 2>/dev/null)" = 2 ]
}
wait_for both_started || give_up "the shell and its command did not start"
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
# They are told to go when miniterm closes its end of their terminal; a
# moment may pass before they have.
both_gone() {
    ! kill -0 "$shell" 2>/dev/null && ! kill -0 "$sleeper" 2>/dev/null
}
if ! wait_for both_gone; then
    for pid in "$shell" "$sleeper"; do
        if kill -0 "$pid" 2>/dev/null; then
            echo "process $pid outlived the window"
            kill "$pid"
            result=1
        fi
    done
fi
exit $result

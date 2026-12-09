# For the helpers in this folder that work a miniterm window from outside.
# A helper starts miniterm in the background, puts its process number in
# $miniterm, and reads this file: ". tests/e2e/lib.sh".
#
# Nothing here waits a fixed time for miniterm or the shell to get
# somewhere. Each wait is for the thing itself, looked at ten times a
# second. The limit on a wait only ends a test that would never pass, and
# it is long: a busy machine is many times slower than a quiet one.

# wait_for COMMAND [ARGS...]: true as soon as the command succeeds, false
# if it still has not after half a minute of tries.
wait_for() {
    tries=0
    until "$@"; do
        tries=$((tries + 1))
        [ "$tries" -lt 300 ] || return 1
        sleep 0.1
    done
}

# give_up MESSAGE: fails the test. miniterm, and whatever else the helper
# started and listed in $others, is stopped and waited for first, so that
# nothing is left on the display when it goes.
others=
give_up() {
    echo "$1"
    kill "$miniterm" $others 2>/dev/null
    wait "$miniterm" $others 2>/dev/null
    exit 1
}

# find_window: waits until miniterm's window is shown on the display, sets
# $window to it and puts the pointer inside it.
window_shown() {
    window=$(xdotool search --onlyvisible --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ]
}
find_window() {
    wait_for window_shown || give_up "the window never appeared"
    xdotool mousemove --window "$window" 20 20 || give_up "window $window is gone again"
}

# appears FILE: waits until the file is there.
appears() {
    wait_for test -e "$1" || give_up "$1 never appeared"
}

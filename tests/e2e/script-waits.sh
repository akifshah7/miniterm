#!/bin/sh
# Run on a virtual display (tools/headless). What a script's waits for text
# do when the text does not come, which no passing script can show:
#   - "expect" and "expect-row" give up when their time is over: miniterm
#     exits with status 1, not sooner than the time allowed, and says which
#     line of the script waited, for how long and for what text, and what
#     was on the screen instead;
#   - "expect-title" gives up the same way, and says what the window is
#     called instead;
#   - they give up at once when the shell exits, and say so;
#   - text that comes late but in time is waited for.
miniterm=${BUILD:-build}/miniterm
fixtures=tests/e2e/fixtures
log=scratch/script-waits.log
result=0

# run NAME: runs fixtures/NAME.script; sets $status and $took (milliseconds).
run() {
    began=$(date +%s%N)
    PS1='$ ' "$miniterm" -g 40x10 --script "$fixtures/$1.script" -e sh >"$log" 2>&1
    status=$?
    took=$((($(date +%s%N) - began) / 1000000))
}

# gives_up NAME MESSAGE: the run fails with MESSAGE, then shows the screen.
gives_up() {
    if [ "$status" -ne 1 ]; then
        echo "$1: miniterm exited with status $status, not 1"
        result=1
    fi
    if [ "$(sed -n 1p "$log")" != "miniterm: $fixtures/$1.script:$2" ]; then
        echo "$1: the message is not 'miniterm: $fixtures/$1.script:$2':"
        result=1
        sed 's/^/    | /' "$log"
    elif ! grep -qx 'The screen at that moment:' "$log" || ! grep -qx '\$ echo here' "$log"; then
        echo "$1: the screen is not shown after the message:"
        result=1
        sed 's/^/    | /' "$log"
    fi
}

run wait-gives-up
gives_up wait-gives-up '6: gave up after 700 ms of waiting for "no such text" to show on the screen'
if [ "$took" -lt 700 ]; then
    echo "wait-gives-up: gave up after $took ms, before its 700 ms were over"
    result=1
fi

run wait-row-gives-up
gives_up wait-row-gives-up \
    '6: gave up after 700 ms of waiting for a row of the screen to be exactly "her"'

run wait-title-gives-up
gives_up wait-title-gives-up \
    '8: gave up after 700 ms of waiting for the window'"'"'s title to be "another" (it is "this one")'

run wait-shell-gone
if [ "$status" -ne 1 ] || [ "$(sed -n 1p "$log")" != \
    "miniterm: $fixtures/wait-shell-gone.script:4: the shell exited while the script was waiting for \"never\" to show on the screen" ]; then
    echo "wait-shell-gone: status $status and this, when the shell left:"
    result=1
    sed 's/^/    | /' "$log"
fi

run wait-late
if [ "$status" -ne 0 ] || [ "$took" -lt 1500 ]; then
    echo "wait-late: status $status after $took ms; the text came after 1500"
    result=1
    sed 's/^/    | /' "$log"
fi

rm -f "$log"
exit $result

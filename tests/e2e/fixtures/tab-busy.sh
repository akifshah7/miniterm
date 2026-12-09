#!/bin/sh
# For close-tab.script and real-tabs.sh: something that is running in a tab
# when the tab is closed, and the question afterwards whether it still is.
#
#     sh tests/e2e/fixtures/tab-busy.sh FILE
#
# Adds two process numbers to FILE, that of the shell it was started from
# and its own, and becomes cat, which says "busy" and reads the terminal,
# where nothing comes. The word is cat's own, so that whoever has seen it
# finds a program called cat.
#
#     sh tests/e2e/fixtures/tab-busy.sh FILE ended
#
# Says "4 ended" when FILE has four numbers and none of those processes is
# there any more, and which are left if some still are after ten seconds.
if [ "${2:-}" = ended ]; then
    tries=0
    while :; do
        count=0
        left=
        for pid in $(cat "$1"); do
            count=$((count + 1))
            if kill -0 "$pid" 2>/dev/null; then
                left="$left $pid"
            fi
        done
        [ -n "$left" ] && [ "$tries" -lt 100 ] || break
        sleep 0.1
        tries=$((tries + 1))
    done
    if [ -z "$left" ]; then
        echo "$count ended"
    else
        echo "still there:$left"
    fi
    exit
fi
echo "$PPID $$" >>"$1"
exec cat /dev/fd/3 - 3<<EOF
busy
EOF

#!/bin/sh
# Run on a virtual display (tools/headless). miniterm opens one window, of
# the size its grid calls for, and that window stays until miniterm exits.
# A window that is opened, closed and opened again at start flashes on a
# desktop, and a program that has just found the first one is left with a
# window that no longer exists. tools/count-windows.c lists what came and
# went on the display while miniterm ran "true" in a window of 40x10.
build=${BUILD:-build}
got=$("$build"/count-windows "$build"/miniterm -g 40x10 -e true)
status=$?
# 40 by 10 cells of 8x16, 2 pixels around them, 6 for the scrollbar.
want="opened 1 330x164
closed 1"
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm did not exit with status 0"
    result=1
fi
if [ "$got" != "$want" ]; then
    echo "these windows came and went, not one of 330x164:"
    echo "$got" | sed 's/^/    | /'
    result=1
fi
exit $result

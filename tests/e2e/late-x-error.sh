#!/bin/sh
# Run on a virtual display (tools/headless). An X error about a window that
# no longer exists, read while the window system shuts down, must not end
# the program: see tools/late-x-error.c, which stands in for miniterm here,
# and src/xerror.c. miniterm closing its window met this error about once
# in 700 times on a busy machine and exited with status 1.
build=${BUILD:-build}
result=0
got=$("$build"/late-x-error 2>&1)
status=$?
if [ "$status" -ne 0 ] || [ "$got" != "exited normally" ]; then
    echo "with src/xerror.c set up, status $status and:"
    echo "$got" | sed 's/^/    | /'
    result=1
fi
# Without it the same error must end the program, or this test shows nothing.
got=$("$build"/late-x-error unguarded 2>&1)
status=$?
if [ "$status" -ne 1 ] || ! echo "$got" | grep -q 'BadWindow'; then
    echo "without src/xerror.c the error did not end the program: status $status and:"
    echo "$got" | sed 's/^/    | /'
    result=1
fi
exit $result

#!/bin/sh
# Run on a virtual display (tools/headless). Starts miniterm without -e, so
# that it has to find the shell by itself:
#   - SHELL names a program: that program is what runs;
#   - SHELL is not set, or empty: some shell still starts and runs a command.
#     Which one (the password entry's, or /bin/sh) is not checked.
miniterm=${BUILD:-build}/miniterm
fixtures=tests/e2e/fixtures
result=0

if ! SHELL=$PWD/$fixtures/marker-shell PS1='$ ' "$miniterm" -g 40x10 \
    --script $fixtures/default-shell-marker.script; then
    echo "SHELL was not what ran"
    result=1
fi
if ! env -u SHELL PS1='$ ' "$miniterm" -g 40x10 \
    --script $fixtures/default-shell-fallback.script; then
    echo "no shell ran with SHELL not set"
    result=1
fi
if ! SHELL= PS1='$ ' "$miniterm" -g 40x10 \
    --script $fixtures/default-shell-fallback.script; then
    echo "no shell ran with SHELL empty"
    result=1
fi
exit $result

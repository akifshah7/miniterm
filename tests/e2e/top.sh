#!/bin/sh
# Run on a virtual display (tools/headless). top fills the window but, unlike
# vim and less, does not ask for the alternate screen: it draws over the
# shell's screen and leaves its last picture there. What it shows changes
# from one moment to the next, so there is nothing to compare its screen
# with; fixtures/top.script saves screens and scrollbacks and this looks
# through them:
#
#   - top does not put its screens into the scrollback while it runs, eight
#     of them here. When it quits, it moves the screen up one line itself,
#     and its own first line is the one that goes;
#   - the arrow keys, the page keys, Home and End and the keypad with Num
#     Lock off are all keys top knows, in the form it asked for;
#   - between "tput smcup" and "tput rmcup", which are the two codes vim and
#     less send, top leaves the shell's screen and scrollback as they were.
mkdir -p scratch/e2e
saved=scratch/e2e/top
rm -f "$saved"-*
result=0
wrong() {
    echo "$1"
    result=1
}

if ! PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 --script tests/e2e/fixtures/top.script \
    -e sh; then
    echo "the script did not run to its end"
    exit 1
fi

# What the shell itself adds to the scrollback by starting a command at the
# bottom of the window: the line at the top.
shell_line=1

# Eight screens later the scrollback is the shell's and nothing else.
lines() { wc -l <"$1"; }
before=$(lines "$saved-scrollback-before.txt")
if ! head -n "$before" "$saved-scrollback-refreshing.txt" |
    cmp -s - "$saved-scrollback-before.txt" ||
    [ "$(lines "$saved-scrollback-refreshing.txt")" -ne $((before + shell_line)) ] ||
    grep -qv 'of the shell screen$\|^\$ sh tests' "$saved-scrollback-refreshing.txt"; then
    wrong "top put lines in the scrollback while it ran:"
    diff "$saved-scrollback-before.txt" "$saved-scrollback-refreshing.txt"
fi
grep -q '^top - ' "$saved-refreshing.txt" || wrong "top's screen does not start with its first line"

# Quitting adds one line each time, and it is top's first.
for which in first second; do
    [ "$which" = first ] && earlier=$((before + shell_line)) || earlier=$((before + 2 * shell_line + 1))
    after=$saved-scrollback-after-$which.txt
    if [ "$(lines "$after")" -ne $((earlier + 1)) ] || ! tail -n 1 "$after" | grep -q '^top - '; then
        wrong "after top quit the $which time the scrollback is not one line of top's longer:"
        tail -n 4 "$after"
    fi
done

# Every key is one top knows.
grep -q 'Unknown command' "$saved-unknown.txt" ||
    wrong "top did not say that it does not know Ctrl+X: the check below shows nothing"
for key in "$saved"-key-*.txt; do
    grep -q 'USER  *PR ' "$key" || wrong "$key: top's screen is gone"
    if grep -q 'Unknown command' "$key"; then
        wrong "top does not know what miniterm sent for the key of $key"
    fi
done

# With the alternate screen: the shell's screen moved up one line for the
# command, and nothing of top's is on it or in the scrollback.
{
    tail -n +2 "$saved-wrapped-before.txt" | sed '$d'
    echo '$ tput smcup; top -d 60; tput rmcup'
    echo '$'
} >"$saved-wrapped-expected.txt"
if ! diff "$saved-wrapped-expected.txt" "$saved-wrapped-after.txt"; then
    wrong "top between smcup and rmcup did not leave the shell's screen as it was"
fi
if [ "$(lines "$saved-scrollback-wrapped.txt")" -ne $((before + 3 * shell_line + 2)) ] ||
    [ "$(grep -c '^top - ' "$saved-scrollback-wrapped.txt")" -ne 2 ]; then
    wrong "top between smcup and rmcup left something in the scrollback:"
    tail -n 5 "$saved-scrollback-wrapped.txt"
fi

[ "$result" -eq 0 ] && rm -f "$saved"-*
exit $result

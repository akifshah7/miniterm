#!/bin/sh
# Run on a virtual display (tools/headless). The keys of the keypad and the
# arrow keys, pressed on the display's keyboard with xdotool, so that Num
# Lock is the display's own and the keys come the whole way: X server, SDL,
# miniterm, shell. "cat -v" in the window writes what arrived to a file,
# which has to match tests/e2e/real-keypad.expected:
#
#   - Num Lock off: the keypad is Home, the arrows and the other editing
#     keys, its 5 is nothing, its signs are typed and its Enter is Enter;
#     the same with Shift held;
#   - Num Lock on: it types its digits, and with Shift held it is Home, the
#     arrows and the rest again;
#   - after a program has asked for application cursor keys: the arrows,
#     Home and End, on the keypad and beside it, in the other form.
mkdir -p scratch/e2e
got=scratch/e2e/real-keypad.txt
rm -f "$got" scratch/e2e/real-keypad-ready.txt

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 --script tests/e2e/fixtures/real-keypad.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

# The keys are pressed by number. Asked for a keypad key by name, xdotool
# presses Num Lock or Shift as well, to get that name out of the key.
number() {
    xkbcomp "$DISPLAY" - 2>/dev/null | sed -n "s/^ *<$1> = \([0-9]*\);.*/\1/p"
}
for name in KP0 KP1 KP2 KP3 KP4 KP5 KP6 KP7 KP8 KP9 KPDL KPDV KPMU KPSU KPAD KPEN; do
    code=$(number "$name")
    [ -n "$code" ] || give_up "the display's keyboard has no key $name"
    eval "$name=$code"
done

press() {
    xdotool key --delay 20 "$@" Return
}
all_keys() {
    press "$KP7" "$KP8" "$KP9" "$KP4" "$KP5" "$KP6"
    press "$KP1" "$KP2" "$KP3" "$KP0" "$KPDL"
    press "$KPDV" "$KPMU" "$KPSU" "$KPAD" "$KPEN" x
    xdotool keydown shift key --delay 20 "$KP7" "$KP3" "$KP0" "$KPDL" keyup shift key Return
}

find_window
xdotool type --delay 5 "cat -v > $got"
xdotool key Return
wait_for test -e "$got" || give_up "cat did not start"
all_keys
xdotool key Num_Lock
all_keys
xdotool key Num_Lock
xdotool key --delay 100 ctrl+d

# The same keys, and the ones beside the keypad, to a program that has
# asked for application cursor keys. A script in the window says when
# miniterm has read that request.
xdotool type --delay 5 "printf '\\033[?1h'; echo application cursor keys; cat -v >> $got"
xdotool key Return
appears scratch/e2e/real-keypad-ready.txt
press Up Down Right Left Home End
press Prior Next Insert Delete
all_keys
# Ctrl+D ends cat, and once more ends the shell.
xdotool key --delay 100 ctrl+d ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
if ! diff -u tests/e2e/real-keypad.expected "$got"; then
    echo "the keys did not arrive as expected"
    result=1
else
    rm -f "$got" scratch/e2e/real-keypad-ready.txt
fi
exit $result

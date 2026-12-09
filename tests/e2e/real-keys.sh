#!/bin/sh
# Run on a virtual display (tools/headless). The scripts put their keys into
# miniterm's event queue; here keys are pressed on the display's keyboard
# with xdotool, so they come the whole way: X server, SDL, miniterm, shell.
# "cat -v" in the window writes what arrived to a file, which has to match
# tests/e2e/real-keys.expected.
mkdir -p scratch/e2e
got=scratch/e2e/real-keys.txt
rm -f "$got"

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 -e sh &
miniterm=$!
. tests/e2e/lib.sh

find_window
xdotool type --delay 5 "cat -v > $got"
xdotool key Return
wait_for test -e "$got" || give_up "cat did not start"

press() {
    xdotool key --delay 20 "$@" Return
}
# Editing keys and arrows.
press Insert Next Prior Home End
press Up Down Right Left Delete
# Escape, and left Alt with printing keys.
press Escape alt+b alt+F alt+period
# Ctrl with Space, the symbols and the digits that stand in for them.
press ctrl+asciicircum ctrl+underscore ctrl+at ctrl+space
press ctrl+2 ctrl+3 ctrl+5 ctrl+6 ctrl+7
press ctrl+a ctrl+e ctrl+bracketleft ctrl+bracketright ctrl+slash
# Three ways to rub out the X: Backspace, Ctrl+?, Ctrl+8.
press a b X BackSpace c
press a b X ctrl+question c
press a b X ctrl+8 c
# The function keys, plain, then with Shift, left Alt and Ctrl.
press F1 F2 F3 F4 F5 F6
press F7 F8 F9 F10 F11 F12
press shift+F1 shift+F4 shift+F5 shift+F12
press alt+F2 alt+F6 ctrl+F3 ctrl+F9 ctrl+shift+F10
# Shift, Ctrl and left Alt with the arrows and the editing keys. Shift with
# Insert, Page Up and Page Down is miniterm's own: real-select.sh and
# real-scroll.sh press those.
press shift+Up shift+Down shift+Right shift+Left
press ctrl+Up ctrl+Down ctrl+Right ctrl+Left
press alt+Up alt+Down alt+Right alt+Left
press shift+Home shift+End shift+Delete ctrl+Home ctrl+End ctrl+Delete
press ctrl+Insert ctrl+Prior ctrl+Next alt+Insert alt+Prior alt+Next
press ctrl+shift+Left ctrl+alt+Right alt+shift+Up ctrl+shift+Prior
# Ctrl+D ends cat, and once more ends the shell.
xdotool key --delay 100 ctrl+d ctrl+d

wait "$miniterm"
status=$?
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
if ! diff -u tests/e2e/real-keys.expected "$got"; then
    echo "the keys did not arrive as expected"
    result=1
else
    rm -f "$got"
fi
exit $result

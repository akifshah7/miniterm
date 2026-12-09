#!/bin/sh
# Asks the terminal for the mouse and shows what it is sent:
#
#     sh tests/e2e/fixtures/mouse.sh MODE...
#
# Each MODE is the number of a mode to set: 1000, 1002 or 1003, and 1006
# for the SGR form. "asked for ..." says when they are set. Then "cat -v"
# writes down what the terminal sends, a line each time Enter is pressed;
# the terminal's own echo is off, so every report is on the screen once.
# Ctrl+D ends it: the modes are reset, and "stopped asking" says so. The
# modes go to the terminal itself, so the rest can be sent to a file.
old=$(stty -g)
stty -echo
for mode; do
    printf '\033[?%sh' "$mode" >/dev/tty
done
echo "asked for $*"
cat -v
for mode; do
    printf '\033[?%sl' "$mode" >/dev/tty
done
stty "$old"
echo "stopped asking"

#!/bin/sh
# For tabs.script: a program that a shell leaves behind when it exits, and
# that keeps the shell's terminal open.
#
#     sh tests/e2e/fixtures/tab-hold.sh FILE &
#
# Stays until FILE is there, which the script saves at its end, and a
# minute at most, so that it is not left behind for good when the script
# fails before that.
tries=0
while [ ! -e "$1" ] && [ "$tries" -lt 600 ]; do
    sleep 0.1
    tries=$((tries + 1))
done

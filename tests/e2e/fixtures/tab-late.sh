#!/bin/sh
# For tabs.script: something that happens in a tab while another one is in
# front.
#
#     sh tests/e2e/fixtures/tab-late.sh FILE NAME
#
# Waits until FILE is there, which the script makes by saving a screen from
# the other tab, then prints the numbers 1 to 30 and names the window NAME.
while [ ! -e "$1" ]; do
    sleep 0.1
done
seq 1 30
printf '\033]2;%s\007' "$2"

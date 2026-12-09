#!/bin/sh
# Asks the terminal which terminal it is and prints the answer:
#
#     sh tests/e2e/fixtures/ask-device.sh 1|2
#
# 1 is the first question, ESC [ c, and 2 the second, ESC [ > c. The answer
# comes back as if typed, so it is read here from the keyboard, without
# echo and without waiting for Enter, and printed with ESC spelled out.
#
# An answer ends with the letter c, and no more than that is read: the
# wait of ten seconds for each character is only used up by a terminal
# that does not answer.
esc=$(printf '\033')
old=$(stty -g)
stty -echo -icanon min 0 time 100
if [ "$1" = 2 ]; then
    printf '\033[>c'
else
    printf '\033[c'
fi
answer=
while :; do
    char=$(dd bs=1 count=1 2>/dev/null)
    [ -n "$char" ] || break
    answer=$answer$char
    [ "$char" != c ] || break
done
stty "$old"
printf '%s\n' "$answer" | sed "s/$esc/ESC /g"

#!/bin/sh
# Asks the terminal for one of its default colours and prints the answer:
#
#     sh tests/e2e/fixtures/ask-colour.sh 10|11 bel|st
#
# 10 is the text colour, 11 the background. The question is ended with BEL
# or with ST (ESC \), and the answer must end the same way. It comes back
# as if typed, so it is read here from the keyboard, without echo and
# without waiting for Enter, and printed with ESC and BEL spelled out.
esc=$(printf '\033')
bel=$(printf '\007')
old=$(stty -g)
stty -echo -icanon min 0 time 10
if [ "$2" = bel ]; then
    printf '\033]%s;?\007' "$1"
else
    printf '\033]%s;?\033\\' "$1"
fi
answer=$(dd bs=1 count=25 2>/dev/null)
stty "$old"
printf '%s\n' "$answer" | sed "s/$esc/ESC /g; s/$bel/ BEL/g"

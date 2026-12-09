#!/bin/sh
# Asks the terminal where its cursor is, or whether it is well, and prints
# the answer:
#
#     sh tests/e2e/fixtures/ask-cursor.sh             where the cursor is
#     sh tests/e2e/fixtures/ask-cursor.sh ROW COL     after putting it there
#     sh tests/e2e/fixtures/ask-cursor.sh end ROW     after writing a row full,
#                                                     to its last column
#     sh tests/e2e/fixtures/ask-cursor.sh status      whether it is well
#
# The question is ESC [ 6 n, or ESC [ 5 n for the status. The answer comes
# back as if typed, so it is read here from the keyboard, without echo and
# without waiting for Enter, and printed on a line of its own with ESC
# spelled out.
#
# An answer ends with the letter R, or n for the status, and no more than
# that is read: the wait of ten seconds for each character is only used up
# by a terminal that does not answer.
esc=$(printf '\033')
old=$(stty -g)
stty -echo -icanon min 0 time 100
last=R
case $1 in
status)
    last=n
    printf '\033[5n'
    ;;
end)
    cols=$(stty size | cut -d' ' -f2)
    printf '\033[%s;1H%*s\033[6n' "$2" "$cols" x
    ;;
'')
    printf '\033[6n'
    ;;
*)
    printf '\033[%s;%sH\033[6n' "$1" "$2"
    ;;
esac
answer=
while :; do
    char=$(dd bs=1 count=1 2>/dev/null)
    [ -n "$char" ] || break
    answer=$answer$char
    [ "$char" != "$last" ] || break
done
stty "$old"
printf '\r\n%s\n' "$answer" | sed "s/$esc/ESC /g"

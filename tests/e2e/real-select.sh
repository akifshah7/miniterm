#!/bin/sh
# Run on a virtual display (tools/headless). select.script and paste.script
# put mouse events into miniterm's event queue and ask miniterm itself what
# is on the clipboard. Here the display's mouse is moved and its buttons are
# pressed with xdotool, and another program is at the far end of each copy
# and paste (tools/x-selection.c), so everything comes the whole way: X
# server, SDL, miniterm, and the X selections that programs share.
#   - a drag, a click with Shift held, a double click and a triple click
#     select text that the other program then reads from the primary
#     selection, while the clipboard stays the other program's;
#   - Ctrl+Shift+C takes the clipboard from the other program and gives it
#     the selection;
#   - text the other program owns is pasted with the middle button (the
#     primary selection) and with Shift+Insert and Ctrl+Shift+V (the
#     clipboard) into cat, which writes down what arrived.
build=${BUILD:-build}
mkdir -p scratch/e2e
got=scratch/e2e/real-select
rm -f "$got"-*

PS1='$ ' "$build"/miniterm -g 80x24 --script tests/e2e/fixtures/real-select.script -e sh &
miniterm=$!
. tests/e2e/lib.sh

# own WHICH TEXT: the other program becomes the owner of that selection.
# It says "owned" when it is, and runs until the selection is taken from it.
owner=0
own() {
    owner=$((owner + 1))
    "$build"/x-selection own "$1" "$2" >"$got-owner$owner" &
    others="$others $!"
    wait_for test -s "$got-owner$owner" || give_up "the other program did not get the $1 selection"
}

# holds WHICH TEXT: what the selection's owner gives for it is TEXT.
holds() {
    [ "$("$build"/x-selection get "$1" 2>/dev/null; echo .)" = "$2." ]
}

# The pointer goes to a cell, counted from 1: x ROW COL SIDE is its left
# edge, its middle or its right edge in window pixels, y ROW its middle.
# The grid starts 2 pixels in and a cell is 8 by 16.
x() {
    case $3 in
    left) echo $((2 + ($2 - 1) * 8)) ;;
    right) echo $((2 + $2 * 8 - 1)) ;;
    *) echo $((2 + ($2 - 1) * 8 + 4)) ;;
    esac
}
y() {
    echo $((2 + ($1 - 1) * 16 + 8))
}

# selected WHAT TEXT: the primary selection comes to hold TEXT; a moment
# may pass before miniterm has it. The clipboard is not miniterm's to
# change: it holds what the other program copied.
selected() {
    if ! wait_for holds primary "$2"; then
        echo "after $1 the primary selection is:"
        "$build"/x-selection get primary | sed 's/^/    | /'
        give_up "and not the selected text"
    fi
    if ! holds clipboard 'copied elsewhere'; then
        echo "after $1 the clipboard is:"
        "$build"/x-selection get clipboard | sed 's/^/    | /'
        give_up "and not what the other program copied"
    fi
}

# A script in the window prints "alpha /usr/bin/env gamma" in row 2 and
# says when it has seen it there.
appears "$got-ready"
find_window

# The other program has copied something.
own clipboard 'copied elsewhere'

# A drag over the first word, from its left edge to its right edge.
xdotool mousemove --window "$window" "$(x 2 1 left)" "$(y 2)" mousedown 1 \
    mousemove --window "$window" "$(x 2 3 middle)" "$(y 2)" \
    mousemove --window "$window" "$(x 2 5 right)" "$(y 2)" mouseup 1
selected "the drag" "alpha"

# Shift held and a click at the end of the second word: the selection
# goes on to there.
xdotool keydown shift mousemove --window "$window" "$(x 2 18 right)" "$(y 2)" click 1 keyup shift
selected "the click with Shift" "alpha /usr/bin/env"

# Longer apart than a double click allows, so that the clicks are counted
# from one again.
sleep 0.7
xdotool mousemove --window "$window" "$(x 2 10 middle)" "$(y 2)" click --repeat 2 --delay 60 1
selected "the double click" "/usr/bin/env"

sleep 0.7
xdotool mousemove --window "$window" "$(x 2 10 middle)" "$(y 2)" click --repeat 3 --delay 60 1
selected "the triple click" "alpha /usr/bin/env gamma
"

# A program that asks for the selection and is closed before miniterm can
# answer. The answer goes to a window that no longer exists, and the
# display says so with an error. miniterm must not mind: the selection is
# still there for the next program that asks.
"$build"/x-selection leave primary || give_up "the other program could not ask and leave"
selected "an answer to a window that was gone" "alpha /usr/bin/env gamma
"

# cat is started now, to write down what is pasted further on. Typing its
# command in row 3 leaves the selection in row 2 alone.
xdotool type --delay 5 "cat > $got-pasted.txt"
xdotool key Return
appears "$got-pasted.txt"

# Ctrl+Shift+C puts the selection, which is still shown, on the clipboard.
# It is not a Ctrl+C: that would end cat, and nothing pasted below would
# reach the file.
xdotool key ctrl+shift+c
if ! wait_for holds clipboard "alpha /usr/bin/env gamma
"; then
    echo "after Ctrl+Shift+C the clipboard is:"
    "$build"/x-selection get clipboard | sed 's/^/    | /'
    give_up "and not the selected line"
fi

# Now the other program owns both selections, with different texts.
own primary 'from the primary selection'
own clipboard 'from the clipboard'

xdotool click 2
xdotool key Return
xdotool key shift+Insert
xdotool key Return
xdotool key ctrl+shift+v
xdotool key Return
xdotool key --delay 100 ctrl+d ctrl+d

wait "$miniterm"
status=$?
kill $others 2>/dev/null
result=0
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
if ! diff -u tests/e2e/real-select-pasted.expected "$got-pasted.txt"; then
    echo "what was pasted is not what the other program owned"
    result=1
fi
[ "$result" -eq 0 ] && rm -f "$got"-*
exit $result

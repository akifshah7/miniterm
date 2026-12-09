#!/bin/sh
# Run on a virtual display (tools/headless). url.script puts its pointer
# movements into miniterm's event queue; here the display's pointer is
# moved with xdotool, so everything comes the whole way: X server, SDL,
# miniterm. That is the only way to try what the display itself says:
# that the pointer has left the window, and that Shift is down while the
# pointer is still.
#   - the pointer comes to an address: it is underlined, and a photograph
#     of the window (xwd) equals the picture miniterm saved, with the line
#     in it;
#   - the pointer leaves the window: the line goes, on the display too;
#   - it comes back onto the second row of an address that runs over the
#     right edge;
#   - a program asks for the mouse: no line; Shift held: the line; Shift
#     up: none; the program stops asking: the line again.
# A script in the window waits for each of these in turn and saves a file
# to say that it has seen it. Four times it also saves a picture, which a
# photograph of the window has to equal: what miniterm thinks is
# underlined is one thing, and what the display shows another.
mkdir -p scratch/e2e
saved=scratch/e2e/real-url
rm -f "$saved"-*

PS1='$ ' "${BUILD:-build}"/miniterm -g 50x14 --script tests/e2e/fixtures/real-url.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

# The pointer goes to the middle of a cell, counted from 1. The grid
# starts 2 pixels in and a cell is 8 by 16.
at() { # ROW COL
    echo mousemove --window "$window" $((2 + ($2 - 1) * 8 + 4)) $((2 + ($1 - 1) * 16 + 8))
}
# saved NAME: waits until the script has seen what '$1' should bring.
saved() {
    wait_for test -s "$saved-$1.txt" ||
        give_up "the script never saw what should have come of '$1'"
}
# photograph NAME: the window on the display is the picture of that name.
same_as_window() {
    xwd -silent -id "$window" | convert xwd:- "$saved-shot.png" || return 1
    [ "$(convert "$1" "$saved-shot.png" -metric AE -compare -format '%[distortion]' \
        info: 2>/dev/null)" = 0 ]
}
result=0
photograph() {
    if ! wait_for same_as_window "$saved-$1.png"; then
        echo "the window on the display is not the picture miniterm saved ($saved-$1.png, $saved-shot.png)"
        result=1
    fi
}
# line_pixels NAME ROW COL CELLS: the pixels in the text colour in the row
# of pixels where so many cells of a row have their line, in that picture:
# all 8 of each cell when the line is there, and a few, where letters
# reach down, when it is not.
line_pixels() {
    convert "$saved-$1.png" -crop "$(($4 * 8))x1+$((2 + ($3 - 1) * 8))+$((2 + ($2 - 1) * 16 + 13))" \
        +repage -fill black +opaque '#d8d8d8' -fill white -opaque '#d8d8d8' \
        -format '%[fx:int(mean*w*h+0.5)]' info:
}
# lined NAME ROW COL CELLS, plain NAME ROW COL CELLS: the picture has the
# line there, or has not.
lined() {
    pixels=$(line_pixels "$@")
    if [ "${pixels:-0}" -ne $(($4 * 8)) ]; then
        echo "the picture '$1' has no line under the $4 cells from column $3 of row $2 (${pixels:-no} pixels of $(($4 * 8)))"
        result=1
    fi
}
plain() {
    pixels=$(line_pixels "$@")
    if [ "${pixels:-999}" -ge $(($4 * 4)) ]; then
        echo "the picture '$1' has a line under the $4 cells from column $3 of row $2 (${pixels:-no} pixels)"
        result=1
    fi
}

saved ready
find_window
xdotool $(at 2 12)
saved hover
photograph hover
lined hover 2 5 34

# Out of the window, which is 410 by 228 pixels in the middle of a display
# of 1280 by 1024.
xdotool mousemove 1000 900
saved left
photograph left
plain left 2 5 34

xdotool $(at 6 3)
saved wrapped
xdotool type --delay 5 "printf '\\033[?1000h'"
xdotool key Return
saved program
xdotool keydown shift
saved shift
photograph shift
lined shift 5 4 47
lined shift 6 1 16
xdotool keyup shift
saved unshift
photograph unshift
plain unshift 5 4 47
plain unshift 6 1 16
xdotool type --delay 5 "printf '\\033[?1000l'"
xdotool key Return
saved after
xdotool key --delay 100 ctrl+d

wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
[ "$result" -eq 0 ] && rm -f "$saved"-*
exit $result

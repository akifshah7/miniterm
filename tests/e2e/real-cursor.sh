#!/bin/sh
# Run on a virtual display (tools/headless). cursor-shape.script asks
# miniterm whether its cursor is shown or dark and compares pictures that
# miniterm saved itself; here the window on the display is photographed
# with xwd.
#   - A block that blinks (ESC [ 1 SP q) has to be seen in the window,
#     then not, then again, then not again: the middle of its cell is the
#     text colour or the background colour.
#   - A bar that does not blink (ESC [ 6 SP q): the photograph has to be
#     the picture miniterm saved, pixel for pixel.
mkdir -p scratch/e2e
got=scratch/e2e/real-cursor
rm -f "$got"-*

PS1='$ ' "${BUILD:-build}"/miniterm -g 40x10 --script tests/e2e/fixtures/real-cursor.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

appears "$got-ready.txt"
find_window

# The cursor is in row 3, column 3. The grid starts 2 pixels in and a cell
# is 8 by 16, so the middle of that cell is the pixel 22, 42.
cursor_is() {
    [ "$(xwd -silent -id "$window" | convert xwd:- -format '%[hex:p{22,42}]' info: 2>/dev/null)" = "$1" ]
}
lit=D8D8D8
dark=161616
for look in lit dark lit dark; do
    eval "colour=\$$look"
    if ! wait_for cursor_is "$colour"; then
        give_up "the cursor that blinks was never seen $look in the window"
    fi
done

xdotool type --delay 5 "printf '\\033[6 q'; echo a bar"
xdotool key Return
ours=$got-bar.png
shot=$got-shot.png
wait_for test -s "$ours" || give_up "the script never saved its picture of the bar"
photograph() {
    xwd -silent -id "$window" | convert xwd:- "$shot" || return 1
    [ "$(convert "$ours" "$shot" -metric AE -compare -format '%[distortion]' info: 2>/dev/null)" = 0 ]
}
result=0
if ! wait_for photograph; then
    echo "the window does not show the picture with the bar, $ours"
    result=1
fi
# The bar itself: the first two columns of the cell in row 5, column 3 are
# the text colour, the rest of the cell is not.
bar=$(convert "$ours" -format '%[hex:p{18,74}] %[hex:p{19,74}] %[hex:p{20,74}]' info: 2>/dev/null)
if [ "$bar" != "$lit $lit $dark" ]; then
    echo "the picture has no bar where the cursor is: $bar"
    result=1
fi

xdotool key --delay 100 ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
[ "$result" -eq 0 ] && rm -f "$got"-*
exit $result

#!/bin/sh
# Run on a virtual display (tools/headless), with the font scale as the only
# argument (default 1). Every other test reads the screen from miniterm's
# memory; this one looks at the display. A script types two commands, makes
# the window 50x12 and saves miniterm's own picture of the screen. Then the
# window is photographed with xwd, and the photograph has to be the same as
# that picture, pixel for pixel, and of the size that the grid and the scale
# call for.
scale=${1:-1}
mkdir -p scratch/e2e
ours=scratch/e2e/window-picture.png
shot=scratch/e2e/window-shot.png
rm -f "$ours" "$shot"

PS1='$ ' "${BUILD:-build}"/miniterm --scale "$scale" -g 40x10 \
    --script tests/e2e/fixtures/window-picture.script -e sh &
miniterm=$!
. tests/e2e/lib.sh

# The script saves its picture last; nothing changes on the screen after.
wait_for test -s "$ours" || give_up "the script never saved its picture"
find_window

# The file may still be growing when it is first seen, and the window gets
# the picture a moment after the file does. So the window is photographed
# until the photograph is the picture. If it never is, what is wrong with
# the last photograph is said below.
photograph() {
    xwd -silent -id "$window" | convert xwd:- "$shot" || return 1
    [ "$(convert "$ours" "$shot" -metric AE -compare -format '%[distortion]' info: 2>/dev/null)" = 0 ]
}
wait_for photograph
[ -s "$shot" ] || give_up "the window could not be photographed"

result=0
# 50 by 12 cells of 8x16, 2 pixels around them, 6 for the scrollbar.
want="$(((50 * 8 + 4 + 6) * scale))x$(((12 * 16 + 4) * scale))"
for picture in "$ours" "$shot"; do
    size=$(convert "$picture" -format '%wx%h' info:)
    if [ "$size" != "$want" ]; then
        echo "$picture is $size, not $want"
        result=1
    fi
done
if [ "$(convert "$ours" -format '%k' info:)" -lt 2 ]; then
    echo "$ours is blank"
    result=1
fi
differ=$(convert "$ours" "$shot" -metric AE -compare -format '%[distortion]' info: 2>/dev/null)
if [ "$differ" != 0 ]; then
    echo "the window differs from $ours in ${differ:-all} pixels"
    result=1
fi

# The script is waiting for the shell to exit.
xdotool key ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
[ "$result" -eq 0 ] && rm -f "$ours" "$shot"
exit $result

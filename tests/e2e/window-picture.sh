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

give_up() {
    echo "$1"
    kill "$miniterm" 2>/dev/null
    wait "$miniterm"
    exit 1
}

PS1='$ ' "${BUILD:-build}"/miniterm --scale "$scale" -g 40x10 \
    --script tests/e2e/fixtures/window-picture.script -e sh &
miniterm=$!

window=
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
    window=$(xdotool search --name '^miniterm$' 2>/dev/null | head -1)
    [ -n "$window" ] && break
    sleep 0.1
done
[ -n "$window" ] || give_up "the window never appeared"
xdotool mousemove --window "$window" 20 20

# The script saves its picture last; nothing changes on the screen after.
for try in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 \
    26 27 28 29 30 31 32 33 34 35 36 37 38 39 40 41 42 43 44 45 46 47 48 49 50; do
    [ -s "$ours" ] && break
    sleep 0.1
done
[ -s "$ours" ] || give_up "the script never saved its picture"
sleep 0.3
xwd -silent -id "$window" | convert xwd:- "$shot" || give_up "the window could not be photographed"

result=0
want="$(((50 * 8 + 4) * scale))x$(((12 * 16 + 4) * scale))"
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

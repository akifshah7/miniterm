#!/bin/sh
# Run on a virtual display (tools/headless). search.script puts its keys
# into miniterm's event queue; here Ctrl+Shift+F, the text, Enter,
# Shift+Enter, Backspace and Escape are pressed on the display's keyboard
# with xdotool, so they come the whole way: X server, SDL, miniterm. A real
# key press brings its text as a second event, which a script's key does
# not for these keys, and the box must take each key once. A script in the
# window prints 200 lines and then waits for the view to be where each of
# these should take it, saving the screen each time; what it saved has to
# match tests/e2e/real-search-*.expected. Nothing typed into the box may
# reach the shell, and what is typed after Escape must. With the box open
# and a hit selected, a photograph of the window (xwd) has to equal the
# picture miniterm saved, and that picture has to have the box in it.
mkdir -p scratch/e2e
saved=scratch/e2e/real-search
rm -f "$saved"-* "$saved.png"

PS1='$ ' "${BUILD:-build}"/miniterm -g 80x24 --script tests/e2e/fixtures/real-search.script \
    -e sh &
miniterm=$!
. tests/e2e/lib.sh

# saved NAME: waits until the script has saved that screen.
saved() {
    wait_for test -s "$saved-$1.txt" ||
        give_up "the script never saw the view where '$1' should have put it"
}

saved ready
find_window
xdotool key ctrl+shift+f
xdotool type --delay 5 42
saved typed
saved hit

# The window on the display is the picture miniterm saved, and the box is
# in the first row of it: pixels of the box's own colour, right of the
# middle and left of the scrollbar.
photograph() {
    xwd -silent -id "$window" | convert xwd:- "$saved-shot.png" || return 1
    [ "$(convert "$saved.png" "$saved-shot.png" -metric AE -compare -format '%[distortion]' \
        info: 2>/dev/null)" = 0 ]
}
result=0
if ! wait_for photograph; then
    echo "the window on the display is not the picture miniterm saved ($saved.png, $saved-shot.png)"
    result=1
fi
box=$(convert "$saved.png" -crop 192x16+450+2 +repage -fill black +opaque '#264f78' \
    -fill white -opaque '#264f78' -format '%[fx:int(mean*w*h+0.5)]' info:)
if [ "${box:-0}" -lt 2000 ]; then
    echo "the picture has no search box at the right of its first row (${box:-no} pixels of its colour)"
    result=1
fi

xdotool key Return
saved older
xdotool key shift+Return
saved newer
xdotool key BackSpace BackSpace
xdotool type --delay 5 77
saved erased
saved other
xdotool key Escape
xdotool key x
saved closed
xdotool key BackSpace
xdotool key --delay 100 ctrl+d

wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
for name in typed hit older newer erased other closed; do
    if ! diff -u "tests/e2e/real-search-$name.expected" "$saved-$name.txt"; then
        echo "what the script saved after '$name' is not what was expected"
        result=1
    fi
done
[ "$result" -eq 0 ] && rm -f "$saved"-* "$saved.png"
exit $result

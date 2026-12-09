#!/bin/sh
# Run on a virtual display (tools/headless). split.script puts its keys and
# clicks into miniterm's event queue and reads the window from miniterm's
# memory. Here they come the whole way, from the display's keyboard and
# mouse (xdotool), and the window is looked at on the display:
#   - Ctrl+Shift+E splits the tab, and a photograph of the window (xwd)
#     with two panes is the picture miniterm saved;
#   - Alt+Left and Alt+Right go from pane to pane, and so does a click in
#     a pane;
#   - the wheel scrolls the pane the pointer is over and leaves the focus
#     where it is;
#   - a double click on a word in the right pane selects that word, which
#     another program reads from the primary selection: the cells of a
#     pane are where the picture shows them;
#   - the shell of a new pane is given its terminal and no other
#     descriptor of miniterm's;
#   - closing the window ends the shells of both panes;
#   - when the shell for a new pane cannot be run, miniterm says so and
#     the window stays as it was.
build=${BUILD:-build}
mkdir -p scratch/e2e
got=scratch/e2e/real-split
rm -f "$got"-* "$got".png

PS1='$ ' SHELL=/bin/sh "$build"/miniterm -g 60x10 \
    --script tests/e2e/fixtures/real-split.script -e sh &
miniterm=$!
. tests/e2e/lib.sh

# saved NAME: waits until the script in the window has saved that screen.
saved() {
    wait_for test -e "$got-$1.txt" || give_up "$2"
}
run() {
    xdotool type --delay 5 "$1"
    xdotool key Return
}

saved ready "the shell never showed its prompt"
find_window
xdotool key ctrl+shift+e
saved opened "Ctrl+Shift+E did not open a second pane with a prompt in it"
run 'seq 1 30'
saved typed "what was typed did not arrive in the right pane"

# The window on the display is the picture miniterm saved: two panes, each
# 245 pixels wide: 2 around its 29 by 10 cells of 8x16, 3 to spare and 6
# for its scrollbar.
photograph() {
    xwd -silent -id "$window" | convert xwd:- "$got-shot.png" || return 1
    [ "$(convert "$got.png" "$got-shot.png" -metric AE -compare -format '%[distortion]' info: \
        2>/dev/null)" = 0 ]
}
result=0
if ! wait_for photograph; then
    echo "the window on the display is not the picture miniterm saved ($got.png, $got-shot.png)"
    result=1
fi
size=$(convert "$got.png" -format '%wx%h' info:)
if [ "$size" != 490x164 ]; then
    echo "the picture is $size, not 490x164"
    result=1
fi
# Both scrollbars are in it: a row of pixels near the bottom, where both
# thumbs are, has the colour of a scrollbar's track on either side of each
# thumb, and nowhere else.
track=$(convert "$got.png" -crop 490x1+0+150 +repage txt:- | grep -c -i '#262626')
for x in 239 244 484 489; do
    if ! convert "$got.png" -crop 1x1+$x+150 +repage txt:- | grep -q -i '#262626'; then
        echo "the picture has no scrollbar track at pixel column $x"
        result=1
    fi
done
if [ "$track" != 4 ]; then
    echo "a row of the picture has $track pixels of scrollbar track, not two for each pane"
    result=1
fi

xdotool key alt+Left
saved left "Alt+Left did not go to the left pane"
xdotool key alt+Right
saved right "Alt+Right did not go back to the right pane"
xdotool mousemove --window "$window" 100 120 click 1
saved clicked "a click in the left pane did not give it the focus"

# The wheel, one notch away from the hand, with the pointer over the right
# pane: that pane scrolls back three lines, and what is typed still goes
# to the left one.
xdotool mousemove --window "$window" 400 120 click 4
run 'echo typed left'
saved wheel "after the wheel was turned over the right pane, typing did not go to the left one, or the left one scrolled"
xdotool key alt+Right
saved scrolled "the wheel over the right pane did not scroll it back three lines"

# The right pane shows 19 to 27 now, and 20 is in its second row: the
# middle of the 2 is 245 + 2 + 4 pixels in and 2 + 16 + 8 down. Counted
# from the window's edge and not the pane's, that place would be in the
# empty part of the row.
xdotool mousemove --window "$window" 251 26 click --repeat 2 --delay 60 1
holds_20() {
    [ "$("$build"/x-selection get primary 2>/dev/null)" = 20 ]
}
if ! wait_for holds_20; then
    echo "a double click on '20' selected: '$("$build"/x-selection get primary 2>&1)'"
    result=1
fi

# What the new pane's shell has open: its terminal, the list being
# written, and nothing of miniterm's.
run "ls -l /proc/\$\$/fd > $got-fds.txt"
wait_for test -s "$got-fds.txt" || give_up "the right pane's shell did not list its descriptors"
if grep -v -e '^total' -e ' -> /dev/pts/' -e ' -> /dev/tty$' -e "$got-fds.txt\$" "$got-fds.txt"; then
    echo "the shell of the new pane was handed these descriptors besides its terminal"
    result=1
fi

xdotool key ctrl+d
saved closed "Ctrl+D in the right pane did not close it"
xdotool key ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
[ "$result" -eq 0 ] || exit 1
rm -f "$got"-* "$got".png

# Closing the window with a tab split. No script this time: each shell
# writes its process number, and neither may outlive the window.
PS1='$ ' SHELL=/bin/sh "$build"/miniterm -g 60x10 -e sh &
miniterm=$!
find_window
run "echo \$\$ > $got-first.txt"
wait_for test -s "$got-first.txt" || give_up "the first pane's shell did not answer"
xdotool key ctrl+shift+e
run "echo \$\$ > $got-second.txt"
wait_for test -s "$got-second.txt" || give_up "nothing answered after Ctrl+Shift+E"
first=$(cat "$got-first.txt")
second=$(cat "$got-second.txt")
rm -f "$got"-*
if [ "$first" = "$second" ] || ! kill -0 "$first" 2>/dev/null || ! kill -0 "$second" 2>/dev/null; then
    give_up "there should be two shells running, one in each pane (pids: '$first' '$second')"
fi

"$build"/send-wm-delete "$window" || give_up "the message could not be sent"
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
both_gone() {
    ! kill -0 "$first" 2>/dev/null && ! kill -0 "$second" 2>/dev/null
}
if ! wait_for both_gone; then
    for pid in "$first" "$second"; do
        if kill -0 "$pid" 2>/dev/null; then
            echo "the shell with process number $pid outlived the window"
            kill "$pid"
            result=1
        fi
    done
fi

# A shell that is not there. The script in the window presses Ctrl+Shift+E
# and then has the shell say that it still has forty columns.
PS1='$ ' SHELL=/no/such/shell "$build"/miniterm -g 40x10 \
    --script tests/e2e/fixtures/split-fails.script -e sh 2>"$got-fails.log"
status=$?
said=$(cat "$got-fails.log")
rm -f "$got-fails.log"
if [ "$status" -ne 0 ] ||
    [ "$said" != "miniterm: cannot split the tab: cannot run /no/such/shell: No such file or directory" ]; then
    echo "with a shell that is not there, miniterm exited with status $status and said:"
    echo "$said" | sed 's/^/    | /'
    result=1
fi
exit $result

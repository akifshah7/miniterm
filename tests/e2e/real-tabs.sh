#!/bin/sh
# Run on a virtual display (tools/headless). tabs.script puts its keys and
# clicks into miniterm's event queue and reads the window from miniterm's
# memory. Here they come the whole way, from the display's keyboard and
# mouse (xdotool), and the window is looked at on the display:
#   - Ctrl+Shift+T opens a tab, and a photograph of the window (xwd) with
#     two tabs is the picture miniterm saved, tab bar and all;
#   - Ctrl+Tab and Ctrl+Shift+Tab go from tab to tab, and so does a click
#     on a tab in the bar;
#   - a double click on a word below the bar selects that word, which
#     another program reads from the primary selection: the cells are
#     where the picture shows them, a row further down than without a bar;
#   - the shell of a new tab is given its terminal and no other descriptor
#     of miniterm's, which by then has a window and threads;
#   - closing the window ends the shells of both tabs;
#   - when the shell for a new tab cannot be run, miniterm says so and the
#     window stays as it was.
build=${BUILD:-build}
mkdir -p scratch/e2e
got=scratch/e2e/real-tabs
rm -f "$got"-* "$got".png

PS1='$ ' SHELL=/bin/sh "$build"/miniterm -g 60x10 \
    --script tests/e2e/fixtures/real-tabs.script -e sh &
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
xdotool key ctrl+shift+t
saved opened "Ctrl+Shift+T did not open a second tab with a prompt in it"
run 'echo second tab'
saved typed "what was typed did not arrive in the second tab"

# The window on the display is the picture miniterm saved: 60 by 9 cells
# of 8x16 under a bar of 16, 2 pixels around the cells, 6 for the
# scrollbar.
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
# The bar is in it: the top row of pixels is not all one colour, as it is
# without a bar, where it is the empty border.
if [ "$(convert "$got.png" -crop 490x1+0+0 +repage -format '%k' info:)" -lt 2 ]; then
    echo "the picture has no tab bar in its top row"
    result=1
fi

xdotool key ctrl+Tab
saved next "Ctrl+Tab did not go to the first tab"
xdotool key ctrl+shift+Tab
saved previous "Ctrl+Shift+Tab did not go back to the second tab"
# The bar is the top 16 rows of pixels, and each tab has half its width.
xdotool mousemove --window "$window" 100 8 click 1
saved clicked "a click on the first tab did not bring it to the front"
xdotool mousemove --window "$window" 400 8 click 1
saved back "a click on the second tab did not bring it to the front"

# The word "second" is in the second row of the grid, below the bar: the
# middle of its third letter is 2 + 2 * 8 + 4 pixels in and 16 + 2 + 16 + 8
# down. Without the bar counted, that place would be the row below.
xdotool mousemove --window "$window" 22 42 click --repeat 2 --delay 60 1
holds_second() {
    [ "$("$build"/x-selection get primary 2>/dev/null)" = second ]
}
if ! wait_for holds_second; then
    echo "a double click on 'second' selected: '$("$build"/x-selection get primary 2>&1)'"
    result=1
fi

# What the new tab's shell has open: its terminal, the list being written,
# and nothing of miniterm's.
run "ls -l /proc/\$\$/fd > $got-fds.txt"
wait_for test -s "$got-fds.txt" || give_up "the second tab's shell did not list its descriptors"
if grep -v -e '^total' -e ' -> /dev/pts/' -e ' -> /dev/tty$' -e "$got-fds.txt\$" "$got-fds.txt"; then
    echo "the shell of the new tab was handed these descriptors besides its terminal"
    result=1
fi

xdotool key ctrl+d
saved closed "Ctrl+D in the second tab did not close it"
xdotool key ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    result=1
fi
[ "$result" -eq 0 ] || exit 1
rm -f "$got"-* "$got".png

# Closing the window with two tabs open. No script this time: each shell
# writes its process number, and neither may outlive the window.
PS1='$ ' SHELL=/bin/sh "$build"/miniterm -g 60x10 -e sh &
miniterm=$!
find_window
run "echo \$\$ > $got-first.txt"
wait_for test -s "$got-first.txt" || give_up "the first tab's shell did not answer"
xdotool key ctrl+shift+t
run "echo \$\$ > $got-second.txt"
wait_for test -s "$got-second.txt" || give_up "nothing answered after Ctrl+Shift+T"
first=$(cat "$got-first.txt")
second=$(cat "$got-second.txt")
rm -f "$got"-*
if [ "$first" = "$second" ] || ! kill -0 "$first" 2>/dev/null || ! kill -0 "$second" 2>/dev/null; then
    give_up "there should be two shells running, one in each tab (pids: '$first' '$second')"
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

# A shell that is not there. The script in the window presses Ctrl+Shift+T
# and then has the first tab's shell say that it still has ten rows.
PS1='$ ' SHELL=/no/such/shell "$build"/miniterm -g 40x10 \
    --script tests/e2e/fixtures/tab-fails.script -e sh 2>"$got-fails.log"
status=$?
said=$(cat "$got-fails.log")
rm -f "$got-fails.log"
if [ "$status" -ne 0 ] ||
    [ "$said" != "miniterm: cannot open a new tab: cannot run /no/such/shell: No such file or directory" ]; then
    echo "with a shell that is not there, miniterm exited with status $status and said:"
    echo "$said" | sed 's/^/    | /'
    result=1
fi
exit $result

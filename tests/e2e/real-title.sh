#!/bin/sh
# Run on a virtual display (tools/headless). title.script asks miniterm
# what its window is called; here another program asks the display, as a
# window manager or a task bar would: tools/window-title.c reads the two
# properties a title is kept in, and both have to hold it. bash is given
# the prompt that Debian's and Ubuntu's ~/.bashrc give it in an xterm,
# which names the window "user@host: folder", typed with real key presses.
PS1='$ ' "${BUILD:-build}"/miniterm -g 100x10 -e bash --norc --noprofile &
miniterm=$!
. tests/e2e/lib.sh

# find_window looks for a window called miniterm: no program has named
# it yet.
find_window

names() {
    "${BUILD:-build}"/window-title "$window" 2>&1
}
called() {
    [ "$(names)" = "WM_NAME $1
_NET_WM_NAME $1" ]
}
# expect_title TITLE: waits until the display has that for both names.
expect_title() {
    wait_for called "$1" || give_up "the window should be called '$1'; the display has:
$(names)"
}
run() {
    xdotool type --delay 5 "$1"
    xdotool key Return
}

expect_title miniterm

# bash writes the title with every prompt: the user, the host up to its
# first dot, and the folder.
me="$(id -un)@$(uname -n | cut -d. -f1)"
run "PS1='\\[\\e]0;\\u@\\h: \\w\\a\\]\\\$ '"
expect_title "$me: $(pwd)"
run 'cd tests'
expect_title "$me: $(pwd)/tests"

# With a prompt that names nothing, a title a command sets stays. This one
# has an e with an accent and a euro sign in it, as UTF-8.
run "PS1='\$ '"
run "printf '\\033]2;caf\\303\\251 \\342\\202\\254\\033\\\\'"
expect_title 'café €'

# An empty title, and the window goes by its own name again.
run "printf '\\033]2;\\007'"
expect_title miniterm

xdotool key ctrl+d
wait "$miniterm"
status=$?
if [ "$status" -ne 0 ]; then
    echo "miniterm exited with status $status"
    exit 1
fi

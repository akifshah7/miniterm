#!/bin/sh
# Mistakes on the command line. Each must end at once with a message that
# names the problem and a nonzero exit status: no window, no hang. There is
# deliberately no display here, so a mistake that got as far as opening a
# window would fail with a different message.
cd "$(dirname "$0")/.." || exit 1
unset DISPLAY WAYLAND_DISPLAY
BUILD=${BUILD:-build}
work=scratch/cli
mkdir -p "$work/home" "$work/folder"
HOME=$PWD/$work/home
export HOME
failed=0
hint="Try 'miniterm --help'."

# check NAME STATUS MESSAGE ARGS...: runs miniterm with ARGS and compares its
# exit status and everything it wrote to stderr.
check() {
    name=$1 want_status=$2 want_message=$3
    shift 3
    message=$(timeout 10 "$BUILD"/miniterm "$@" 2>&1 >/dev/null)
    status=$?
    if [ "$status" = "$want_status" ] && [ "$message" = "$want_message" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name"
        echo "  expected status $want_status: $want_message"
        echo "  got status $status: $message"
        failed=1
    fi
}

usage() { # NAME MESSAGE ARGS...
    name=$1 message=$2
    shift 2
    check "$name" 2 "miniterm: $message
$hint" "$@"
}

script() { # NAME MESSAGE CONTENTS: a script file with a mistake in it
    printf '%s\n' "$3" >"$work/bad.script"
    check "$1" 1 "miniterm: $work/bad.script:$2" --script "$work/bad.script"
}

size="It takes COLSxROWS, each from 1 to 1000, for example -g 80x24"
usage "-g banana" "-g banana: not a size. $size" -g banana
usage "-g 80x" "-g 80x: not a size. $size" -g 80x
usage "-g 0x24" "-g 0x24: not a size. $size" -g 0x24
usage "-g 80x24x3" "-g 80x24x3: not a size. $size" -g 80x24x3
usage "-g 5000x10" "-g 5000x10: not a size. $size" -g 5000x10
usage "-g without a value" "-g needs a size, for example -g 80x24" -g
usage "--scale banana" "--scale banana: not a whole number from 1 to 8" --scale banana
usage "--scale 0" "--scale 0: not a whole number from 1 to 8" --scale 0
usage "--script without a value" "--script needs the name of a script file" --script
usage "-e without a command" "-e needs a command to run" -e
usage "unknown option" "unknown option --bogus" --bogus
usage "stray argument" "unexpected argument top (to run a command, use -e top)" top

check "-e nosuchcommand" 1 \
    "miniterm: cannot run nosuchcommand: No such file or directory" -e nosuchcommand
check "-e a folder" 1 \
    "miniterm: cannot run $work/folder: Permission denied" -e "$work/folder"

check "script file that is not there" 1 \
    "miniterm: cannot read script $work/tpyo.script: No such file or directory" \
    --script "$work/tpyo.script"
check "script file that is a folder" 1 \
    "miniterm: cannot read script $work/folder: Is a directory" --script "$work/folder"
: >"$work/bad.script"
check "empty script" 1 "miniterm: $work/bad.script: the script has no commands" \
    --script "$work/bad.script"
script "misspelt command" '2: unknown command "tpye"' 'expect $
tpye ls'
script "misspelt key" '1: unknown key "Entr"' 'key ctrl+c Entr'
script "wait without a number" '3: wait needs a number of milliseconds, not "a bit"' '# comment

wait a bit'
script "resize without rows" '1: resize needs two numbers, for example resize 100 30' \
    'resize 100'
script "expect-cursor without a column" \
    '1: expect-cursor needs two numbers, for example expect-cursor 3 1' 'expect-cursor 3'
script "repeat without a command" \
    '1: repeat needs a count and a command, for example repeat 3 key Tab' 'repeat 3'
script "repeat of a misspelt command" '1: unknown command "tpye"' 'repeat 2 tpye x'
script "wheel-up without a number" '1: wheel-up needs a number of notches, not "a lot"' \
    'wheel-up a lot'
script "expect-scrolled without a number" \
    '1: expect-scrolled needs a number of lines, not "up"' 'expect-scrolled up'
script "scrollbar-drag without a row" '1: scrollbar-drag needs the number of a row, not "up"' \
    'scrollbar-drag up'
script "shift-click without a column" \
    '1: shift-click needs two numbers, for example shift-click 3 1' 'shift-click 3'
script "set-clipboard without a text" '1: set-clipboard needs something after it' \
    'set-clipboard'
script "click without a column" '1: click needs two numbers, for example click 3 1' 'click 3'
script "drag without an end" \
    '2: drag needs the row and column of two cells, for example drag 3 1 4 20' 'expect $
drag 3 1'
script "drag to row 0" \
    '1: drag-start needs the row and column of two cells, for example drag-start 3 1 4 20' \
    'drag-start 3 1 0 20'
script "drag-end with extra" '1: drag-end takes nothing after it' 'drag-end 3 1'
script "selection without a file" '1: selection needs something after it' 'selection'
script "expect without text" '1: expect needs something after it' 'expect'
script "wait-exit with extra" '1: wait-exit takes nothing after it' 'wait-exit now'
script "expect-title without a text" '1: expect-title needs something after it' 'expect-title'
script "expect-tabs without a number" '1: expect-tabs needs a number of tabs, not "two"' \
    'expect-tabs two'
script "tab-click without a number" '1: tab-click needs the number of a tab, not "first"' \
    'tab-click first'
script "expect-tab-name without a name" \
    '1: expect-tab-name needs the number of a tab and its name, for example expect-tab-name 2 sh' \
    'expect-tab-name 2'
script "expect-panes without a number" '1: expect-panes needs a number of panes, not "two"' \
    'expect-panes two'
script "pane-click without a number" '1: pane-click needs the number of a pane, not "left"' \
    'pane-click left'
script "expect-pane without a number" '1: expect-pane needs the number of a pane, not ""' \
    'expect-pane'

# No display: nothing is wrong with the command line, but there is nowhere
# to open the window. miniterm must say so and fail, not run the command
# where nobody sees it. The window system's libraries may write lines of
# their own before miniterm's.
message=$(timeout 10 "$BUILD"/miniterm -e true 2>&1 >/dev/null)
status=$?
want="miniterm: cannot open a window: there is no display to open it on (DISPLAY is not set, or its display cannot be reached)"
if [ "$status" = 1 ] && [ "$(printf '%s\n' "$message" | tail -1)" = "$want" ]; then
    echo "ok   no display"
else
    echo "FAIL no display"
    echo "  expected status 1: $want"
    echo "  got status $status: $message"
    failed=1
fi

# The one thing here that is not a mistake.
if [ "$(timeout 10 "$BUILD"/miniterm --help 2>&1 | head -1)" = \
    "usage: miniterm [options] [-e command [args...]]" ]; then
    echo "ok   --help"
else
    echo "FAIL --help"
    failed=1
fi

rm -rf "$work"
exit $failed

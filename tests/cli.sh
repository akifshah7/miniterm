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
script "expect without text" '1: expect needs something after it' 'expect'
script "wait-exit with extra" '1: wait-exit takes nothing after it' 'wait-exit now'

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

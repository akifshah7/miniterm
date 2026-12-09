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
usage "--record without a value" "--record needs the name of a file to write the session to" \
    --record
usage "--replay without a value" "--replay needs the name of a file made by --record" --replay
alone="it opens no window and runs nothing, and the size is in the file"
usage "--replay with -g" "--replay takes no other option but --until and --bytes, and -g was given: $alone" \
    --replay "$work/x.session" -g 80x24
usage "--replay after --script" "--replay takes no other option but --until and --bytes, and --script was given: $alone" \
    --script "$work/x.script" --replay "$work/x.session"
usage "--replay with --record" "--replay takes no other option but --until and --bytes, and --record was given: $alone" \
    --replay "$work/x.session" --record "$work/y.session"
usage "--until without a value" "--until needs a number of seconds, for example --until 12.5" \
    --replay "$work/x.session" --until
seconds="It takes the seconds into the recording at which to stop, for example --until 12.5"
usage "--until soon" "--until soon: not a number of seconds. $seconds" \
    --replay "$work/x.session" --until soon
usage "--until -1" "--until -1: not a number of seconds. $seconds" \
    --until -1 --replay "$work/x.session"
usage "--until 1.5s" "--until 1.5s: not a number of seconds. $seconds" \
    --replay "$work/x.session" --until 1.5s
usage "--until ." "--until .: not a number of seconds. $seconds" \
    --replay "$work/x.session" --until .
usage "--until without --replay" \
    "--until goes with --replay: it says how far into a recording to replay it" --until 3
usage "--until with --record" \
    "--until goes with --replay: it says how far into a recording to replay it" \
    --record "$work/y.session" --until 3
usage "--bytes without a value" "--bytes needs a number of bytes, for example --bytes 300" \
    --replay "$work/x.session" --bytes
count="It takes how many bytes of output to go on for, for example --bytes 300"
usage "--bytes many" "--bytes many: not a number of bytes. $count" \
    --replay "$work/x.session" --bytes many
usage "--bytes -1" "--bytes -1: not a number of bytes. $count" \
    --replay "$work/x.session" --bytes -1
usage "--bytes 1.5" "--bytes 1.5: not a number of bytes. $count" \
    --bytes 1.5 --replay "$work/x.session"
usage "--bytes without --replay" \
    "--bytes goes with --replay: it says how far into a recording to replay it" --bytes 3
usage "--replay with -e" "--replay takes no other option but --until and --bytes, and -e was given: $alone" \
    --replay "$work/x.session" -e top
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

# A recording that cannot be written is said before any window opens.
check "--record to a folder" 1 "miniterm: cannot write $work/folder: Is a directory" \
    --record "$work/folder" -e true
check "--record in a folder that is not there" 1 \
    "miniterm: cannot write $work/nowhere/x.session: No such file or directory" \
    --record "$work/nowhere/x.session" -e true
check "--record on a full disk" 1 "miniterm: cannot write /dev/full: No space left on device" \
    --record /dev/full -e true

# --replay needs no display, and there is none here. replay NAME STATUS
# MESSAGE SCREEN CONTENTS: a session file with CONTENTS is replayed; the
# exit status, what is said and the screen that is printed are compared.
# Anything after CONTENTS goes to miniterm after the file.
replay() {
    printf "$5" >"$work/x.session"
    name=$1 want_status=$2 want_message=$3 want_screen=$4
    shift 5
    screen=$(timeout 10 "$BUILD"/miniterm --replay "$work/x.session" "$@" 2>"$work/replay.log")
    status=$?
    message=$(cat "$work/replay.log")
    if [ "$status" = "$want_status" ] && [ "$message" = "$want_message" ] &&
        [ "$screen" = "$want_screen" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name"
        echo "  expected status $want_status: $want_message"
        echo "  got status $status: $message"
        echo "  expected the screen:"
        printf '%s\n' "$want_screen" | sed 's/^/    | /'
        echo "  got:"
        printf '%s\n' "$screen" | sed 's/^/    | /'
        failed=1
    fi
}
head='miniterm session 1\nsize 0 12 3\n'
replay "replay: the screen at the end, as text" 0 "" "two
ththe third
\$ now" "${head}out 5 10\none\\r\\ntwo\\r\\n\nout 9 9\nthree\\r\\n\$ \nout 30 24\n\\033[2;3Hthe third\\033[3;3Hnow\n"
replay "replay: the sizes the terminal had" 0 "" "ab
cd" "${head}size 4 2 2\nout 5 4\nabcd\n"
replay "replay: a recording that was cut short" 1 \
    "miniterm: $work/x.session ends in the middle of record 3: the recording was cut short, and the screen is as far as it goes" \
    "one
two
tw" "${head}out 5 10\none\\r\\ntwo\\r\\n\nout 9 9\ntw"
replay "replay: a file that is not a recording" 1 \
    "miniterm: $work/x.session is not a session recorded with --record (it does not begin with \"miniterm session 1\")" \
    "" 'echo hello\n'
replay "replay: a recording in a later format" 1 \
    "miniterm: $work/x.session was recorded in session format 7; this miniterm reads format 1" \
    "" 'miniterm session 7\nsize 0 12 3\n'
replay "replay: a recording with something else in it" 1 \
    "miniterm: $work/x.session: record 2 is not one this miniterm knows: \"paint 5 red\"" \
    "" "${head}paint 5 red\n"
replay "replay: an empty recording" 1 \
    "miniterm: $work/x.session ends before the size of its terminal: nothing was recorded" \
    "" 'miniterm session 1\n'

# Stopped part way. The session: "one" at 1.5 seconds, the terminal two
# columns wide at 2 seconds, "two" at 2.25, which no longer fits in a
# row, and the last of it at 61.007.
timed="${head}out 1500 5\none\\r\\n\nsize 2000 2 3\nout 2250 3\ntwo\nout 61007 1\n!\n"
replay "replay --until: before anything was printed" 0 "" "" "$timed" --until 1.499
replay "replay --until: at the moment of a record" 0 "" "one" "$timed" --until 1.5
replay "replay --until: whole seconds" 0 "" "on" "$timed" --until 2
replay "replay --until: between two records" 0 "" "on
tw
o" "$timed" --until 2.25999
replay "replay --until: seconds from the point on, and --until first" 0 "" "on
tw
o" "$timed" --until .9 --until 3.
replay "replay --until: at the last record" 0 "" "on
tw
o!" "$timed" --until 61.007
replay "replay --until: later than the last record" 0 \
    "miniterm: $work/x.session has nothing after 61.007 seconds: this is its last screen" "on
tw
o!" "$timed" --until 3600
replay "replay --until: before the place where the recording was cut short" 0 "" "one" \
    "${head}out 1500 5\none\\r\\n\nout 2250 9\ntw" --until 2
replay "replay --until: on to the place where it was cut short" 1 \
    "miniterm: $work/x.session ends in the middle of record 3: the recording was cut short, and the screen is as far as it goes" \
    "one
tw" "${head}out 1500 5\none\\r\\n\nout 2250 9\ntw" --until 2.25

# Stopped after a number of bytes, inside a record. The session: a line
# that is drawn in two records at the same time, with a colour, a move of
# the cursor and an accented letter in it, then a smaller terminal, then
# one more letter.
drawn="${head}out 1500 9\none\\r\\ntwo \nout 1500 20\nth\\033[31mr\\303\\251e\\033[1;1HONE\nsize 2000 4 3\nout 2250 1\n!\n"
replay "replay --bytes: none, from the start" 0 "" "" "$drawn" --bytes 0
replay "replay --bytes: in the middle of the first record" 0 "" "one
t" "$drawn" --bytes 6
replay "replay --bytes: on into the second record" 0 "" "one
two th" "$drawn" --bytes 11
replay "replay --bytes: inside an escape sequence, which has done nothing yet" 0 "" "one
two th" "$drawn" --bytes 15
replay "replay --bytes: after the first byte of a character" 0 "" "one
two thr" "$drawn" --bytes 18
replay "replay --bytes: after its second" 0 "" "one
two thré" "$drawn" --bytes 19
replay "replay --bytes: a line half drawn over" 0 "" "ONe
two thrée" "$drawn" --bytes 28
replay "replay --bytes: the end of a record, and not the size after it" 0 "" "ONE
two thrée" "$drawn" --bytes 29
replay "replay --bytes: the size that comes before the last of them" 0 "" "ONE!
two" "$drawn" --bytes 30
replay "replay --bytes: more than there are" 0 \
    "miniterm: $work/x.session has only 30 bytes of output: this is its last screen" "ONE!
two" "$drawn" --bytes 31
replay "replay --bytes after --until: counted from the stop" 0 "" "one
two th" "$drawn" --until 1.499 --bytes 11
replay "replay --bytes after --until: into the record after the stop" 0 "" "ONE!
two" "$drawn" --bytes 1 --until 1.5
replay "replay --bytes after --until: none is the stop itself" 0 "" "ONE
two thrée" "$drawn" --until 1.5 --bytes 0
replay "replay --bytes after --until: more than there are after it" 0 \
    "miniterm: $work/x.session has only 1 bytes of output after 2.000 seconds: this is its last screen" \
    "ONE!
two" "$drawn" --until 2 --bytes 5
replay "replay --bytes after --until: none after it" 0 \
    "miniterm: $work/x.session has nothing after 2.250 seconds: this is its last screen" "ONE!
two" "$drawn" --until 2.25 --bytes 5
replay "replay --bytes: no output at all" 0 \
    "miniterm: $work/x.session has no output: this is its last screen" "" "$head" --bytes 5
replay "replay --bytes: as far as a recording that was cut short has them" 0 "" "one
tw" "${head}out 1500 5\none\\r\\n\nout 2250 9\ntw" --bytes 7
replay "replay --bytes: a byte more than it has" 1 \
    "miniterm: $work/x.session ends in the middle of record 3: the recording was cut short, and the screen is as far as it goes" \
    "one
tw" "${head}out 1500 5\none\\r\\n\nout 2250 9\ntw" --bytes 8
check "replay of a file that is not there" 1 \
    "miniterm: cannot read $work/no.session: No such file or directory" --replay "$work/no.session"
check "replay of a folder" 1 "miniterm: cannot read $work/folder: Is a directory" \
    --replay "$work/folder"

# The conformance suite's runner: a case whose screen is not the one the
# terminal ends with must fail the run and show both, and a file that is
# not cases must be said with its line. suite NAME STATUS FIRST-LINE
# CONTENTS: the runner is given a file with CONTENTS; its exit status and
# the first line it prints, to either place, are compared.
suite() {
    printf "$4" >"$work/x.txt"
    line=$(timeout 10 "$BUILD"/conformance "$work/x.txt" 2>&1 | head -1)
    timeout 10 "$BUILD"/conformance "$work/x.txt" >/dev/null 2>&1
    status=$?
    if [ "$status" = "$2" ] && [ "$line" = "$3" ]; then
        echo "ok   $1"
    else
        echo "FAIL $1"
        echo "  expected status $2: $3"
        echo "  got status $status: $line"
        failed=1
    fi
}
suite "conformance: a case that passes" 0 "ok   x: 1 cases" \
    'case: up\nin: a\\r\\nb\\e[A\nin: X\nscreen:\n|aX  |\n|b   |\n'
suite "conformance: a screen that is not the terminal's" 1 "FAIL $work/x.txt:2: up" \
    '# one\ncase: up\nin: a\\r\\nb\\e[AX\nscreen:\n|a   |\n|bX  |\n'
suite "conformance: only the blanks at the end of a row do not count" 1 \
    "FAIL $work/x.txt:1: blanks" 'case: blanks\nin: \\sX\nscreen:\n|X   |\n'
suite "conformance: a second case that fails after one that passes" 1 \
    "FAIL $work/x.txt:5: two" \
    'case: one\nin: X\nscreen:\n|X |\ncase: two\nin: X\nscreen:\n| X|\n'
suite "conformance: a case without a screen" 2 \
    "$work/x.txt:3: the case \"one\" (line 1) has no screen" 'case: one\nin: X\ncase: two\n'
suite "conformance: rows of two widths" 2 \
    "$work/x.txt:5: this row is 3 cells wide and the ones above it 4" \
    'case: one\nin: X\nscreen:\n|X   |\n|   |\n'
suite "conformance: a row without its second bar" 2 \
    "$work/x.txt:4: a row of the screen is written between two bars: |like this |" \
    'case: one\nin: X\nscreen:\n|X   \n'
suite "conformance: an escape that is not known" 2 \
    "$work/x.txt:2: \\q is not known: there are \\e \\n \\r \\t \\b \\a \\s \\\\ and \\xHH" \
    'case: one\nin: \\q\nscreen:\n|X|\n'
suite "conformance: \\x without two digits" 2 \
    "$work/x.txt:2: \\x needs two hexadecimal digits, as in \\x1b" \
    'case: one\nin: \\x1\nscreen:\n|X|\n'
suite "conformance: something before the first case" 2 \
    "$work/x.txt:1: expected \"case: NAME\" before anything else" 'in: X\n'
suite "conformance: a file with no cases" 2 "$work/x.txt:1: there are no cases in this file" \
    '# nothing\n'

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

# The two things here that are not mistakes.
if [ "$(timeout 10 "$BUILD"/miniterm --help 2>&1 | head -1)" = \
    "usage: miniterm [options] [-e command [args...]]" ]; then
    echo "ok   --help"
else
    echo "FAIL --help"
    failed=1
fi

# The version is said one way: by --version, and --help names the same one.
version=$(timeout 10 "$BUILD"/miniterm --version 2>&1)
status=$?
if [ "$status" = 0 ] && [ "$version" = "miniterm 1.0.0" ] &&
    timeout 10 "$BUILD"/miniterm --help | grep -qF "print \"$version\""; then
    echo "ok   --version"
else
    echo "FAIL --version"
    echo "  expected status 0: miniterm 1.0.0, and the same in --help"
    echo "  got status $status: $version"
    failed=1
fi

rm -rf "$work"
exit $failed

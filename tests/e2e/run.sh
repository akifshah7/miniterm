#!/bin/sh
# End-to-end tests. Each tests/e2e/NAME.script drives the real program, in a
# real window on a virtual display. It runs sh in a window of 40 columns by
# 10 rows unless the script has "# shell: COMMAND" or "# window: COLSxROWS"
# lines. The shell gets an empty home folder (see tools/headless). Every screen
# text the script saves as scratch/e2e/NAME*.txt must match the file
# tests/e2e/NAME*.expected, and every picture must be a readable PNG.
#
#     tests/e2e/run.sh              run every script
#     tests/e2e/run.sh NAME...      run some
#     KEEP=1 tests/e2e/run.sh ...   leave what was saved in scratch/e2e/
#
# What a failing test saved always stays there for a look. A script may also
# save scratch/e2e/unchecked-NAME-*: screens whose contents cannot be known
# in advance, such as random bytes. Those are kept with KEEP=1 and compared
# with nothing.
#
# After the scripts come checks that need more than a script: real key
# presses, a look at the window itself, a resize from outside. Each is a
# helper in this folder, run on a virtual display of its own.
cd "$(dirname "$0")/../.." || exit 1
BUILD=${BUILD:-build} # where the program was built; scripts may use it too
export BUILD
out=scratch/e2e
mkdir -p "$out"
failed=0

fail() {
    echo "FAIL $1: $2"
    failed=1
}

# Compares what the script NAME saved with what it should have saved.
check_saved() {
    for expected in tests/e2e/"$1".expected tests/e2e/"$1"-*.expected; do
        [ -e "$expected" ] || continue
        saved=$out/$(basename "$expected" .expected).txt
        diff -u "$expected" "$saved" || return 1
    done
    for saved in "$out/$1".txt "$out/$1"-*.txt; do
        [ -e "$saved" ] || continue
        if [ ! -e "tests/e2e/$(basename "$saved" .txt).expected" ]; then
            echo "$saved has no .expected file to compare with"
            return 1
        fi
    done
    for picture in "$out/$1".png "$out/$1"-*.png; do
        [ -e "$picture" ] || continue
        if [ "$(convert "$picture" -format '%m' info: 2>/dev/null)" != PNG ]; then
            echo "$picture is not a readable PNG"
            return 1
        fi
    done
}

if [ $# -eq 0 ]; then
    set -- $(ls tests/e2e/*.script | sed 's|.*/||; s|\.script$||')
    run_window_checks=yes
fi

for name; do
    rm -f "$out/$name".* "$out/$name"-* "$out/unchecked-$name"-*
    size=$(sed -n 's/^# window: *//p' "tests/e2e/$name.script")
    shell=$(sed -n 's/^# shell: *//p' "tests/e2e/$name.script")
    if ! PS1='$ ' tools/headless "$BUILD"/miniterm -g "${size:-40x10}" \
        --script "tests/e2e/$name.script" -e ${shell:-sh} >"$out/$name.log" 2>&1; then
        fail "$name" "the script did not run to its end"
        cat "$out/$name.log"
    elif ! check_saved "$name"; then
        fail "$name" "what was saved is not what was expected"
    else
        echo "ok   $name"
        [ -n "${KEEP:-}" ] || rm -f "$out/$name".* "$out/$name"-* "$out/unchecked-$name"-*
    fi
done

if [ -n "${run_window_checks:-}" ]; then
    # Without a script: the window must close by itself when the program in
    # it exits, long before the time limit.
    if tools/headless -t 20 "$BUILD"/miniterm -e sh -c 'echo bye; sleep 0.5' >"$out/exit.log" 2>&1; then
        echo "ok   closes when the shell exits"
        rm -f "$out/exit.log"
    else
        fail "exit" "the window did not close when the shell exited"
    fi

    # Ctrl+D from a real key event, without a script: the shell exits and
    # the window goes away.
    if tools/headless -t 20 tests/e2e/ctrl-d.sh >"$out/ctrl-d.log" 2>&1; then
        echo "ok   Ctrl+D closes the window"
        rm -f "$out/ctrl-d.log"
    else
        fail "Ctrl+D" "see below"
        cat "$out/ctrl-d.log"
    fi

    # A WM_DELETE_WINDOW message sent straight to the window: miniterm must
    # exit cleanly and take the shell and its command along. Not a click on
    # a close button; see tests/e2e/wm-delete.sh.
    if tools/headless -t 20 tests/e2e/wm-delete.sh >"$out/wm-delete.log" 2>&1; then
        echo "ok   WM_DELETE_WINDOW message (sent directly, no close button clicked)"
        rm -f "$out/wm-delete.log"
    else
        fail "WM_DELETE_WINDOW message" "see below"
        cat "$out/wm-delete.log"
    fi

    # More checks that need something a script cannot do: see the top of
    # each helper.
    window_check() { # LABEL HELPER [ARGS...]
        label=$1
        shift
        if tools/headless -t 40 "$@" >"$out/window-check.log" 2>&1; then
            echo "ok   $label"
            rm -f "$out/window-check.log"
        else
            fail "$label" "see below"
            cat "$out/window-check.log"
        fi
    }
    window_check "default shell: SHELL is run when there is no -e" tests/e2e/default-shell.sh
    window_check "the window on the display shows the saved picture" tests/e2e/window-picture.sh 1
    window_check "the same with --scale 2, twice the size" tests/e2e/window-picture.sh 2
    window_check "resize from outside (xdotool, no window manager)" tests/e2e/outside-resize.sh
    window_check "real key presses: editing keys, Alt, Ctrl with symbols and digits" \
        tests/e2e/real-keys.sh
fi

rmdir "$out" 2>/dev/null
exit $failed

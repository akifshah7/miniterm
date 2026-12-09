#!/bin/sh
# A second opinion. Replays the key presses of tests/e2e/NAME.script into the
# same shell running inside tmux, which has a terminal emulator of its own,
# and compares tmux's screen at every "text" step with our NAME*.expected
# files. tmux also has to pass every expect, expect-row and expect-cursor.
#
#     tests/e2e/tmux-reference.sh NAME...
#
# This is not part of "make check": it shows that two independently written
# emulators agree, and what they disagree on depends on the tmux version.
# Scripts that resize the window are not supported, because tmux re-wraps
# text when its width changes and miniterm does not yet.
#
# tmux runs on its own socket with an empty home folder, both in scratch/.
cd "$(dirname "$0")/../.." || exit 1
root=$PWD
failed=0

for name; do
    script=tests/e2e/$name.script
    work=$root/scratch/tmux-$name
    rm -rf "$work"
    mkdir -p "$work/home"
    size=$(sed -n 's/^# window: *//p' "$script")
    size=${size:-40x10}
    shell=$(sed -n 's/^# shell: *//p' "$script")
    t() {
        HOME=$work/home TMUX= tmux -S "$work/socket" -f /dev/null "$@"
    }
    t set-option -g status off \; new-session -d -x "${size%x*}" -y "${size#*x}" \
        "exec env TERM=xterm-256color PS1='\$ ' HISTFILE=/dev/null ENV= ${shell:-sh}" || exit 1

    # waits until the command given as arguments succeeds
    until_true() {
        tries=0
        until "$@"; do
            tries=$((tries + 1))
            if [ "$tries" -gt 250 ]; then
                return 1
            fi
            sleep 0.02
        done
    }
    # -J: a line that wraps is one line, as it is to miniterm's "expect".
    has_text() { t capture-pane -p -J | grep -qF -- "$1"; }
    has_row() { t capture-pane -p | grep -qFx -- "$1"; }
    cursor_at() {
        # tmux counts from 0, and one past the last column while a wrap is owed
        [ "$(t display-message -p '#{cursor_y} #{cursor_x} #{pane_width}' |
            awk '{ x = $2 + 1; if (x > $3) x = $3; print $1 + 1, x }')" = "$1" ]
    }

    problem=
    number=0
    while IFS= read -r line && [ -z "$problem" ]; do
        number=$((number + 1))
        case $line in '' | '#'*) continue ;; esac
        word=${line%% *}
        arg=
        case $line in *' '*) arg=${line#* } ;; esac
        case $word in
        type) t send-keys -l -- "$arg" ;;
        line)
            t send-keys -l -- "$arg"
            t send-keys Enter
            ;;
        key)
            for key in $arg; do
                case $key in
                Backspace) key=BSpace ;;
                Delete) key=DC ;;
                ctrl+?) key=C-${key#ctrl+} ;;
                Enter | Tab | Escape | Space | Up | Down | Left | Right | Home | End) ;;
                # these scroll miniterm's own view, which tmux has no part in
                shift+PageUp | shift+PageDown) continue ;;
                *) problem="key $key is not known to this script" ;;
                esac
                t send-keys "$key"
            done
            ;;
        wait | settle) sleep "$(awk "BEGIN { print $arg / 1000 + 0.1 }")" ;;
        expect) until_true has_text "$arg" || problem="tmux never showed: $arg" ;;
        expect-row) until_true has_row "$arg" || problem="tmux never showed the row: $arg" ;;
        expect-cursor)
            until_true cursor_at "$arg" || problem="tmux's cursor never got to $arg"
            ;;
        text)
            saved=$work/$(basename "$arg" .txt)
            t capture-pane -p >"$saved.tmux"
            # compare without the empty rows at the bottom
            awk '{ rows[NR] = $0 } /./ { last = NR } END { for (i = 1; i <= last; i++) print rows[i] }' \
                "$saved.tmux" >"$saved.tmux.trimmed"
            awk '{ rows[NR] = $0 } /./ { last = NR } END { for (i = 1; i <= last; i++) print rows[i] }' \
                "tests/e2e/$(basename "$arg" .txt).expected" >"$saved.ours.trimmed"
            if ! diff -u "$saved.ours.trimmed" "$saved.tmux.trimmed"; then
                problem="tmux's screen differs from $(basename "$arg" .txt).expected"
            fi
            ;;
        png | cells | timeout | scrollback | wheel-up | wheel-down | expect-scrolled) ;;
        wait-exit) break ;;
        *) problem="the $word command is not supported here" ;;
        esac
    done <"$script"

    if [ -n "$problem" ]; then
        echo "DIFFERENT $name, line $number: $problem"
        t capture-pane -p | sed 's/^/    | /'
        failed=1
    else
        echo "same $name"
    fi
    t kill-server 2>/dev/null
    until_true sh -c "! pgrep -f 'tmux -S $work/socket' >/dev/null"
    rm -rf "$work"
done
exit $failed

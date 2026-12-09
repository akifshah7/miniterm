#!/bin/sh
# A second opinion on the cases. Gives the bytes of each case to tmux, which
# has a terminal emulator of its own, in a pane of the case's size, and
# compares the screen tmux ends up with to the screen the case says.
#
#     tests/conformance/tmux.sh              every case
#     tests/conformance/tmux.sh FILE...      the cases of these files
#
# This is not part of "make check". The screens in the cases are what the
# codes are to do in xterm; there is no xterm on the development machine,
# and tmux is the other terminal that is. Where tmux shows another screen,
# either the case is wrong or tmux does it differently, which has to be
# looked at case by case; what it differs in depends on its version.
#
# tmux runs on its own socket with an empty home folder, both in scratch/.
cd "$(dirname "$0")/../.." || exit 1
build=${BUILD:-build}
work=$PWD/scratch/conformance-tmux
rm -rf "$work"
mkdir -p "$work/home" "$work/cases"
"$build"/conformance --dump "$work/cases" "$@" || exit 2

t() {
    HOME=$work/home TMUX= tmux -S "$work/socket" -f /dev/null "$@"
}
same=0
differ=0
while read -r id cols rows where name; do
    # The pane's terminal is made raw first: left as it is, the kernel would
    # put a carriage return before every line feed. When the bytes are
    # written, the pane says so and stays.
    t set-option -g status off \; new-session -d -s "$id" -x "$cols" -y "$rows" \
        "stty raw -echo; cat '$work/cases/$id.in'; tmux wait-for -S '$id'; exec sleep 600" ||
        exit 2
    t wait-for "$id"
    # tmux may hear that the bytes are written before it has read them.
    tries=0
    until t capture-pane -p -t "$id" >"$work/tmux.screen" &&
        cmp -s "$work/cases/$id.screen" "$work/tmux.screen"; do
        tries=$((tries + 1))
        [ "$tries" -lt 25 ] || break
        sleep 0.02
    done
    if [ "$tries" -lt 25 ]; then
        same=$((same + 1))
    else
        differ=$((differ + 1))
        echo "DIFFERS $where: $name"
        echo "     the case's screen:"
        sed 's/^/     |/' "$work/cases/$id.screen"
        echo "     tmux's:"
        sed 's/^/     |/' "$work/tmux.screen"
    fi
    t kill-session -t "$id"
done <"$work/cases/cases"
t kill-server 2>/dev/null
rm -rf "$work"
echo "tmux $(tmux -V | cut -d' ' -f2) shows the screen of $same cases, and another for $differ"
[ "$differ" -eq 0 ]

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

# tmux keeps a character of the VT100's graphics set as the letter it was
# sent, with a mark on its cell, and shows the mark the way it came: SO
# before such cells and SI after them (capture-pane -e). This puts the
# picture in place of each marked letter, as the cases have it, and takes
# out the colour codes that come with -e.
plain() {
    LC_ALL=C awk '
    BEGIN {
        split("\342\227\206 \342\226\222 \342\220\211 \342\220\214 \342\220\215 " \
              "\342\220\212 \302\260 \302\261 \342\220\244 \342\220\213 \342\224\230 " \
              "\342\224\220 \342\224\214 \342\224\224 \342\224\274 \342\216\272 " \
              "\342\216\273 \342\224\200 \342\216\274 \342\216\275 \342\224\234 " \
              "\342\224\244 \342\224\264 \342\224\254 \342\224\202 \342\211\244 " \
              "\342\211\245 \317\200 \342\211\240 \302\243 \302\267", picture, " ")
        letters = "`abcdefghijklmnopqrstuvwxyz{|}~"
    }
    {
        out = ""
        for (i = 1; i <= length($0); i++) {
            c = substr($0, i, 1)
            if (c == "\016") {
                marked = 1
            } else if (c == "\017") {
                marked = 0
            } else if (c == "\033") {
                while (i < length($0) && substr($0, i, 1) != "m") {
                    i++
                }
            } else if (marked && c == "_") {
                out = out " "
            } else if (marked && index(letters, c) > 0) {
                out = out picture[index(letters, c)]
            } else {
                out = out c
            }
        }
        print out
    }'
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
    until t capture-pane -e -p -t "$id" | plain >"$work/tmux.screen" &&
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

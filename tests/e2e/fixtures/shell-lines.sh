#!/bin/sh
# Forty lines for the shell's screen, more than the window holds, so that
# some are on the screen and some have scrolled off. Every fourth is green
# and the ones after those are bold yellow: what a program that fills the
# window must leave as it found it has colours too.
i=1
while [ "$i" -le 40 ]; do
    case $((i % 4)) in
    0) printf '\033[32m' ;;
    1) printf '\033[1;33m' ;;
    esac
    printf 'line %d of the shell screen\033[m\n' "$i"
    i=$((i + 1))
done

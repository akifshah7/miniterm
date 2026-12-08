# miniterm

A terminal emulator, built from scratch in C. `DESIGN.md` explains how it is
put together, `FEATURES.md` lists what works and what is planned.

    make                 # builds build/miniterm
    ./build/miniterm     # opens a window running your shell

    ./build/miniterm -g 100x30 --scale 2       # bigger grid, font twice as large
    ./build/miniterm -e bash --norc            # run a command instead of the shell

Without a screen:

    make demo            # scripted ls and echo; saves scratch/demo.txt and .png
    make test            # unit tests and command line mistakes
    make e2e             # the real window on a virtual display, driven by scripts
    make check           # both
    make check-asan      # both again, built with the sanitizers (build/asan)

    KEEP=1 tests/e2e/run.sh basics     # one script; keep its dumps in scratch/e2e/
    tools/headless build/miniterm --script examples/demo.script

Everything started through `tools/headless` gets an empty home folder inside
`scratch/` instead of yours.

miniterm exits with status 0 when the shell exits or the window is closed, 1
when something fails (a command that cannot be run, a script that fails) and
2 for a mistake in the options. Mistakes are reported before a window opens.

The script commands are listed in `src/script.h`.

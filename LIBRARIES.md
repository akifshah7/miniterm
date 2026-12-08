# What is on this machine

Nothing can be downloaded, so this is the full list. These are options, not decisions.

- gcc 13 (C11 and C17), Make, CMake 3.28, Ninja, pkg-config, gdb, the C library with its pseudo-terminal functions
- SDL2 2.30 (the C library, `pkg-config sdl2`): windows, mouse and keyboard events, putting pixels on screen
- Xlib headers, if SDL2 is not wanted
- zlib is installed (`-lz`)
- No test library, no image library, no font library and no fonts to load: text on screen is drawn from a font kept in the code
- No xterm or other terminal emulator to compare against (vim, less, top and tmux are here to run inside it)

For trying the program without a real screen: `xvfb-run`, `xdotool` (mouse and keys), `xwd` and ImageMagick `convert` (screenshots).

The escape code handling, the screen model, the drawing of text, the scrollback and everything else that is the point of the program is written by hand.

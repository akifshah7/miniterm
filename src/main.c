#include <limits.h>
#include <pwd.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "app.h"
#include "replay.h"

#define MINITERM_VERSION "1.0.0"

#define MAX_GRID 1000
#define MAX_SCALE 8

static void usage(FILE *out) {
    fputs("usage: miniterm [options] [-e command [args...]]\n"
          "\n"
          "Opens a window with your shell in it: $SHELL, or else the shell of your\n"
          "password entry, or else /bin/sh. The programs in the window are told\n"
          "TERM=xterm-256color.\n"
          "\n"
          "  -g COLSxROWS    size of the terminal in characters (default 80x24); the\n"
          "                  scrollbar is beside them\n"
          "  --scale N       draw every font pixel N times as large, 1 to 8 (default\n"
          "                  1: a character is 8 by 16 pixels)\n"
          "  --script FILE   run without a person: FILE supplies the key presses\n"
          "                  and says when to save the screen (see src/script.h)\n"
          "  --record FILE   write down what the programs in the window print, and\n"
          "                  its sizes, for --replay; of the first tab's first pane\n"
          "  --replay FILE   open no window: run a file made by --record through the\n"
          "                  terminal again and print the screen it ends with, as\n"
          "                  text. Takes no other option but the next two\n"
          "  --until SECONDS with --replay: stop that many seconds into the recording\n"
          "                  and print the screen as it was then, for example\n"
          "                  --until 12.5\n"
          "  --bytes N       with --replay: go on through N more bytes of what was\n"
          "                  printed, after the stop of --until or from the start of\n"
          "                  the recording, and stop there, be it in the middle of\n"
          "                  a line that is being drawn\n"
          "  -e command      run this instead of your shell; must come last\n"
          "  --version       print \"miniterm " MINITERM_VERSION "\"\n"
          "  -h, --help      show this text\n"
          "\n"
          "The last 10000 lines that scrolled off the top are kept. Shift+PageUp,\n"
          "Shift+PageDown and the mouse wheel move back and forth through them;\n"
          "typing returns to the bottom. The scrollbar at the right edge shows where\n"
          "the view is among them: drag its thumb, or click above or below it for a\n"
          "page.\n"
          "\n"
          "Dragging with the left mouse button selects text, a double click a word,\n"
          "a triple click a line; Shift and a click carry the selection on. What is\n"
          "selected is the primary selection, which the middle button pastes.\n"
          "Ctrl+Shift+C copies it to the clipboard, which Shift+Insert and\n"
          "Ctrl+Shift+V paste.\n"
          "\n"
          "Ctrl+Shift+F opens a search box in the focused pane. What you type is\n"
          "looked for upwards from the bottom of the window, through the kept lines\n"
          "too, and the hit is shown selected. Enter or Up goes to the next hit\n"
          "further up, Shift+Enter or Down to the next one down; Escape closes the\n"
          "box. Small letters find capitals too.\n"
          "\n"
          "A program that asks for the mouse, such as vim with \"set mouse=a\", gets\n"
          "it; hold Shift to select and paste with the mouse while it runs. In a\n"
          "program that fills the window and has not asked, such as less, the wheel\n"
          "is sent as arrow keys. A web address is underlined while the pointer is\n"
          "over it; nothing opens it.\n"
          "\n"
          "Ctrl+Shift+T opens your shell in a new tab, up to 32 of them. With more\n"
          "than one tab, a tab bar takes the top row of the window: click a tab, or\n"
          "press Ctrl+Tab and Ctrl+Shift+Tab, to go to it. Ctrl+Shift+W closes the\n"
          "tab in front, or the window when it is the only tab. If anything but a\n"
          "shell runs there, it asks first on the last row: y closes and ends what\n"
          "runs, n or Escape does not. A tab also closes when its shell exits.\n"
          "\n"
          "Ctrl+Shift+E splits the tab into two panes side by side, with your shell\n"
          "in the new one on the right; two is the most a tab has. Click a pane, or\n"
          "press Alt+Left and Alt+Right, to type in it; the other pane's cursor is a\n"
          "hollow box. A pane closes when its shell exits, and the other has the\n"
          "tab to itself again.\n"
          "\n"
          "Left Alt is Meta: it sends Escape before the key. F1 to F12, the arrows\n"
          "and the editing keys send xterm's codes, with Shift, Ctrl and left Alt\n"
          "held too, and the keypad follows Num Lock. The keys named above are\n"
          "miniterm's own and do not reach the program: Ctrl+Shift with C, V, T, W,\n"
          "E and F, Shift with PageUp, PageDown and Insert, Ctrl+Tab while there is\n"
          "more than one tab, and Alt+Left and Alt+Right in a tab that is split.\n"
          "\n"
          "Exit status: 0 when the shell exits or the window is closed (or a script\n"
          "runs to its end, or a recording was replayed), 1 when something fails, 2\n"
          "for a mistake in the options.\n"
          "\n"
          "README.md says more about each of these, and FEATURES.md lists what\n"
          "works and what does not yet.\n",
          out);
}

static char *default_shell(void) {
    char *shell = getenv("SHELL");
    if (shell && *shell) {
        return shell;
    }
    struct passwd *pw = getpwuid(getuid());
    if (pw && pw->pw_shell && *pw->pw_shell) {
        return pw->pw_shell;
    }
    return "/bin/sh";
}

/* A mistake on the command line: says what is wrong and returns the exit
 * status for it. */
static int bad_usage(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fputs("miniterm: ", stderr);
    vfprintf(stderr, fmt, args);
    fputs("\nTry 'miniterm --help'.\n", stderr);
    va_end(args);
    return 2;
}

/* A whole number and nothing else. */
static bool parse_int(const char *text, int *value) {
    char *end;
    long v = strtol(text, &end, 10);
    if (end == text || *end != '\0' || v < INT_MIN || v > INT_MAX) {
        return false;
    }
    *value = (int)v;
    return true;
}

/* "12", "12.5" or ".25": seconds, as milliseconds. Digits past the third
 * after the point are less than a millisecond and dropped. */
static bool parse_seconds(const char *text, uint64_t *ms) {
    const char *p = text;
    uint64_t whole = 0;
    int digits = 0;
    for (; *p >= '0' && *p <= '9'; p++, digits++) {
        if (whole > 100000000000000) { /* three million years will do */
            return false;
        }
        whole = whole * 10 + (uint64_t)(*p - '0');
    }
    uint64_t part = 0;
    if (*p == '.') {
        int place = 100;
        for (p++; *p >= '0' && *p <= '9'; p++, digits++) {
            part += (uint64_t)(*p - '0') * (uint64_t)place;
            place /= 10;
        }
    }
    if (*p != '\0' || digits == 0) {
        return false;
    }
    *ms = whole * 1000 + part;
    return true;
}

/* A count: digits and nothing else. */
static bool parse_count(const char *text, uint64_t *count) {
    uint64_t v = 0;
    if (*text == '\0') {
        return false;
    }
    for (const char *p = text; *p; p++) {
        if (*p < '0' || *p > '9' || v > (UINT64_MAX - 9) / 10) {
            return false;
        }
        v = v * 10 + (uint64_t)(*p - '0');
    }
    *count = v;
    return true;
}

/* "80x24" */
static bool parse_size(const char *text, int *cols, int *rows) {
    char buf[32];
    const char *x = strchr(text, 'x');
    if (!x || (size_t)(x - text) >= sizeof buf) {
        return false;
    }
    memcpy(buf, text, (size_t)(x - text));
    buf[x - text] = '\0';
    return parse_int(buf, cols) && parse_int(x + 1, rows) && *cols >= 1 && *cols <= MAX_GRID &&
           *rows >= 1 && *rows <= MAX_GRID;
}

int main(int argc, char **argv) {
    Options opt = {80, 24, 1, NULL, NULL, NULL, NULL};
    char *shell_argv[2] = {NULL, NULL};
    const char *replay_path = NULL;
    ReplayStop stop = {false, 0, false, 0};
    const char *other = NULL; /* an option that is not --replay, if there was one */

    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(arg, "-h") || !strcmp(arg, "--help")) {
            usage(stdout);
            return 0;
        } else if (!strcmp(arg, "--version")) {
            puts("miniterm " MINITERM_VERSION);
            return 0;
        } else if (!strcmp(arg, "-g")) {
            if (!value) {
                return bad_usage("-g needs a size, for example -g 80x24");
            }
            if (!parse_size(value, &opt.cols, &opt.rows)) {
                return bad_usage("-g %s: not a size. It takes COLSxROWS, each from 1 to %d, "
                                 "for example -g 80x24",
                                 value, MAX_GRID);
            }
            i++;
        } else if (!strcmp(arg, "--scale")) {
            if (!value) {
                return bad_usage("--scale needs a number, for example --scale 2");
            }
            if (!parse_int(value, &opt.scale) || opt.scale < 1 || opt.scale > MAX_SCALE) {
                return bad_usage("--scale %s: not a whole number from 1 to %d", value, MAX_SCALE);
            }
            i++;
        } else if (!strcmp(arg, "--script")) {
            if (!value) {
                return bad_usage("--script needs the name of a script file");
            }
            opt.script_path = value;
            i++;
        } else if (!strcmp(arg, "--record")) {
            if (!value) {
                return bad_usage("--record needs the name of a file to write the session to");
            }
            opt.record_path = value;
            i++;
        } else if (!strcmp(arg, "--replay")) {
            if (!value) {
                return bad_usage("--replay needs the name of a file made by --record");
            }
            replay_path = value;
            i++;
            continue;
        } else if (!strcmp(arg, "--until")) {
            if (!value) {
                return bad_usage("--until needs a number of seconds, for example --until 12.5");
            }
            if (!parse_seconds(value, &stop.until_ms)) {
                return bad_usage("--until %s: not a number of seconds. It takes the seconds "
                                 "into the recording at which to stop, for example "
                                 "--until 12.5",
                                 value);
            }
            stop.timed = true;
            i++;
            continue;
        } else if (!strcmp(arg, "--bytes")) {
            if (!value) {
                return bad_usage("--bytes needs a number of bytes, for example --bytes 300");
            }
            if (!parse_count(value, &stop.bytes)) {
                return bad_usage("--bytes %s: not a number of bytes. It takes how many bytes "
                                 "of output to go on for, for example --bytes 300",
                                 value);
            }
            stop.counted = true;
            i++;
            continue;
        } else if (!strcmp(arg, "-e")) {
            if (!value) {
                return bad_usage("-e needs a command to run");
            }
            opt.command = &argv[i + 1];
            other = arg;
            break;
        } else if (arg[0] == '-') {
            return bad_usage("unknown option %s", arg);
        } else {
            return bad_usage("unexpected argument %s (to run a command, use -e %s)", arg, arg);
        }
        other = arg;
    }
    if (replay_path) {
        if (other) {
            return bad_usage("--replay takes no other option but --until and --bytes, and %s "
                             "was given: it opens no window and runs nothing, and the size is "
                             "in the file",
                             other);
        }
        return replay_run(replay_path, stop.timed || stop.counted ? &stop : NULL);
    }
    if (stop.timed || stop.counted) {
        return bad_usage("%s goes with --replay: it says how far into a recording to replay it",
                         stop.timed ? "--until" : "--bytes");
    }
    shell_argv[0] = default_shell();
    opt.shell = shell_argv;
    if (!opt.command) {
        opt.command = shell_argv;
    }
    return app_run(&opt);
}

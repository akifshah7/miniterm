#include "script.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util.h"

#define DEFAULT_TIMEOUT_MS 5000

typedef enum {
    STEP_TYPE,
    STEP_KEY,
    STEP_WHEEL_UP,
    STEP_WHEEL_DOWN,
    STEP_CLICK,
    STEP_DOUBLE_CLICK,
    STEP_TRIPLE_CLICK,
    STEP_MIDDLE_CLICK,
    STEP_RIGHT_CLICK,
    STEP_MOVE,
    STEP_MOVE_OUT,
    STEP_SHIFT_CLICK,
    STEP_SET_CLIPBOARD,
    STEP_DRAG,
    STEP_SHIFT_DRAG,
    STEP_DRAG_START,
    STEP_DRAG_END,
    STEP_BAR_CLICK,
    STEP_BAR_DRAG,
    STEP_TAB_CLICK,
    STEP_PANE_CLICK,
    STEP_WAIT,
    STEP_SETTLE,
    STEP_EXPECT,
    STEP_EXPECT_ROW,
    STEP_EXPECT_CURSOR,
    STEP_EXPECT_SHAPE,
    STEP_EXPECT_DARK,
    STEP_EXPECT_LIT,
    STEP_EXPECT_SCROLLED,
    STEP_EXPECT_TITLE,
    STEP_EXPECT_TABS,
    STEP_EXPECT_TAB,
    STEP_EXPECT_TAB_NAME,
    STEP_EXPECT_PANES,
    STEP_EXPECT_PANE,
    STEP_EXPECT_LINK,
    STEP_EXPECT_QUESTION,
    STEP_RESIZE,
    STEP_TEXT,
    STEP_CELLS,
    STEP_SCROLLBACK,
    STEP_PNG,
    STEP_SELECTION,
    STEP_CLIPBOARD,
    STEP_PRIMARY,
    STEP_TITLE,
    STEP_WAIT_EXIT
} StepKind;

typedef struct {
    StepKind kind;
    int line;       /* line number in the script file */
    char *text;     /* what to type, look for, or the file to write */
    int a, b;       /* milliseconds, a count, columns and rows, or a row and column */
    int c, d;       /* the row and column a drag ends at */
    SDL_Keycode sym;
    Uint16 mod;
    int timeout_ms;
} Step;

struct Script {
    char *path;
    Step *steps;
    int count, cap;
    int pos;
    bool started; /* the current step has done its action and is waiting */
    Uint64 started_at;
    char error[512];
};

static const struct {
    const char *name;
    SDL_Keycode sym;
} key_names[] = {
    {"enter", SDLK_RETURN},     {"return", SDLK_RETURN},   {"tab", SDLK_TAB},
    {"backspace", SDLK_BACKSPACE}, {"escape", SDLK_ESCAPE}, {"esc", SDLK_ESCAPE},
    {"space", SDLK_SPACE},      {"up", SDLK_UP},           {"down", SDLK_DOWN},
    {"left", SDLK_LEFT},        {"right", SDLK_RIGHT},     {"home", SDLK_HOME},
    {"end", SDLK_END},          {"insert", SDLK_INSERT},   {"delete", SDLK_DELETE},
    {"pageup", SDLK_PAGEUP},    {"pagedown", SDLK_PAGEDOWN},
    {"kp0", SDLK_KP_0},         {"kp1", SDLK_KP_1},        {"kp2", SDLK_KP_2},
    {"kp3", SDLK_KP_3},         {"kp4", SDLK_KP_4},        {"kp5", SDLK_KP_5},
    {"kp6", SDLK_KP_6},         {"kp7", SDLK_KP_7},        {"kp8", SDLK_KP_8},
    {"kp9", SDLK_KP_9},         {"kppoint", SDLK_KP_PERIOD}, {"kpenter", SDLK_KP_ENTER},
    {"kpdivide", SDLK_KP_DIVIDE}, {"kpmultiply", SDLK_KP_MULTIPLY},
    {"kpminus", SDLK_KP_MINUS}, {"kpplus", SDLK_KP_PLUS},
    {"f1", SDLK_F1},   {"f2", SDLK_F2},   {"f3", SDLK_F3},   {"f4", SDLK_F4},
    {"f5", SDLK_F5},   {"f6", SDLK_F6},   {"f7", SDLK_F7},   {"f8", SDLK_F8},
    {"f9", SDLK_F9},   {"f10", SDLK_F10}, {"f11", SDLK_F11}, {"f12", SDLK_F12},
};

static bool same_word(const char *a, size_t alen, const char *b) {
    if (strlen(b) != alen) {
        return false;
    }
    for (size_t i = 0; i < alen; i++) {
        if (tolower((unsigned char)a[i]) != b[i]) {
            return false;
        }
    }
    return true;
}

/* "ctrl+c", "shift+Tab", "Enter", "x", "numlock+KP7". */
static bool parse_key(const char *word, SDL_Keycode *sym, Uint16 *mod) {
    *mod = KMOD_NONE;
    for (;;) {
        const char *plus = strchr(word, '+');
        if (!plus || plus == word || plus[1] == '\0') {
            break;
        }
        size_t len = (size_t)(plus - word);
        if (same_word(word, len, "ctrl")) {
            *mod |= KMOD_LCTRL;
        } else if (same_word(word, len, "alt")) {
            *mod |= KMOD_LALT;
        } else if (same_word(word, len, "shift")) {
            *mod |= KMOD_LSHIFT;
        } else if (same_word(word, len, "numlock")) {
            *mod |= KMOD_NUM;
        } else {
            return false;
        }
        word = plus + 1;
    }
    size_t len = strlen(word);
    for (size_t i = 0; i < sizeof key_names / sizeof key_names[0]; i++) {
        if (same_word(word, len, key_names[i].name)) {
            *sym = key_names[i].sym;
            return true;
        }
    }
    unsigned char c = (unsigned char)word[0];
    if (len == 1 && c > 0x20 && c < 0x7F) {
        if (isupper(c)) {
            *mod |= KMOD_LSHIFT;
        }
        *sym = tolower(c);
        return true;
    }
    return false;
}

static Step *add_step(Script *s, StepKind kind, int line, int timeout_ms) {
    if (s->count == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 16;
        s->steps = xrealloc(s->steps, (size_t)s->cap * sizeof(Step));
    }
    Step *st = &s->steps[s->count++];
    memset(st, 0, sizeof *st);
    st->kind = kind;
    st->line = line;
    st->timeout_ms = timeout_ms;
    return st;
}

static bool parse_ints(const char *arg, int count, int *a, int *b) {
    char extra;
    int n = count == 1 ? sscanf(arg, "%d %c", a, &extra) : sscanf(arg, "%d %d %c", a, b, &extra);
    return n == count && *a >= 0 && (count == 1 || *b >= 0);
}

/* Returns false after writing what is wrong with the line into problem. */
static bool parse_line(Script *s, char *text, int line, int *timeout_ms, char *problem,
                       size_t cap) {
    static const struct {
        const char *word;
        StepKind kind;
        enum { ARG_NONE, ARG_TEXT, ARG_MS, ARG_COUNT, ARG_SIZE, ARG_CELL, ARG_CELLS } arg;
    } commands[] = {
        {"type", STEP_TYPE, ARG_TEXT},          {"wait", STEP_WAIT, ARG_MS},
        {"settle", STEP_SETTLE, ARG_MS},        {"expect", STEP_EXPECT, ARG_TEXT},
        {"expect-row", STEP_EXPECT_ROW, ARG_TEXT}, {"resize", STEP_RESIZE, ARG_SIZE},
        {"expect-cursor", STEP_EXPECT_CURSOR, ARG_SIZE},
        {"expect-cursor-dark", STEP_EXPECT_DARK, ARG_NONE},
        {"expect-cursor-lit", STEP_EXPECT_LIT, ARG_NONE},
        {"text", STEP_TEXT, ARG_TEXT},          {"png", STEP_PNG, ARG_TEXT},
        {"cells", STEP_CELLS, ARG_TEXT},       {"scrollback", STEP_SCROLLBACK, ARG_TEXT},
        {"wheel-up", STEP_WHEEL_UP, ARG_COUNT}, {"wheel-down", STEP_WHEEL_DOWN, ARG_COUNT},
        {"expect-scrolled", STEP_EXPECT_SCROLLED, ARG_COUNT},
        {"click", STEP_CLICK, ARG_CELL},        {"double-click", STEP_DOUBLE_CLICK, ARG_CELL},
        {"triple-click", STEP_TRIPLE_CLICK, ARG_CELL},
        {"middle-click", STEP_MIDDLE_CLICK, ARG_CELL},
        {"right-click", STEP_RIGHT_CLICK, ARG_CELL}, {"move", STEP_MOVE, ARG_CELL},
        {"move-out", STEP_MOVE_OUT, ARG_NONE},  {"expect-link", STEP_EXPECT_LINK, ARG_TEXT},
        {"expect-question", STEP_EXPECT_QUESTION, ARG_TEXT},
        {"shift-click", STEP_SHIFT_CLICK, ARG_CELL},
        {"set-clipboard", STEP_SET_CLIPBOARD, ARG_TEXT},
        {"shift-drag", STEP_SHIFT_DRAG, ARG_CELLS},
        {"drag", STEP_DRAG, ARG_CELLS},         {"drag-start", STEP_DRAG_START, ARG_CELLS},
        {"drag-end", STEP_DRAG_END, ARG_NONE},
        {"scrollbar-click", STEP_BAR_CLICK, ARG_COUNT},
        {"scrollbar-drag", STEP_BAR_DRAG, ARG_COUNT},
        {"selection", STEP_SELECTION, ARG_TEXT}, {"clipboard", STEP_CLIPBOARD, ARG_TEXT},
        {"primary", STEP_PRIMARY, ARG_TEXT},
        {"expect-title", STEP_EXPECT_TITLE, ARG_TEXT}, {"title", STEP_TITLE, ARG_TEXT},
        {"expect-tabs", STEP_EXPECT_TABS, ARG_COUNT}, {"expect-tab", STEP_EXPECT_TAB, ARG_COUNT},
        {"tab-click", STEP_TAB_CLICK, ARG_COUNT},
        {"expect-panes", STEP_EXPECT_PANES, ARG_COUNT},
        {"expect-pane", STEP_EXPECT_PANE, ARG_COUNT},
        {"pane-click", STEP_PANE_CLICK, ARG_COUNT},
        {"wait-exit", STEP_WAIT_EXIT, ARG_NONE},
    };

    int word_len = (int)strcspn(text, " \t");
    /* Exactly one separator belongs to the command; the rest is the
     * argument, so typed text can begin or end with spaces. */
    char *arg = text + word_len + (text[word_len] ? 1 : 0);
    bool ok = true;

    if (same_word(text, (size_t)word_len, "timeout")) {
        int unused;
        ok = parse_ints(arg, 1, timeout_ms, &unused);
        if (!ok) {
            snprintf(problem, cap, "timeout needs a number of milliseconds, not \"%s\"", arg);
        }
        return ok;
    }
    if (same_word(text, (size_t)word_len, "repeat")) {
        int times = 0, used = 0;
        if (sscanf(arg, "%d %n", &times, &used) != 1 || times < 1 || arg[used] == '\0') {
            snprintf(problem, cap, "repeat needs a count and a command, for example "
                                   "repeat 3 key Tab");
            return false;
        }
        for (int i = 0; i < times && ok; i++) {
            char *again = xstrdup(arg + used); /* parsing a line may cut it up */
            ok = parse_line(s, again, line, timeout_ms, problem, cap);
            free(again);
        }
        return ok;
    }
    if (same_word(text, (size_t)word_len, "expect-cursor-shape")) {
        static const char *const shapes[] = {"block", "underline", "bar"};
        bool blinks = strncmp(arg, "blinking ", 9) == 0;
        const char *name = blinks ? arg + 9 : arg;
        for (int i = 0; i < 3; i++) {
            if (strcmp(name, shapes[i]) == 0) {
                Step *st = add_step(s, STEP_EXPECT_SHAPE, line, *timeout_ms);
                st->a = i;
                st->b = blinks;
                return true;
            }
        }
        snprintf(problem, cap, "expect-cursor-shape needs block, underline or bar, with "
                               "\"blinking \" in front for one that blinks, not \"%s\"", arg);
        return false;
    }
    if (same_word(text, (size_t)word_len, "expect-tab-name")) {
        int tab = 0, used = 0;
        if (sscanf(arg, "%d %n", &tab, &used) != 1 || tab < 1 || arg[used] == '\0') {
            snprintf(problem, cap, "expect-tab-name needs the number of a tab and its name, "
                                   "for example expect-tab-name 2 sh");
            return false;
        }
        Step *st = add_step(s, STEP_EXPECT_TAB_NAME, line, *timeout_ms);
        st->a = tab;
        st->text = xstrdup(arg + used);
        return true;
    }
    if (same_word(text, (size_t)word_len, "line")) {
        add_step(s, STEP_TYPE, line, *timeout_ms)->text = xstrdup(arg);
        add_step(s, STEP_KEY, line, *timeout_ms)->sym = SDLK_RETURN;
        return true;
    }
    if (same_word(text, (size_t)word_len, "key")) {
        int keys = 0;
        for (char *word = strtok(arg, " \t"); word; word = strtok(NULL, " \t"), keys++) {
            Step *st = add_step(s, STEP_KEY, line, *timeout_ms);
            if (!parse_key(word, &st->sym, &st->mod)) {
                snprintf(problem, cap, "unknown key \"%s\"", word);
                return false;
            }
        }
        if (keys == 0) {
            snprintf(problem, cap, "key needs at least one key name");
        }
        return keys > 0;
    }
    for (size_t i = 0; i < sizeof commands / sizeof commands[0]; i++) {
        if (!same_word(text, (size_t)word_len, commands[i].word)) {
            continue;
        }
        Step *st = add_step(s, commands[i].kind, line, *timeout_ms);
        switch (commands[i].arg) {
        case ARG_NONE:
            ok = *arg == '\0';
            if (!ok) {
                snprintf(problem, cap, "%s takes nothing after it", commands[i].word);
            }
            break;
        case ARG_TEXT:
            st->text = xstrdup(arg);
            ok = *arg != '\0';
            if (!ok) {
                snprintf(problem, cap, "%s needs something after it", commands[i].word);
            }
            break;
        case ARG_MS:
            ok = parse_ints(arg, 1, &st->a, &st->b);
            if (!ok) {
                snprintf(problem, cap, "%s needs a number of milliseconds, not \"%s\"",
                         commands[i].word, arg);
            }
            break;
        case ARG_COUNT:
            ok = parse_ints(arg, 1, &st->a, &st->b);
            if (!ok) {
                StepKind kind = commands[i].kind;
                bool wheel = kind == STEP_WHEEL_UP || kind == STEP_WHEEL_DOWN;
                bool tab = kind == STEP_EXPECT_TAB || kind == STEP_TAB_CLICK;
                bool pane = kind == STEP_EXPECT_PANE || kind == STEP_PANE_CLICK;
                snprintf(problem, cap, "%s needs %s, not \"%s\"", commands[i].word,
                         wheel ? "a number of notches"
                         : kind == STEP_EXPECT_SCROLLED ? "a number of lines"
                         : kind == STEP_EXPECT_TABS ? "a number of tabs"
                         : tab ? "the number of a tab"
                         : kind == STEP_EXPECT_PANES ? "a number of panes"
                         : pane ? "the number of a pane"
                               : "the number of a row",
                         arg);
            }
            break;
        case ARG_SIZE:
        case ARG_CELL:
            ok = parse_ints(arg, 2, &st->a, &st->b) && st->a > 0 && st->b > 0;
            if (!ok) {
                snprintf(problem, cap, "%s needs two numbers, for example %s %s",
                         commands[i].word, commands[i].word,
                         commands[i].kind == STEP_RESIZE ? "100 30" : "3 1");
            }
            break;
        case ARG_CELLS: {
            char extra;
            ok = sscanf(arg, "%d %d %d %d %c", &st->a, &st->b, &st->c, &st->d, &extra) == 4 &&
                 st->a > 0 && st->b > 0 && st->c > 0 && st->d > 0;
            if (!ok) {
                snprintf(problem, cap,
                         "%s needs the row and column of two cells, for example %s 3 1 4 20",
                         commands[i].word, commands[i].word);
            }
            break;
        }
        }
        return ok;
    }
    snprintf(problem, cap, "unknown command \"%.*s\"", word_len, text);
    return false;
}

Script *script_load(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "miniterm: cannot read script %s: %s\n", path, strerror(errno));
        return NULL;
    }
    Script *s = xmalloc(sizeof *s);
    memset(s, 0, sizeof *s);
    s->path = xstrdup(path);

    char buf[4096];
    char problem[256] = "";
    int timeout_ms = DEFAULT_TIMEOUT_MS;
    int line = 0;
    while (!*problem && fgets(buf, sizeof buf, f)) {
        line++;
        size_t len = strlen(buf);
        if (len == sizeof buf - 1 && buf[len - 1] != '\n') {
            snprintf(problem, sizeof problem, "the line is too long");
            break;
        }
        buf[strcspn(buf, "\r\n")] = '\0';
        char *text = buf + strspn(buf, " \t");
        if (*text != '\0' && *text != '#') {
            parse_line(s, text, line, &timeout_ms, problem, sizeof problem);
        }
    }
    if (*problem) {
        fprintf(stderr, "miniterm: %s:%d: %s\n", path, line, problem);
    } else if (ferror(f)) {
        fprintf(stderr, "miniterm: cannot read script %s: %s\n", path, strerror(errno));
        snprintf(problem, sizeof problem, "unreadable");
    } else if (s->count == 0) {
        fprintf(stderr, "miniterm: %s: the script has no commands\n", path);
        snprintf(problem, sizeof problem, "empty");
    }
    fclose(f);
    if (*problem) {
        script_free(s);
        return NULL;
    }
    return s;
}

void script_free(Script *s) {
    if (!s) {
        return;
    }
    for (int i = 0; i < s->count; i++) {
        free(s->steps[i].text);
    }
    free(s->steps);
    free(s->path);
    free(s);
}

const char *script_error(const Script *s) {
    return s->error;
}

static ScriptStatus fail(Script *s, const Step *st, const char *what) {
    snprintf(s->error, sizeof s->error, "%s:%d: %s", s->path, st->line, what);
    return SCRIPT_FAILED;
}

/* Writes what a waiting step is waiting for, to follow the words "waiting
 * for", and where it matters how things stand instead. */
static const char *shape_name(int shape) {
    return shape == CURSOR_BAR ? "bar" : shape == CURSOR_UNDERLINE ? "underline" : "block";
}

static void describe_wait(const Step *st, App *a, char *out, size_t cap) {
    const Screen *screen = &app_pane(a)->term.screen;
    switch (st->kind) {
    case STEP_SETTLE:
        snprintf(out, cap, "the shell to print nothing for %d ms", st->a);
        break;
    case STEP_EXPECT:
        snprintf(out, cap, "\"%s\" to show on the screen", st->text);
        break;
    case STEP_EXPECT_ROW:
        snprintf(out, cap, "a row of the screen to be exactly \"%s\"", st->text);
        break;
    case STEP_EXPECT_CURSOR:
        snprintf(out, cap, "the cursor to be at row %d, column %d (it is at row %d, column %d)",
                 st->a, st->b, screen->cy + 1, screen->cx + 1);
        break;
    case STEP_EXPECT_SHAPE:
        snprintf(out, cap, "the cursor to be a %s%s (it is a %s%s)", st->b ? "blinking " : "",
                 shape_name(st->a), screen->cursor_blinks ? "blinking " : "",
                 shape_name(screen->cursor_shape));
        break;
    case STEP_EXPECT_DARK:
        snprintf(out, cap, "the cursor to be in the dark half of its blinking");
        break;
    case STEP_EXPECT_LIT:
        snprintf(out, cap, "the cursor to be shown");
        break;
    case STEP_EXPECT_SCROLLED:
        snprintf(out, cap, "the view to be scrolled back %d lines (it is %d, of %d kept)", st->a,
                 screen->view_up, screen->scrollback_count);
        break;
    case STEP_EXPECT_TITLE:
        snprintf(out, cap, "the window's title to be \"%s\" (it is \"%s\")", st->text,
                 app_window_title(a));
        break;
    case STEP_EXPECT_TABS:
        snprintf(out, cap, "the window to have %d tabs (it has %d)", st->a, a->tab_count);
        break;
    case STEP_EXPECT_TAB:
        snprintf(out, cap, "tab %d to be in front (tab %d of %d is)", st->a,
                 app_front_tab(a) + 1, a->tab_count);
        break;
    case STEP_EXPECT_TAB_NAME:
        if (st->a > a->tab_count) {
            snprintf(out, cap, "tab %d to be called \"%s\" (there are %d tabs)", st->a, st->text,
                     a->tab_count);
        } else {
            snprintf(out, cap, "tab %d to be called \"%s\" (it is called \"%s\")", st->a,
                     st->text, app_tab_name(a, st->a - 1));
        }
        break;
    case STEP_EXPECT_PANES:
        snprintf(out, cap, "the tab in front to have %d panes (it has %d)", st->a,
                 a->tab->pane_count);
        break;
    case STEP_EXPECT_PANE:
        snprintf(out, cap, "pane %d to be focused (pane %d of %d is)", st->a, a->tab->focus + 1,
                 a->tab->pane_count);
        break;
    case STEP_EXPECT_LINK: {
        char *link = app_link(a);
        snprintf(out, cap, "the web address under the pointer to be %s (it is %s)", st->text,
                 link ? link : "none");
        free(link);
        break;
    }
    case STEP_EXPECT_QUESTION:
        snprintf(out, cap, "the tab's question to be %s (it is %s)", st->text,
                 app_question(a) ? app_question(a) : "none");
        break;
    case STEP_RESIZE:
        snprintf(out, cap, "the window to be %d columns by %d rows (it is %d by %d)", st->a,
                 st->b, screen->cols, screen->rows);
        break;
    case STEP_WAIT_EXIT:
        snprintf(out, cap, "the shell to exit");
        break;
    default:
        snprintf(out, cap, "nothing");
        break;
    }
}

static ScriptStatus fail_wait(Script *s, const Step *st, App *a, bool shell_gone) {
    char what[400];
    describe_wait(st, a, what, sizeof what);
    if (shell_gone) {
        snprintf(s->error, sizeof s->error,
                 "%s:%d: the shell exited while the script was waiting for %s", s->path, st->line,
                 what);
    } else {
        snprintf(s->error, sizeof s->error, "%s:%d: gave up after %d ms of waiting for %s",
                 s->path, st->line, st->timeout_ms, what);
    }
    return SCRIPT_FAILED;
}

/* A copy of a text with \n, \t, \e and \\ made into newline, tab, escape
 * and backslash, and \xHH into the character with that code. */
static char *unescaped(const char *text) {
    char *out = xmalloc(strlen(text) + 1);
    size_t n = 0;
    for (const char *p = text; *p; p++) {
        unsigned code;
        if (*p != '\\') {
            out[n++] = *p;
        } else if (p[1] == 'x' && isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3]) &&
                   sscanf(p + 2, "%2x", &code) == 1 && code != 0) {
            out[n++] = (char)code;
            p += 3;
        } else if (p[1] == 'n' || p[1] == 't' || p[1] == 'e' || p[1] == '\\') {
            p++;
            out[n++] = *p == 'n' ? '\n' : *p == 't' ? '\t' : *p == 'e' ? '\x1b' : '\\';
        } else {
            out[n++] = *p; /* a backslash before anything else is itself */
        }
    }
    out[n] = '\0';
    return out;
}

/* Does the step's action. Returns NULL, or why it could not be done. */
static const char *begin_step(const Step *st, App *a) {
    bool needs_shell = st->kind == STEP_TYPE || st->kind == STEP_KEY || st->kind == STEP_RESIZE;
    int wheel = st->kind == STEP_WHEEL_UP ? st->a : -st->a;
    int clicks = st->kind == STEP_TRIPLE_CLICK ? 3 : st->kind == STEP_DOUBLE_CLICK ? 2 : 1;
    int button = st->kind == STEP_MIDDLE_CLICK  ? SDL_BUTTON_MIDDLE
                 : st->kind == STEP_RIGHT_CLICK ? SDL_BUTTON_RIGHT
                                                : SDL_BUTTON_LEFT;
    /* A drag takes in both cells it names: it goes from the far edge of
     * the one to the far edge of the other. */
    bool forward = st->a < st->c || (st->a == st->c && st->b <= st->d);
    if (needs_shell && a->shell_gone) {
        return "the shell has already exited";
    }
    switch (st->kind) {
    case STEP_TYPE:
        app_inject_text(a, st->text);
        break;
    case STEP_KEY:
        app_inject_key(a, st->sym, st->mod);
        break;
    case STEP_WHEEL_UP:
    case STEP_WHEEL_DOWN:
        app_inject_wheel(a, wheel);
        break;
    case STEP_CLICK:
    case STEP_DOUBLE_CLICK:
    case STEP_TRIPLE_CLICK:
    case STEP_MIDDLE_CLICK:
    case STEP_RIGHT_CLICK:
        for (int i = 1; i <= clicks; i++) {
            app_inject_mouse(a, st->b - 1, st->a - 1, CELL_MIDDLE, button, true, i);
            app_inject_mouse(a, st->b - 1, st->a - 1, CELL_MIDDLE, button, false, i);
        }
        break;
    case STEP_MOVE:
        app_inject_mouse(a, st->b - 1, st->a - 1, CELL_MIDDLE, 0, false, 0);
        break;
    case STEP_MOVE_OUT:
        app_inject_leave(a);
        break;
    case STEP_SHIFT_CLICK:
        app_inject_shift_click(a, st->b - 1, st->a - 1);
        break;
    case STEP_SET_CLIPBOARD: {
        char *text = unescaped(st->text);
        app_set_clipboard(a, text);
        free(text);
        break;
    }
    case STEP_DRAG:
    case STEP_SHIFT_DRAG:
    case STEP_DRAG_START:
        if (st->kind == STEP_SHIFT_DRAG) {
            app_inject_shift(a, true);
        }
        app_inject_mouse(a, st->b - 1, st->a - 1, forward ? CELL_LEFT : CELL_RIGHT,
                         SDL_BUTTON_LEFT, true, 1);
        app_inject_mouse(a, st->d - 1, st->c - 1, forward ? CELL_RIGHT : CELL_LEFT, 0, false, 0);
        if (st->kind != STEP_DRAG_START) {
            app_inject_mouse(a, st->d - 1, st->c - 1, forward ? CELL_RIGHT : CELL_LEFT,
                             SDL_BUTTON_LEFT, false, 1);
        }
        if (st->kind == STEP_SHIFT_DRAG) {
            app_inject_shift(a, false);
        }
        break;
    case STEP_DRAG_END:
        app_inject_release(a, SDL_BUTTON_LEFT);
        break;
    case STEP_BAR_CLICK:
    case STEP_BAR_DRAG:
        app_inject_scrollbar(a, st->a - 1, st->kind == STEP_BAR_DRAG);
        break;
    case STEP_TAB_CLICK:
        if (st->a < 1 || st->a > a->tab_count || a->tab_count < 2) {
            return "there is no such tab to click on";
        }
        app_inject_tab_click(a, st->a - 1);
        break;
    case STEP_PANE_CLICK:
        if (st->a < 1 || st->a > a->tab->pane_count) {
            return "there is no such pane to click on";
        }
        app_inject_pane_click(a, st->a - 1);
        break;
    case STEP_SELECTION:
        return app_save_selection(a, st->text) ? NULL : "cannot write the file of selected text";
    case STEP_CLIPBOARD:
    case STEP_PRIMARY:
        return app_save_clipboard(a, st->text, st->kind == STEP_PRIMARY)
                   ? NULL
                   : "cannot write the file of clipboard text";
    case STEP_TITLE:
        return app_save_title(a, st->text) ? NULL : "cannot write the file of the title";
    case STEP_RESIZE:
        app_request_grid(a, st->a, st->b);
        break;
    case STEP_TEXT:
        return app_save_text(a, st->text) ? NULL : "cannot write the text file";
    case STEP_CELLS:
        return app_save_cells(a, st->text) ? NULL : "cannot write the file of cells";
    case STEP_SCROLLBACK:
        return app_save_scrollback(a, st->text) ? NULL : "cannot write the scrollback file";
    case STEP_PNG:
        return app_save_png(a, st->text) ? NULL : "cannot write the picture file";
    default:
        break;
    }
    return NULL;
}

ScriptStatus script_step(Script *s, App *a, Uint64 now, int *wait_ms) {
    *wait_ms = 0;
    if (s->pos >= s->count) {
        return SCRIPT_DONE;
    }
    const Step *st = &s->steps[s->pos];
    if (!s->started) {
        const char *problem = begin_step(st, a);
        if (problem) {
            return fail(s, st, problem);
        }
        s->started = true;
        s->started_at = now;
    }

    const Screen *screen = &app_pane(a)->term.screen;
    Uint64 elapsed = now - s->started_at;
    bool done = true;
    Uint64 wake_in = 0;     /* for waits that end at a known time */
    bool can_time_out = true;
    switch (st->kind) {
    case STEP_WAIT:
        done = elapsed >= (Uint64)st->a;
        wake_in = (Uint64)st->a - elapsed;
        can_time_out = false;
        break;
    case STEP_SETTLE: {
        Uint64 last_output = app_pane(a)->last_output;
        Uint64 quiet_since = last_output > s->started_at ? last_output : s->started_at;
        done = now - quiet_since >= (Uint64)st->a;
        wake_in = (Uint64)st->a - (now - quiet_since);
        break;
    }
    case STEP_EXPECT:
    case STEP_EXPECT_ROW:
        done = screen_find(screen, st->text, st->kind == STEP_EXPECT_ROW);
        break;
    case STEP_EXPECT_CURSOR:
        done = screen->cy + 1 == st->a && screen->cx + 1 == st->b;
        break;
    case STEP_EXPECT_SHAPE:
        done = (int)screen->cursor_shape == st->a && screen->cursor_blinks == (st->b != 0);
        break;
    case STEP_EXPECT_DARK:
        done = a->renderer.cursor_dark;
        break;
    case STEP_EXPECT_LIT:
        done = !a->renderer.cursor_dark;
        break;
    case STEP_EXPECT_SCROLLED:
        done = screen->view_up == st->a;
        break;
    case STEP_EXPECT_TITLE:
        done = strcmp(app_window_title(a), st->text) == 0;
        break;
    case STEP_EXPECT_TABS:
        done = a->tab_count == st->a;
        break;
    case STEP_EXPECT_TAB:
        done = app_front_tab(a) + 1 == st->a;
        break;
    case STEP_EXPECT_TAB_NAME:
        done = st->a <= a->tab_count && strcmp(app_tab_name(a, st->a - 1), st->text) == 0;
        break;
    case STEP_EXPECT_PANES:
        done = a->tab->pane_count == st->a;
        break;
    case STEP_EXPECT_PANE:
        done = a->tab->focus + 1 == st->a;
        break;
    case STEP_EXPECT_LINK: {
        /* The window as it is drawn, not as it is about to be. */
        char *link = app_link(a);
        done = !a->need_draw && strcmp(link ? link : "none", st->text) == 0;
        free(link);
        break;
    }
    case STEP_EXPECT_QUESTION:
        done = !a->need_draw &&
               strcmp(app_question(a) ? app_question(a) : "none", st->text) == 0;
        break;
    case STEP_RESIZE:
        done = screen->cols == st->a && screen->rows == st->b;
        break;
    case STEP_WAIT_EXIT:
        done = a->shell_gone;
        break;
    default:
        break;
    }

    if (done) {
        s->pos++;
        s->started = false;
        return s->pos < s->count ? SCRIPT_RUNNING : SCRIPT_DONE;
    }
    if (can_time_out) {
        bool needs_shell = st->kind == STEP_EXPECT || st->kind == STEP_EXPECT_ROW ||
                           st->kind == STEP_EXPECT_CURSOR || st->kind == STEP_EXPECT_SHAPE ||
                           st->kind == STEP_RESIZE;
        if (needs_shell && a->shell_gone) {
            return fail_wait(s, st, a, true);
        }
        if (elapsed >= (Uint64)st->timeout_ms) {
            return fail_wait(s, st, a, false);
        }
        Uint64 left = (Uint64)st->timeout_ms - elapsed;
        if (wake_in == 0 || left < wake_in) {
            wake_in = left;
        }
    }
    *wait_ms = (int)wake_in;
    return SCRIPT_RUNNING;
}

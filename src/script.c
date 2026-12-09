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
    STEP_WAIT,
    STEP_SETTLE,
    STEP_EXPECT,
    STEP_EXPECT_ROW,
    STEP_EXPECT_CURSOR,
    STEP_RESIZE,
    STEP_TEXT,
    STEP_CELLS,
    STEP_PNG,
    STEP_WAIT_EXIT
} StepKind;

typedef struct {
    StepKind kind;
    int line;       /* line number in the script file */
    char *text;     /* what to type, look for, or the file to write */
    int a, b;       /* milliseconds, or columns and rows */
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

/* "ctrl+c", "shift+Tab", "Enter", "x". */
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
        enum { ARG_NONE, ARG_TEXT, ARG_MS, ARG_SIZE } arg;
    } commands[] = {
        {"type", STEP_TYPE, ARG_TEXT},          {"wait", STEP_WAIT, ARG_MS},
        {"settle", STEP_SETTLE, ARG_MS},        {"expect", STEP_EXPECT, ARG_TEXT},
        {"expect-row", STEP_EXPECT_ROW, ARG_TEXT}, {"resize", STEP_RESIZE, ARG_SIZE},
        {"expect-cursor", STEP_EXPECT_CURSOR, ARG_SIZE},
        {"text", STEP_TEXT, ARG_TEXT},          {"png", STEP_PNG, ARG_TEXT},
        {"cells", STEP_CELLS, ARG_TEXT},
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
        case ARG_SIZE:
            ok = parse_ints(arg, 2, &st->a, &st->b) && st->a > 0 && st->b > 0;
            if (!ok) {
                snprintf(problem, cap, "%s needs two numbers, for example %s %s",
                         commands[i].word, commands[i].word,
                         commands[i].kind == STEP_RESIZE ? "100 30" : "3 1");
            }
            break;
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
static void describe_wait(const Step *st, const Screen *screen, char *out, size_t cap) {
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

static ScriptStatus fail_wait(Script *s, const Step *st, const Screen *screen, bool shell_gone) {
    char what[400];
    describe_wait(st, screen, what, sizeof what);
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

/* Does the step's action. Returns NULL, or why it could not be done. */
static const char *begin_step(const Step *st, App *a) {
    bool needs_shell = st->kind == STEP_TYPE || st->kind == STEP_KEY || st->kind == STEP_RESIZE;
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
    case STEP_RESIZE:
        app_request_grid(a, st->a, st->b);
        break;
    case STEP_TEXT:
        return app_save_text(a, st->text) ? NULL : "cannot write the text file";
    case STEP_CELLS:
        return app_save_cells(a, st->text) ? NULL : "cannot write the file of cells";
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

    const Screen *screen = &a->term.screen;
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
        Uint64 quiet_since = a->last_output > s->started_at ? a->last_output : s->started_at;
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
                           st->kind == STEP_EXPECT_CURSOR || st->kind == STEP_RESIZE;
        if (needs_shell && a->shell_gone) {
            return fail_wait(s, st, screen, true);
        }
        if (elapsed >= (Uint64)st->timeout_ms) {
            return fail_wait(s, st, screen, false);
        }
        Uint64 left = (Uint64)st->timeout_ms - elapsed;
        if (wake_in == 0 || left < wake_in) {
            wake_in = left;
        }
    }
    *wait_ms = (int)wake_in;
    return SCRIPT_RUNNING;
}

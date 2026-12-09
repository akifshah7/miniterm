#include <errno.h>
#include <glob.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "term.h"
#include "util.h"
#include "width.h"

/*
 * The conformance suite: cases that are nothing but the bytes a terminal
 * is given and the screen it has to end up with. No window, no shell, no
 * clock. The cases are in the files beside this one, grouped by what they
 * are about; README.md there says how a case is written.
 *
 *     build/conformance                 every .txt file in tests/conformance
 *     build/conformance FILE...         these files
 *     build/conformance -v ...          also name each case that passes
 *     build/conformance --dump DIR ...  run nothing: write each case's
 *                                       bytes and screen into DIR, for
 *                                       another terminal to be tried on
 *                                       them (tmux.sh)
 *
 * Every case is fed to a new terminal twice, whole and one byte at a
 * time, and has to end with its screen both times: how output is cut into
 * reads may not matter. Exit status 0 when all cases pass, 1 when one
 * fails, 2 when a file cannot be read as cases.
 */

typedef struct {
    char *name;
    char *file; /* where it is, for messages */
    int line;
    uint8_t *in;
    size_t in_len;
    char *in_text; /* as written, the "in:" lines joined */
    char **rows;   /* what is between the bars, blanks at the end taken off */
    int nrows;
    int cols;
} Case;

typedef struct {
    Case *cases;
    size_t count, cap;
} Cases;

static void bad_file(const char *file, int line, const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "%s:%d: ", file, line);
    vfprintf(stderr, fmt, args);
    fputc('\n', stderr);
    va_end(args);
    exit(2);
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* Adds the bytes that an "in:" line stands for to the case. */
static void add_input(Case *c, const char *text, const char *file, int line) {
    size_t len = strlen(text);
    c->in = xrealloc(c->in, c->in_len + len + 1);
    for (const char *p = text; *p; p++) {
        uint8_t byte = (uint8_t)*p;
        if (*p == '\\') {
            p++;
            switch (*p) {
            case 'e': byte = 0x1b; break;
            case 'n': byte = '\n'; break;
            case 'r': byte = '\r'; break;
            case 't': byte = '\t'; break;
            case 'b': byte = '\b'; break;
            case 'a': byte = '\a'; break;
            case 's': byte = ' '; break;
            case '\\': byte = '\\'; break;
            case 'x': {
                int high = hex_digit(p[1]);
                int low = high < 0 ? -1 : hex_digit(p[2]);
                if (low < 0) {
                    bad_file(file, line, "\\x needs two hexadecimal digits, as in \\x1b");
                }
                byte = (uint8_t)(high * 16 + low);
                p += 2;
                break;
            }
            case '\0':
                bad_file(file, line, "a backslash at the end of the line; a backslash itself "
                                     "is written \\\\");
                break;
            default:
                bad_file(file, line, "\\%c is not known: there are \\e \\n \\r \\t \\b \\a \\s "
                                     "\\\\ and \\xHH",
                         *p);
            }
        }
        c->in[c->in_len++] = byte;
    }
    size_t had = c->in_text ? strlen(c->in_text) : 0;
    c->in_text = xrealloc(c->in_text, had + len + 1);
    memcpy(c->in_text + had, text, len + 1);
}

/* How many cells a row of a picture takes. */
static int cells_of(const char *text, const char *file, int line) {
    int cells = 0;
    size_t len = strlen(text);
    for (size_t at = 0; at < len;) {
        uint32_t cp;
        size_t n = utf8_decode((const unsigned char *)text + at, len - at, &cp);
        if (n == 0) {
            bad_file(file, line, "the row is not UTF-8");
        }
        cells += char_width(cp);
        at += n;
    }
    return cells;
}

/* Adds a row of the picture, "|...|", to the case. */
static void add_row(Case *c, char *text, const char *file, int line) {
    size_t len = strlen(text);
    if (len < 2 || text[len - 1] != '|') {
        bad_file(file, line, "a row of the screen is written between two bars: |like this |");
    }
    text[len - 1] = '\0';
    text++;
    int cells = cells_of(text, file, line);
    if (cells < 1) {
        bad_file(file, line, "a screen has at least one column");
    }
    if (c->nrows > 0 && cells != c->cols) {
        bad_file(file, line, "this row is %d cells wide and the ones above it %d", cells,
                 c->cols);
    }
    c->cols = cells;
    len = strlen(text);
    while (len > 0 && text[len - 1] == ' ') {
        text[--len] = '\0';
    }
    c->rows = xrealloc(c->rows, (size_t)(c->nrows + 1) * sizeof *c->rows);
    c->rows[c->nrows++] = xstrdup(text);
}

static void end_case(const Case *c, const char *file, int line) {
    if (c && c->nrows == 0) {
        bad_file(file, line, "the case \"%s\" (line %d) has no screen", c->name, c->line);
    }
}

static void load(Cases *all, const char *file) {
    FILE *f = fopen(file, "r");
    if (!f) {
        fprintf(stderr, "cannot read %s: %s\n", file, strerror(errno));
        exit(2);
    }
    char *text = NULL;
    size_t cap = 0;
    Case *c = NULL;
    bool in_screen = false;
    int line = 0;
    size_t first = all->count;
    while (getline(&text, &cap, f) >= 0) {
        line++;
        size_t len = strlen(text);
        if (len > 0 && text[len - 1] == '\n') {
            text[--len] = '\0';
        }
        if (in_screen && text[0] == '|') {
            add_row(c, text, file, line);
            continue;
        }
        in_screen = false;
        if (text[0] == '\0' || text[0] == '#') {
            continue;
        }
        if (strncmp(text, "case:", 5) == 0) {
            end_case(c, file, line);
            const char *name = text + 5 + strspn(text + 5, " ");
            if (*name == '\0') {
                bad_file(file, line, "a case needs a name after \"case:\"");
            }
            if (all->count == all->cap) {
                all->cap = all->cap ? all->cap * 2 : 64;
                all->cases = xrealloc(all->cases, all->cap * sizeof *all->cases);
            }
            c = &all->cases[all->count++];
            memset(c, 0, sizeof *c);
            c->name = xstrdup(name);
            c->file = xstrdup(file);
            c->line = line;
        } else if (!c) {
            bad_file(file, line, "expected \"case: NAME\" before anything else");
        } else if (strncmp(text, "in:", 3) == 0) {
            if (c->nrows > 0) {
                bad_file(file, line, "\"in:\" after the screen; a new case begins with "
                                     "\"case: NAME\"");
            }
            /* One blank after the colon is not part of the bytes. */
            add_input(c, text + 3 + (text[3] == ' '), file, line);
        } else if (strcmp(text, "screen:") == 0) {
            if (c->nrows > 0) {
                bad_file(file, line, "the case \"%s\" has a screen already", c->name);
            }
            in_screen = true;
        } else {
            bad_file(file, line, "expected \"case: NAME\", \"in: BYTES\", \"screen:\" or a row "
                                 "of the screen between bars");
        }
    }
    end_case(c, file, line);
    if (all->count == first) {
        bad_file(file, line, "there are no cases in this file");
    }
    free(text);
    fclose(f);
}

/* The screen a terminal has after the case's bytes, as rows without the
 * blanks at their ends; piece is how many bytes it is given at a time. */
static char **screen_after(const Case *c, size_t piece) {
    Term t;
    term_init(&t, c->cols, c->nrows);
    for (size_t at = 0; at < c->in_len; at += piece) {
        term_feed(&t, c->in + at, c->in_len - at < piece ? c->in_len - at : piece);
    }
    char **rows = xmalloc((size_t)c->nrows * sizeof *rows);
    for (int y = 0; y < c->nrows; y++) {
        rows[y] = xmalloc((size_t)c->cols * CELL_TEXT_MAX + 1);
        screen_row_text(&t.screen, y, rows[y]);
    }
    term_free(&t);
    return rows;
}

static bool same_rows(const Case *c, char **rows) {
    for (int y = 0; y < c->nrows; y++) {
        if (strcmp(rows[y], c->rows[y]) != 0) {
            return false;
        }
    }
    return true;
}

static void free_rows(const Case *c, char **rows) {
    for (int y = 0; y < c->nrows; y++) {
        free(rows[y]);
    }
    free(rows);
}

/* A row as the files have it: between bars, as wide as the screen. */
static void print_row(const Case *c, const char *row) {
    int pad = c->cols - cells_of(row, c->file, c->line);
    printf("|%s%*s|", row, pad > 0 ? pad : 0, "");
}

static void print_difference(const Case *c, char **got, const char *how) {
    printf("FAIL %s:%d: %s\n", c->file, c->line, c->name);
    printf("     in: %s\n", c->in_text ? c->in_text : "");
    printf("     %-*s  the terminal's, %s\n", c->cols + 2, "the case's screen", how);
    for (int y = 0; y < c->nrows; y++) {
        printf("     ");
        print_row(c, c->rows[y]);
        /* The heading may be wider than the screen. */
        int heading = (int)strlen("the case's screen");
        printf("%*s  ", heading > c->cols + 2 ? heading - c->cols - 2 : 0, "");
        print_row(c, got[y]);
        printf("%s\n", strcmp(got[y], c->rows[y]) != 0 ? "  <-" : "");
    }
}

static bool run(const Case *c) {
    char **whole = screen_after(c, c->in_len > 0 ? c->in_len : 1);
    char **bytes = screen_after(c, 1);
    bool ok = true;
    if (!same_rows(c, whole)) {
        print_difference(c, whole, "given the bytes at once");
        ok = false;
    } else if (!same_rows(c, bytes)) {
        print_difference(c, bytes, "given one byte at a time");
        ok = false;
    }
    free_rows(c, whole);
    free_rows(c, bytes);
    return ok;
}

/* "tests/conformance/cursor-cuu.txt" -> "cursor-cuu" */
static void stem_of(const char *file, char *stem, size_t size) {
    const char *slash = strrchr(file, '/');
    snprintf(stem, size, "%s", slash ? slash + 1 : file);
    char *dot = strrchr(stem, '.');
    if (dot) {
        *dot = '\0';
    }
}

/* For another terminal to be tried on the cases: for each, DIR/STEM-NN.in
 * with the bytes and DIR/STEM-NN.screen with the rows, blanks at their
 * ends taken off, and one line in DIR/cases: STEM-NN COLS ROWS FILE:LINE
 * NAME. */
static int dump(const Cases *all, const char *dir) {
    char path[4096], stem[256], last[256] = "";
    snprintf(path, sizeof path, "%s/cases", dir);
    FILE *list = fopen(path, "w");
    if (!list) {
        fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
        return 2;
    }
    int number = 0;
    for (size_t i = 0; i < all->count; i++) {
        const Case *c = &all->cases[i];
        stem_of(c->file, stem, sizeof stem);
        number = strcmp(stem, last) == 0 ? number + 1 : 1;
        snprintf(last, sizeof last, "%s", stem);

        snprintf(path, sizeof path, "%s/%s-%02d.in", dir, stem, number);
        FILE *f = fopen(path, "wb");
        if (!f || fwrite(c->in, 1, c->in_len, f) != c->in_len || fclose(f) != 0) {
            fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
            return 2;
        }
        snprintf(path, sizeof path, "%s/%s-%02d.screen", dir, stem, number);
        f = fopen(path, "w");
        if (!f) {
            fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
            return 2;
        }
        for (int y = 0; y < c->nrows; y++) {
            fprintf(f, "%s\n", c->rows[y]);
        }
        if (fclose(f) != 0) {
            fprintf(stderr, "cannot write %s: %s\n", path, strerror(errno));
            return 2;
        }
        fprintf(list, "%s-%02d %d %d %s:%d %s\n", stem, number, c->cols, c->nrows, c->file,
                c->line, c->name);
    }
    if (fclose(list) != 0) {
        fprintf(stderr, "cannot write %s/cases: %s\n", dir, strerror(errno));
        return 2;
    }
    return 0;
}

int main(int argc, char **argv) {
    bool verbose = false;
    const char *dump_dir = NULL;
    Cases all = {NULL, 0, 0};
    int files = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-v") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) {
            dump_dir = argv[++i];
        } else if (argv[i][0] == '-') {
            fprintf(stderr, "usage: conformance [-v] [--dump DIR] [FILE...]\n");
            return 2;
        } else {
            load(&all, argv[i]);
            files++;
        }
    }
    if (files == 0) {
        glob_t found;
        if (glob("tests/conformance/*.txt", 0, NULL, &found) != 0) {
            fprintf(stderr, "there are no cases in tests/conformance/ (run from the top of "
                            "the repository, or name the files)\n");
            return 2;
        }
        for (size_t i = 0; i < found.gl_pathc; i++) {
            load(&all, found.gl_pathv[i]);
            files++;
        }
        globfree(&found);
    }
    if (dump_dir) {
        return dump(&all, dump_dir);
    }

    /* A line for every file, as the unit tests have one for every suite. */
    size_t failed = 0;
    for (size_t i = 0; i < all.count;) {
        size_t end = i, file_failed = 0;
        while (end < all.count && strcmp(all.cases[end].file, all.cases[i].file) == 0) {
            end++;
        }
        for (size_t k = i; k < end; k++) {
            bool ok = run(&all.cases[k]);
            file_failed += !ok;
            if (ok && verbose) {
                printf("     passes: %s\n", all.cases[k].name);
            }
        }
        char stem[256];
        stem_of(all.cases[i].file, stem, sizeof stem);
        printf("%-4s %s: %zu cases", file_failed ? "FAIL" : "ok", stem, end - i);
        if (file_failed) {
            printf(", %zu failed", file_failed);
        }
        printf("\n");
        failed += file_failed;
        i = end;
    }
    printf("%zu conformance cases in %d files, %zu failed\n", all.count, files, failed);
    return failed ? 1 : 0;
}

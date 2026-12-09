#include "url.h"

#include <string.h>

#include "util.h"

static const char *const schemes[] = {"http://", "https://", "ftp://", "file://"};

static bool letter_or_digit(uint32_t ch) {
    return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
}

/* The characters an address is written with (RFC 3986). */
static bool address_char(uint32_t ch) {
    return letter_or_digit(ch) ||
           (ch > ' ' && ch < 0x7f && strchr("-._~:/?#[]@!$&'()*+,;=%", (int)ch));
}

/* The character in a cell; a blank where the line has no cell. A letter
 * with a mark on it is a character outside ASCII, whatever the letter is,
 * and the mark stands for it here. The second cell of a wide character
 * has CELL_NONE, which no address is written with either. */
static uint32_t char_at(const Screen *s, Pos p) {
    int len;
    bool wrapped;
    const Cell *cells = screen_line(s, p.line, &len, &wrapped);
    if (!cells || p.col >= len) {
        return ' ';
    }
    return cells[p.col].marks[0] ? cells[p.col].marks[0] : cells[p.col].ch;
}

/* To the cell before, or after, in the text: across the right edge where
 * a line runs on into the next. False where the line begins, or ends. */
static bool step_left(const Screen *s, Pos *p) {
    int len;
    bool wrapped;
    if (p->col > 0) {
        p->col--;
        return true;
    }
    if (!screen_runs_on(s, p->line - 1) || !screen_line(s, p->line - 1, &len, &wrapped) ||
        len == 0) {
        return false;
    }
    p->line--;
    p->col = len - 1;
    return true;
}

static bool step_right(const Screen *s, Pos *p) {
    int len;
    bool wrapped;
    if (!screen_line(s, p->line, &len, &wrapped)) {
        return false;
    }
    if (p->col + 1 < len) {
        p->col++;
        return true;
    }
    if (!screen_runs_on(s, p->line)) {
        return false;
    }
    p->line++;
    p->col = 0;
    return true;
}

/* How many characters the scheme is long that stands at run[i], with its
 * colon and slashes; 0 when none does. */
static int scheme_at(const uint32_t *run, int len, int i) {
    for (size_t k = 0; k < sizeof schemes / sizeof schemes[0]; k++) {
        int n = (int)strlen(schemes[k]);
        bool same = n <= len - i;
        for (int j = 0; same && j < n; j++) {
            uint32_t ch = run[i + j];
            same = (ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch) == (uint32_t)schemes[k][j];
        }
        if (same) {
            return n;
        }
    }
    return 0;
}

/* The address in a run of address characters that character `at` of it is
 * part of: from run[*from] up to but not including run[*to]. The first
 * place in the run where an address begins is where the address begins:
 * one that has another in it, as a parameter, is one address. */
static bool address_in(const uint32_t *run, int len, int at, int *from, int *to) {
    for (int i = 0; i <= at; i++) {
        int scheme = scheme_at(run, len, i);
        if (scheme == 0 || (i > 0 && letter_or_digit(run[i - 1]))) {
            continue;
        }
        /* Closing brackets that have no opening one. */
        int round = 0, square = 0;
        for (int j = i; j < len; j++) {
            round += (run[j] == ')') - (run[j] == '(');
            square += (run[j] == ']') - (run[j] == '[');
        }
        int end = len;
        while (end > i + scheme) {
            uint32_t ch = run[end - 1];
            if (ch == ')' && round > 0) {
                round--;
            } else if (ch == ']' && square > 0) {
                square--;
            } else if (!strchr(".,;:!?'", (int)ch)) {
                break;
            }
            end--;
        }
        *from = i;
        *to = end;
        return end > i + scheme && at < end; /* a scheme and nothing after it is none */
    }
    return false;
}

bool url_at(const Screen *s, int64_t line, int col, Pos *start, Pos *end) {
    Pos first = {line, col};
    if (col < 0 || !address_char(char_at(s, first))) {
        return false;
    }
    /* Back to where the run of address characters begins that the cell
     * is in, and from there through all of it. */
    int at = 0;
    for (Pos p = first; step_left(s, &p) && address_char(char_at(s, p)); at++) {
        if (at + 1 == URL_MAX) {
            return false;
        }
        first = p;
    }
    uint32_t run[URL_MAX];
    int len = 0;
    Pos p = first;
    do {
        if (len == URL_MAX) {
            return false;
        }
        run[len++] = char_at(s, p);
    } while (step_right(s, &p) && address_char(char_at(s, p)));

    int from, to;
    if (!address_in(run, len, at, &from, &to)) {
        return false;
    }
    for (int i = 0; i < from; i++) {
        step_right(s, &first);
    }
    Pos last = first;
    for (int i = from; i < to - 1; i++) {
        step_right(s, &last);
    }
    *start = first;
    *end = (Pos){last.line, last.col + 1};
    return true;
}

char *url_text(const Screen *s, Pos start, Pos end) {
    size_t cap = 64, n = 0;
    char *text = xmalloc(cap);
    for (Pos p = start;;) {
        if (n + 5 > cap) {
            cap *= 2;
            text = xrealloc(text, cap);
        }
        n += (size_t)utf8_encode(char_at(s, p), text + n);
        if ((p.line == end.line && p.col == end.col - 1) || !step_right(s, &p)) {
            break;
        }
    }
    text[n] = '\0';
    return text;
}

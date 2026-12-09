#include "select.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"

/* Characters that make up a word besides letters, digits and everything
 * outside ASCII: those of file names, options and web addresses, so that a
 * double click takes a whole path or URL. */
#define WORD_PUNCTUATION "-_.,/~:@%+=?&#"

typedef enum { BLANK, WORD, OTHER } CharClass;

static CharClass class_of(uint32_t ch) {
    if (ch == ' ') {
        return BLANK;
    }
    bool alnum = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z');
    return alnum || ch >= 0x80 || strchr(WORD_PUNCTUATION, (int)ch) ? WORD : OTHER;
}

static bool before(Pos a, Pos b) {
    return a.line < b.line || (a.line == b.line && a.col < b.col);
}

/* The character in a cell; a blank where the line has no cell. A cell
 * with no character of its own counts as the one before it: the second
 * half of a wide character is that character, and the cell left over
 * where a wide character went to the next line is as if it were not
 * there. */
static uint32_t char_at(const Screen *s, int64_t line, int col) {
    int len;
    bool wrapped;
    const Cell *cells = screen_line(s, line, &len, &wrapped);
    if (!cells || col >= len) {
        return ' ';
    }
    while (col > 0 && cells[col].ch == CELL_NONE) {
        col--;
    }
    return cells[col].ch == CELL_NONE ? ' ' : cells[col].ch;
}

/* True if the line runs on into the next one, which is there. */
static bool runs_on(const Screen *s, int64_t line) {
    int len;
    bool wrapped = false, next;
    return screen_line(s, line, &len, &wrapped) && wrapped && screen_line(s, line + 1, &len, &next);
}

/* How many cells of a line hold its text: up to the last one that is not
 * blank, or all of them when the line runs on into the next. */
static int text_end(const Screen *s, int64_t line) {
    int len;
    bool wrapped;
    const Cell *cells = screen_line(s, line, &len, &wrapped);
    if (!cells) {
        return 0;
    }
    if (wrapped) {
        return len;
    }
    while (len > 0 && cell_is_blank(&cells[len - 1])) {
        len--;
    }
    return len;
}

/* A place in the blank rest of a line, after its text, is past the end
 * of the line: the rest is taken whole or not at all, and taking it takes
 * the newline. */
static Pos snap(const Screen *s, Pos p) {
    if (p.col > text_end(s, p.line)) {
        p.col = s->cols + 1;
    }
    return p;
}

/* The stretch of characters of one class around a cell: a word, or the
 * blanks between two. It goes on across the right edge where a line runs
 * on into the next. Any other character stands alone. */
static void word_at(const Screen *s, int64_t line, int cell, Pos *from, Pos *to) {
    CharClass class = class_of(char_at(s, line, cell));
    *from = (Pos){line, cell};
    *to = (Pos){line, cell + 1};
    if (class == OTHER) {
        return;
    }
    for (;;) {
        Pos p = *from;
        if (p.col > 0) {
            p.col--;
        } else if (runs_on(s, p.line - 1)) {
            p.line--;
            p.col = s->cols - 1;
        } else {
            break;
        }
        if (class_of(char_at(s, p.line, p.col)) != class) {
            break;
        }
        *from = p;
    }
    for (;;) {
        Pos p = *to; /* the cell right of the edge */
        if (p.col >= s->cols) {
            if (!runs_on(s, p.line)) {
                break;
            }
            p.line++;
            p.col = 0;
        }
        if (class_of(char_at(s, p.line, p.col)) != class) {
            break;
        }
        *to = (Pos){p.line, p.col + 1};
    }
    if (class == BLANK) {
        *to = snap(s, *to);
    }
}

/* The whole line, with the lines it runs on from and into. */
static void line_at(const Screen *s, int64_t line, Pos *from, Pos *to) {
    int64_t first = line, last = line;
    while (runs_on(s, first - 1)) {
        first--;
    }
    while (runs_on(s, last)) {
        last++;
    }
    *from = (Pos){first, 0};
    *to = (Pos){last, s->cols + 1};
}

/* The edge between two characters nearest to the pointer. On a wide
 * character that is the edge before it when the pointer is in its first
 * cell and the one after it when it is in its second: the middle of the
 * character is the line between the two cells. */
static Pos edge_at(const Screen *s, SelectPoint at) {
    int len;
    bool wrapped;
    const Cell *cells = screen_line(s, at.line, &len, &wrapped);
    Pos p = {at.line, at.edge};
    if (cells && at.cell >= 0 && at.cell < len) {
        if (cell_is_tail(cells, at.cell)) {
            p.col = at.cell + 1;
        } else if (at.cell + 1 < len && cell_is_tail(cells, at.cell + 1)) {
            p.col = at.cell;
        }
    }
    return p;
}

/* What the pointer is on, in the unit being selected by. */
static void unit_at(const Selector *sel, const Screen *s, SelectPoint at, Pos *from, Pos *to) {
    switch (sel->unit) {
    case SELECT_WORDS:
        word_at(s, at.line, at.cell, from, to);
        break;
    case SELECT_LINES:
        line_at(s, at.line, from, to);
        break;
    default:
        *from = *to = snap(s, edge_at(s, at));
        break;
    }
}

void select_press(Selector *sel, Screen *s, SelectPoint at, int clicks) {
    sel->active = true;
    sel->unit = (SelectUnit)((clicks < 1 ? 0 : clicks - 1) % 3);
    unit_at(sel, s, at, &sel->from, &sel->to);
    screen_select(s, sel->from, sel->to);
}

void select_extend(Selector *sel, Screen *s, SelectPoint at) {
    if (!s->selected) {
        select_press(sel, s, at, 1);
        return;
    }
    Pos here = edge_at(s, at), start = s->sel_start, end = s->sel_end;
    bool start_moves;
    if (!before(start, here)) {
        start_moves = true;
    } else if (!before(here, end)) {
        start_moves = false;
    } else { /* inside it: by lines first, by columns when those are level */
        int64_t down = here.line - start.line, up = end.line - here.line;
        start_moves = down < up || (down == up && here.col - start.col < end.col - here.col);
    }
    sel->active = true;
    sel->from = sel->to = start_moves ? end : start;
    select_move(sel, s, at);
}

void select_move(Selector *sel, Screen *s, SelectPoint at) {
    if (!sel->active) {
        return;
    }
    if (sel->from.line < screen_first_line(s)) {
        sel->active = false;
        screen_clear_selection(s);
        return;
    }
    Pos from, to;
    unit_at(sel, s, at, &from, &to);
    screen_select(s, before(sel->from, from) ? sel->from : from, before(to, sel->to) ? sel->to : to);
}

void select_release(Selector *sel) {
    sel->active = false;
}

char *select_text(const Screen *s) {
    if (!s->selected) {
        return NULL;
    }
    size_t lines = (size_t)(s->sel_end.line - s->sel_start.line) + 1;
    char *text = xmalloc(lines * ((size_t)s->cols * CELL_TEXT_MAX + 1) + 1);
    size_t n = 0;
    for (int64_t line = s->sel_start.line; line <= s->sel_end.line; line++) {
        int len;
        bool wrapped;
        const Cell *cells = screen_line(s, line, &len, &wrapped);
        if (!cells) {
            continue;
        }
        bool last = line == s->sel_end.line;
        int from = line == s->sel_start.line ? s->sel_start.col : 0;
        int to = last ? s->sel_end.col : s->cols;
        int end = text_end(s, line);
        for (int x = from; x < to && x < end; x++) {
            n += cell_text(&cells[x], text + n);
        }
        if (!runs_on(s, line) && (!last || to > s->cols)) {
            text[n++] = '\n';
        }
    }
    text[n] = '\0';
    return text;
}

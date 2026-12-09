#include "search.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"
#include "width.h"

/* One line of text as it was written, with all the rows it takes in the
 * window put end to end: every character, and after each the marks on it.
 * A wide character is there once, and a cell that has no character of its
 * own not at all. */
typedef struct {
    int64_t first, last; /* the numbers of its first and last row */
    uint32_t *text;
    int *col; /* the cell of its row that each of them is in */
    int len, cap;
    int *row_start; /* where in text each row begins, and after the last, len */
    int rows_cap;
} Joined;

static bool same(Pos a, Pos b) {
    return a.line == b.line && a.col == b.col;
}

static void add(Joined *j, uint32_t ch, int col) {
    if (j->len == j->cap) {
        j->cap = j->cap ? j->cap * 2 : 128;
        j->text = xrealloc(j->text, (size_t)j->cap * sizeof(uint32_t));
        j->col = xrealloc(j->col, (size_t)j->cap * sizeof(int));
    }
    j->text[j->len] = ch;
    j->col[j->len++] = col;
}

/* Puts together the line that the row numbered `line` is part of. */
static void join(const Screen *s, int64_t line, Joined *j) {
    j->first = j->last = line;
    while (screen_runs_on(s, j->first - 1)) {
        j->first--;
    }
    while (screen_runs_on(s, j->last)) {
        j->last++;
    }
    int rows = (int)(j->last - j->first) + 1;
    if (rows + 1 > j->rows_cap) {
        j->rows_cap = rows + 1;
        j->row_start = xrealloc(j->row_start, (size_t)j->rows_cap * sizeof(int));
    }
    j->len = 0;
    for (int r = 0; r < rows; r++) {
        int len = 0;
        bool wrapped;
        const Cell *cells = screen_line(s, j->first + r, &len, &wrapped);
        /* The blanks at the end of a row that runs on are part of the
         * text; those at the end of the line are the empty rest of it. */
        while (r == rows - 1 && len > 0 && cell_is_blank(&cells[len - 1])) {
            len--;
        }
        j->row_start[r] = j->len;
        for (int x = 0; x < len; x++) {
            if (cells[x].ch == CELL_NONE) {
                continue;
            }
            add(j, cells[x].ch, x);
            for (int m = 0; m < CELL_MARKS && cells[x].marks[m]; m++) {
                add(j, cells[x].marks[m], x);
            }
        }
    }
    j->row_start[rows] = j->len;
}

/* True if a cell's text begins at i: there is a character there and not a
 * mark on the one before, or the line ends there. */
static bool cell_starts(const Joined *j, int i) {
    return i == j->len || char_width(j->text[i]) > 0;
}

/* Where in the joined line the character of a cell is. A cell with none
 * of its own counts as the one before it, and a cell in the empty rest of
 * its row as the last one of the row; where there is none in the row,
 * that is whatever comes before the row. */
static int index_of(const Joined *j, Pos p) {
    int r = (int)(p.line - j->first);
    int col = p.col < 0 ? 0 : p.col;
    int i = j->row_start[r + 1] - 1;
    while (i >= j->row_start[r] && (j->col[i] > col || !cell_starts(j, i))) {
        i--;
    }
    return i;
}

/* The cell that holds character i of the joined line. */
static Pos cell_of(const Joined *j, int i) {
    int low = 0, high = (int)(j->last - j->first);
    while (low < high) {
        int mid = (low + high + 1) / 2;
        if (j->row_start[mid] <= i) {
            low = mid;
        } else {
            high = mid - 1;
        }
    }
    return (Pos){j->first + low, j->col[i]};
}

static uint32_t lower(uint32_t ch) {
    return ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch;
}

/* The text stands at i, and takes all of the cells it is in: it begins
 * with a cell's character and ends with the last mark of one. */
static bool stands_at(const Joined *j, int i, const uint32_t *text, int len, bool any_case) {
    for (int k = 0; k < len; k++) {
        uint32_t ch = j->text[i + k];
        if ((any_case ? lower(ch) : ch) != text[k]) {
            return false;
        }
    }
    return cell_starts(j, i) && cell_starts(j, i + len);
}

bool search_find(const Screen *s, const uint32_t *text, int len, Pos from, bool up, Pos *start,
                 Pos *end) {
    int64_t oldest = screen_first_line(s), newest = s->scrolled_off + s->rows - 1;
    if (len <= 0 || from.line < oldest) {
        return false; /* a line that has been dropped is not a place to look from */
    }
    if (from.line > newest) {
        if (!up) {
            return false;
        }
        from = (Pos){newest, s->cols};
    }
    bool any_case = true;
    for (int k = 0; k < len; k++) {
        any_case = any_case && lower(text[k]) == text[k];
    }

    Joined j = {0};
    int found = -1;
    join(s, from.line, &j);
    /* The first line is looked through up to the cell, or from after it;
     * every line after that whole. */
    int at = index_of(&j, from);
    for (;;) {
        if (up) {
            for (int i = at < j.len - len ? at : j.len - len; i >= 0 && found < 0; i--) {
                found = stands_at(&j, i, text, len, any_case) ? i : -1;
            }
        } else {
            for (int i = at + 1; i <= j.len - len && found < 0; i++) {
                found = stands_at(&j, i, text, len, any_case) ? i : -1;
            }
        }
        int64_t next = up ? j.first - 1 : j.last + 1;
        if (found >= 0 || next < oldest || next > newest) {
            break;
        }
        join(s, next, &j);
        at = up ? j.len : -1;
    }
    if (found >= 0) {
        /* The edge after the last cell, of which a wide character has
         * two. */
        int final = found + len - 1;
        while (!cell_starts(&j, final)) {
            final--;
        }
        Pos last = cell_of(&j, final);
        *start = cell_of(&j, found);
        *end = (Pos){last.line, last.col + char_width(j.text[final])};
    }
    free(j.text);
    free(j.col);
    free(j.row_start);
    return found >= 0;
}

void search_open(Search *q, const Screen *s) {
    q->open = true;
    q->len = 0;
    q->found = false;
    q->origin = (Pos){screen_view_top(s) + s->rows - 1, s->cols};
}

void search_close(Search *q) {
    q->open = false;
}

/* The hit is what is selected. */
static bool hit_selected(const Search *q, const Screen *s) {
    return q->found && s->selected && same(s->sel_start, q->hit_start) &&
           same(s->sel_end, q->hit_end);
}

/* Selects the hit and brings it into the window. */
static void show_hit(const Search *q, Screen *s) {
    screen_select(s, q->hit_start, q->hit_end);
    int64_t row = q->hit_start.line - screen_view_top(s);
    if (row < 0 || row >= s->rows) {
        int64_t top = q->hit_start.line - s->rows / 2;
        screen_scroll_view(s, (int)(s->scrolled_off - top) - s->view_up);
    }
}

/* Looks for the text up from where the search stands. */
static void look(Search *q, Screen *s) {
    bool was_selected = hit_selected(q, s);
    q->found = search_find(s, q->text, q->len, q->origin, true, &q->hit_start, &q->hit_end);
    if (q->found) {
        show_hit(q, s);
    } else if (was_selected) {
        screen_clear_selection(s);
    }
}

void search_type(Search *q, Screen *s, const char *utf8) {
    const unsigned char *p = (const unsigned char *)utf8;
    size_t left = strlen(utf8);
    int before = q->len;
    while (left > 0 && q->len < SEARCH_MAX) {
        uint32_t cp;
        size_t n = utf8_decode(p, left, &cp);
        if (n > 0 && cp >= 0x20 && cp != 0x7f && !(cp >= 0x80 && cp < 0xa0)) {
            q->text[q->len++] = cp;
        }
        p += n ? n : 1;
        left -= n ? n : 1;
    }
    if (q->len != before) {
        look(q, s);
    }
}

void search_erase(Search *q, Screen *s) {
    if (q->len > 0) {
        while (q->len > 1 && char_width(q->text[q->len - 1]) == 0) {
            q->len--;
        }
        q->len--;
        look(q, s);
    }
}

void search_step(Search *q, Screen *s, bool older) {
    if (q->len == 0) {
        return;
    }
    /* The hit to go on from has to be there still: its text may have
     * been written over or dropped since. Then the search starts over. */
    Pos start, end;
    if (!q->found || !search_find(s, q->text, q->len, q->hit_start, true, &start, &end) ||
        !same(start, q->hit_start) || !same(end, q->hit_end)) {
        look(q, s);
        return;
    }
    /* Further up is at or before the cell before the hit's first, which
     * at the left edge is the end of the row above. */
    Pos from = q->hit_start;
    if (older) {
        from = from.col > 0 ? (Pos){from.line, from.col - 1} : (Pos){from.line - 1, s->cols};
    }
    if (search_find(s, q->text, q->len, from, older, &start, &end)) {
        q->hit_start = q->origin = start;
        q->hit_end = end;
    }
    show_hit(q, s);
}

void search_again(Search *q, Screen *s) {
    q->origin = (Pos){screen_view_top(s) + s->rows - 1, s->cols};
    q->found = false;
    look(q, s);
}

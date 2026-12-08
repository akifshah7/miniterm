#include "screen.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"

static void line_blank(Line *l, int from, int to) {
    for (int x = from; x < to; x++) {
        l->cells[x].ch = ' ';
    }
    l->dirty = true;
}

static Line line_new(int cols) {
    Line l = {xmalloc((size_t)cols * sizeof(Cell)), false, true};
    line_blank(&l, 0, cols);
    return l;
}

static void mark_all_dirty(Screen *s) {
    for (int y = 0; y < s->rows; y++) {
        s->lines[y].dirty = true;
    }
}

void screen_init(Screen *s, int cols, int rows) {
    memset(s, 0, sizeof *s);
    s->cols = cols < 1 ? 1 : cols;
    s->rows = rows < 1 ? 1 : rows;
    s->lines = xmalloc((size_t)s->rows * sizeof(Line));
    for (int y = 0; y < s->rows; y++) {
        s->lines[y] = line_new(s->cols);
    }
}

void screen_free(Screen *s) {
    for (int y = 0; y < s->rows; y++) {
        free(s->lines[y].cells);
    }
    free(s->lines);
    memset(s, 0, sizeof *s);
}

void screen_resize(Screen *s, int cols, int rows) {
    if (cols < 1) {
        cols = 1;
    }
    if (rows < 1) {
        rows = 1;
    }

    if (rows < s->rows) {
        int drop_top = s->cy - (rows - 1);
        if (drop_top < 0) {
            drop_top = 0;
        }
        for (int y = 0; y < s->rows; y++) {
            if (y < drop_top || y >= drop_top + rows) {
                free(s->lines[y].cells);
            }
        }
        memmove(s->lines, s->lines + drop_top, (size_t)rows * sizeof(Line));
        s->lines = xrealloc(s->lines, (size_t)rows * sizeof(Line));
        s->cy -= drop_top;
    } else if (rows > s->rows) {
        s->lines = xrealloc(s->lines, (size_t)rows * sizeof(Line));
        for (int y = s->rows; y < rows; y++) {
            s->lines[y] = line_new(s->cols);
        }
    }
    s->rows = rows;

    if (cols != s->cols) {
        for (int y = 0; y < rows; y++) {
            Line *l = &s->lines[y];
            l->cells = xrealloc(l->cells, (size_t)cols * sizeof(Cell));
            if (cols > s->cols) {
                line_blank(l, s->cols, cols);
            }
        }
        s->cols = cols;
        if (s->cx >= cols) {
            s->cx = cols - 1;
        }
        s->wrap_pending = false;
    }
    mark_all_dirty(s);
}

static void reverse(Line *lines, int from, int to) {
    for (to--; from < to; from++, to--) {
        Line tmp = lines[from];
        lines[from] = lines[to];
        lines[to] = tmp;
    }
}

void screen_scroll_up(Screen *s, int n) {
    if (n <= 0) {
        return;
    }
    if (n > s->rows) {
        n = s->rows;
    }
    for (int y = 0; y < n; y++) {
        line_blank(&s->lines[y], 0, s->cols);
        s->lines[y].wrapped = false;
    }
    /* Rotate the cleared lines to the bottom without copying any cells. */
    reverse(s->lines, 0, n);
    reverse(s->lines, n, s->rows);
    reverse(s->lines, 0, s->rows);
    mark_all_dirty(s);
}

void screen_put(Screen *s, uint32_t cp) {
    if (s->wrap_pending) {
        s->lines[s->cy].wrapped = true;
        s->cx = 0;
        screen_linefeed(s);
    }
    Line *l = &s->lines[s->cy];
    l->cells[s->cx].ch = cp;
    l->dirty = true;
    if (s->cx == s->cols - 1) {
        s->wrap_pending = true;
    } else {
        s->cx++;
    }
}

void screen_carriage_return(Screen *s) {
    s->cx = 0;
    s->wrap_pending = false;
}

void screen_linefeed(Screen *s) {
    s->wrap_pending = false;
    if (s->cy == s->rows - 1) {
        screen_scroll_up(s, 1);
    } else {
        s->cy++;
    }
}

void screen_backspace(Screen *s) {
    if (s->wrap_pending) {
        /* The cursor is still drawn on the last column, on top of the
         * character just written; that is where a step back leaves it. */
        s->wrap_pending = false;
    } else if (s->cx > 0) {
        s->cx--;
    } else if (s->cy > 0 && s->lines[s->cy - 1].wrapped) {
        s->cy--;
        s->cx = s->cols - 1;
        s->lines[s->cy].wrapped = false;
    }
}

void screen_tab(Screen *s) {
    int stop = (s->cx / SCREEN_TAB_WIDTH + 1) * SCREEN_TAB_WIDTH;
    if (stop > s->cols - 1) {
        stop = s->cols - 1;
    }
    if (stop != s->cx) {
        s->cx = stop;
        s->wrap_pending = false;
    }
}

static int clamp(int v, int low, int high) {
    return v < low ? low : v > high ? high : v;
}

void screen_move_to(Screen *s, int x, int y) {
    s->cx = clamp(x, 0, s->cols - 1);
    s->cy = clamp(y, 0, s->rows - 1);
    s->wrap_pending = false;
}

void screen_move_by(Screen *s, int dx, int dy) {
    screen_move_to(s, s->cx + dx, s->cy + dy);
}

void screen_erase_line(Screen *s, EraseMode mode) {
    Line *l = &s->lines[s->cy];
    int from = mode == ERASE_AFTER ? s->cx : 0;
    int to = mode == ERASE_BEFORE ? s->cx + 1 : s->cols;
    line_blank(l, from, to);
    if (to == s->cols) {
        /* With its end gone the line no longer runs on into the next. */
        l->wrapped = false;
        s->wrap_pending = false;
    }
}

void screen_erase_display(Screen *s, EraseMode mode) {
    int first = mode == ERASE_AFTER ? s->cy + 1 : 0;
    int last = mode == ERASE_BEFORE ? s->cy - 1 : s->rows - 1;
    for (int y = first; y <= last; y++) {
        line_blank(&s->lines[y], 0, s->cols);
        s->lines[y].wrapped = false;
    }
    if (mode == ERASE_ALL) {
        s->wrap_pending = false;
    } else {
        screen_erase_line(s, mode);
    }
}

void screen_insert_chars(Screen *s, int n) {
    Line *l = &s->lines[s->cy];
    int room = s->cols - s->cx;
    if (n <= 0) {
        return;
    }
    if (n > room) {
        n = room;
    }
    memmove(l->cells + s->cx + n, l->cells + s->cx, (size_t)(room - n) * sizeof(Cell));
    line_blank(l, s->cx, s->cx + n);
    s->wrap_pending = false;
}

void screen_delete_chars(Screen *s, int n) {
    Line *l = &s->lines[s->cy];
    int room = s->cols - s->cx;
    if (n <= 0) {
        return;
    }
    if (n > room) {
        n = room;
    }
    memmove(l->cells + s->cx, l->cells + s->cx + n, (size_t)(room - n) * sizeof(Cell));
    line_blank(l, s->cols - n, s->cols);
    l->wrapped = false;
    s->wrap_pending = false;
}

size_t screen_row_text(const Screen *s, int y, char *buf) {
    const Cell *cells = s->lines[y].cells;
    int end = s->cols;
    while (end > 0 && cells[end - 1].ch == ' ') {
        end--;
    }
    size_t len = 0;
    for (int x = 0; x < end; x++) {
        len += (size_t)utf8_encode(cells[x].ch, buf + len);
    }
    buf[len] = '\0';
    return len;
}

void screen_write_text(const Screen *s, FILE *out) {
    char *buf = xmalloc((size_t)s->cols * 4 + 1);
    for (int y = 0; y < s->rows; y++) {
        size_t len = screen_row_text(s, y, buf);
        fwrite(buf, 1, len, out);
        fputc('\n', out);
    }
    free(buf);
}

bool screen_find(const Screen *s, const char *text, bool whole_row) {
    char *buf = xmalloc((size_t)s->cols * 4 + 1);
    bool found = false;
    for (int y = 0; y < s->rows && !found; y++) {
        screen_row_text(s, y, buf);
        found = whole_row ? strcmp(buf, text) == 0 : strstr(buf, text) != NULL;
    }
    free(buf);
    return found;
}

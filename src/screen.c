#include "screen.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"

/* Blank cells keep a background colour and nothing else. */
static void line_blank(Line *l, int from, int to, Color bg) {
    for (int x = from; x < to; x++) {
        l->cells[x] = (Cell){' ', {COLOR_DEFAULT, bg, 0}};
    }
    l->dirty = true;
}

static Line line_new(int cols) {
    Line l = {xmalloc((size_t)cols * sizeof(Cell)), false, true};
    line_blank(&l, 0, cols, COLOR_DEFAULT);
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
    s->bottom = s->rows - 1;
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
    s->top = 0;
    s->bottom = rows - 1;

    if (cols != s->cols) {
        for (int y = 0; y < rows; y++) {
            Line *l = &s->lines[y];
            l->cells = xrealloc(l->cells, (size_t)cols * sizeof(Cell));
            if (cols > s->cols) {
                line_blank(l, s->cols, cols, COLOR_DEFAULT);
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

/* Moves the lines top..bottom up by n, or down by -n. The lines pushed out
 * come back blank at the other end; no cells are copied. */
static void scroll_lines(Screen *s, int top, int bottom, int n) {
    int count = bottom - top + 1;
    bool up = n > 0;
    if (n < 0) {
        n = -n;
    }
    if (n == 0 || count <= 0) {
        return;
    }
    if (n > count) {
        n = count;
    }
    int gone = up ? top : bottom + 1 - n;
    for (int y = gone; y < gone + n; y++) {
        line_blank(&s->lines[y], 0, s->cols, s->pen.bg);
        s->lines[y].wrapped = false;
    }
    int split = up ? top + n : bottom + 1 - n;
    reverse(s->lines, top, split);
    reverse(s->lines, split, bottom + 1);
    reverse(s->lines, top, bottom + 1);
    for (int y = top; y <= bottom; y++) {
        s->lines[y].dirty = true;
    }
    /* A line that ran on into one that has moved away or dropped out no
     * longer does. */
    if (top > 0) {
        s->lines[top - 1].wrapped = false;
    }
    if (!up) {
        s->lines[bottom].wrapped = false;
    }
}

void screen_scroll_up(Screen *s, int n) {
    if (n > 0) {
        scroll_lines(s, s->top, s->bottom, n);
    }
}

void screen_scroll_down(Screen *s, int n) {
    if (n > 0) {
        scroll_lines(s, s->top, s->bottom, -n);
    }
}

void screen_insert_lines(Screen *s, int n) {
    if (n <= 0 || s->cy < s->top || s->cy > s->bottom) {
        return;
    }
    scroll_lines(s, s->cy, s->bottom, -n);
    s->cx = 0;
    s->wrap_pending = false;
}

void screen_delete_lines(Screen *s, int n) {
    if (n <= 0 || s->cy < s->top || s->cy > s->bottom) {
        return;
    }
    scroll_lines(s, s->cy, s->bottom, n);
    s->cx = 0;
    s->wrap_pending = false;
}

bool screen_set_scroll_region(Screen *s, int top, int bottom) {
    if (top < 0) {
        top = 0;
    }
    if (bottom > s->rows - 1) {
        bottom = s->rows - 1;
    }
    if (top >= bottom) {
        return false;
    }
    s->top = top;
    s->bottom = bottom;
    s->cx = 0;
    s->cy = 0;
    s->wrap_pending = false;
    return true;
}

void screen_put(Screen *s, uint32_t cp) {
    if (s->wrap_pending) {
        s->lines[s->cy].wrapped = true;
        s->cx = 0;
        screen_linefeed(s);
    }
    Line *l = &s->lines[s->cy];
    l->cells[s->cx] = (Cell){cp, s->pen};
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
    if (s->cy == s->bottom) {
        scroll_lines(s, s->top, s->bottom, 1);
    } else if (s->cy < s->rows - 1) {
        s->cy++;
    }
}

void screen_reverse_linefeed(Screen *s) {
    s->wrap_pending = false;
    if (s->cy == s->top) {
        scroll_lines(s, s->top, s->bottom, -1);
    } else if (s->cy > 0) {
        s->cy--;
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
    int low = s->cy < s->top ? 0 : s->top;
    int high = s->cy > s->bottom ? s->rows - 1 : s->bottom;
    screen_move_to(s, s->cx + dx, dy == 0 ? s->cy : clamp(s->cy + dy, low, high));
}

void screen_save_cursor(Screen *s) {
    s->saved_cx = s->cx;
    s->saved_cy = s->cy;
    s->saved_wrap_pending = s->wrap_pending;
    s->saved_pen = s->pen;
}

void screen_restore_cursor(Screen *s) {
    /* The screen may have become smaller since. */
    screen_move_to(s, s->saved_cx, s->saved_cy);
    s->wrap_pending = s->saved_wrap_pending && s->saved_cx == s->cols - 1;
    s->pen = s->saved_pen;
}

void screen_erase_line(Screen *s, EraseMode mode) {
    Line *l = &s->lines[s->cy];
    int from = mode == ERASE_AFTER ? s->cx : 0;
    int to = mode == ERASE_BEFORE ? s->cx + 1 : s->cols;
    line_blank(l, from, to, s->pen.bg);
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
        line_blank(&s->lines[y], 0, s->cols, s->pen.bg);
        s->lines[y].wrapped = false;
    }
    if (mode == ERASE_ALL) {
        s->wrap_pending = false;
    } else {
        screen_erase_line(s, mode);
    }
}

void screen_erase_chars(Screen *s, int n) {
    Line *l = &s->lines[s->cy];
    int room = s->cols - s->cx;
    if (n <= 0) {
        return;
    }
    if (n >= room) {
        n = room;
        l->wrapped = false;
    }
    line_blank(l, s->cx, s->cx + n, s->pen.bg);
    s->wrap_pending = false;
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
    line_blank(l, s->cx, s->cx + n, s->pen.bg);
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
    line_blank(l, s->cols - n, s->cols, s->pen.bg);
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

static bool same_style(Style a, Style b) {
    return a.fg == b.fg && a.bg == b.bg && a.attrs == b.attrs;
}

static const char *color_name(Color c, char buf[8]) {
    if (COLOR_IS_INDEXED(c)) {
        snprintf(buf, 8, "%u", (unsigned)COLOR_VALUE(c) & 0xff);
    } else if (COLOR_IS_RGB(c)) {
        snprintf(buf, 8, "#%06x", (unsigned)COLOR_VALUE(c));
    } else {
        snprintf(buf, 8, "default");
    }
    return buf;
}

void screen_write_cells(const Screen *s, FILE *out) {
    static const char *const names[] = {"bold", "dim", "italic", "underline", "reverse"};
    for (int y = 0; y < s->rows; y++) {
        const Cell *cells = s->lines[y].cells;
        int end = s->cols;
        while (end > 0 && cells[end - 1].ch == ' ' &&
               same_style(cells[end - 1].style, (Style){COLOR_DEFAULT, COLOR_DEFAULT, 0})) {
            end--;
        }
        for (int x = 0, last; x < end; x = last) {
            Style style = cells[x].style;
            for (last = x + 1; last < end && same_style(cells[last].style, style); last++) {
            }
            char where[40], fg[8], bg[8], attrs[48] = "";
            snprintf(where, sizeof where, "%d:%d-%d", y + 1, x + 1, last);
            for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
                if (style.attrs & (1u << i)) {
                    snprintf(attrs + strlen(attrs), sizeof attrs - strlen(attrs), "%s%s",
                             attrs[0] ? "," : "", names[i]);
                }
            }
            fprintf(out, "%-8s fg=%-7s bg=%-7s %s \"", where, color_name(style.fg, fg),
                    color_name(style.bg, bg), attrs[0] ? attrs : "-");
            for (int i = x; i < last; i++) {
                char utf8[4];
                fwrite(utf8, 1, (size_t)utf8_encode(cells[i].ch, utf8), out);
            }
            fputs("\"\n", out);
        }
    }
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

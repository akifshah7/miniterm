#include "screen.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"
#include "width.h"

bool cell_is_tail(const Cell *cells, int x) {
    return x > 0 && cells[x].ch == CELL_NONE && char_width(cells[x - 1].ch) == 2;
}

/* To be called for both ends of a stretch of cells before it is written
 * over, erased or moved: if the edge left of cell x runs through a wide
 * character, the character is given up and both its cells become blanks,
 * in the style they have. */
static void part_at(Line *l, int x, int cols) {
    if (x < cols && cell_is_tail(l->cells, x)) {
        l->cells[x - 1].ch = ' ';
        memset(l->cells[x - 1].marks, 0, sizeof l->cells[x - 1].marks);
        l->cells[x].ch = ' ';
        l->dirty = true;
    }
}

bool cell_is_blank(const Cell *cell) {
    return cell->ch == ' ' && cell->marks[0] == 0;
}

size_t cell_text(const Cell *cell, char *out) {
    if (cell->ch == CELL_NONE) {
        return 0;
    }
    size_t len = (size_t)utf8_encode(cell->ch, out);
    for (int i = 0; i < CELL_MARKS && cell->marks[i]; i++) {
        len += (size_t)utf8_encode(cell->marks[i], out + len);
    }
    return len;
}

/* Appends the text of cells from..to-1 as UTF-8. */
static size_t cells_text(const Cell *cells, int from, int to, char *buf) {
    size_t len = 0;
    for (int x = from; x < to; x++) {
        len += cell_text(&cells[x], buf + len);
    }
    return len;
}

static void cells_write(const Cell *cells, int from, int to, FILE *out) {
    char utf8[CELL_TEXT_MAX];
    for (int x = from; x < to; x++) {
        fwrite(utf8, 1, cell_text(&cells[x], utf8), out);
    }
}

/* Blank cells keep a background colour and nothing else. */
static void line_blank(Line *l, int from, int to, Color bg) {
    for (int x = from; x < to; x++) {
        l->cells[x] = (Cell){' ', {COLOR_DEFAULT, bg, 0}, {0}};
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

static int clamp(int v, int low, int high) {
    return v < low ? low : v > high ? high : v;
}

static bool same_style(Style a, Style b) {
    return a.fg == b.fg && a.bg == b.bg && a.attrs == b.attrs;
}

/* ---- the selection ---- */

void screen_clear_selection(Screen *s) {
    if (s->selected) {
        s->selected = false;
        s->view_moved = true;
    }
}

static bool before(Pos a, Pos b) {
    return a.line < b.line || (a.line == b.line && a.col < b.col);
}

int64_t screen_first_line(const Screen *s) {
    return s->scrolled_off - s->scrollback_count;
}

int64_t screen_view_top(const Screen *s) {
    return s->scrolled_off - s->view_up;
}

void screen_select(Screen *s, Pos a, Pos b) {
    Pos first = {screen_first_line(s), 0}, last = {s->scrolled_off + s->rows - 1, s->cols + 1};
    if (before(b, a)) {
        Pos swap = a;
        a = b;
        b = swap;
    }
    if (before(a, first)) {
        a = first;
    }
    if (before(last, b)) {
        b = last;
    }
    a.col = clamp(a.col, 0, s->cols + 1);
    b.col = clamp(b.col, 0, s->cols + 1);
    /* Not through the middle of a wide character. */
    int len;
    bool wrapped;
    const Cell *cells = screen_line(s, a.line, &len, &wrapped);
    if (cells && a.col < len && cell_is_tail(cells, a.col)) {
        a.col--;
    }
    cells = screen_line(s, b.line, &len, &wrapped);
    if (cells && b.col < len && cell_is_tail(cells, b.col)) {
        b.col++;
    }
    if (!before(a, b)) {
        screen_clear_selection(s);
        return;
    }
    s->selected = true;
    s->sel_start = a;
    s->sel_end = b;
    s->view_moved = true;
}

/* The selected columns of a numbered line. */
static bool selection_in_line(const Screen *s, int64_t line, int *from, int *to) {
    if (!s->selected || line < s->sel_start.line || line > s->sel_end.line) {
        return false;
    }
    *from = line == s->sel_start.line ? s->sel_start.col : 0;
    *to = line == s->sel_end.line && s->sel_end.col < s->cols ? s->sel_end.col : s->cols;
    return *from < *to;
}

bool screen_selection_in_row(const Screen *s, int y, int *from, int *to) {
    return selection_in_line(s, screen_view_top(s) + y, from, to);
}

/* To be called before cells from..to-1 of the grid's row y change: a
 * selection that has any of them selects text that is about to be gone. */
static void changing(Screen *s, int y, int from, int to) {
    int sel_from, sel_to;
    /* A wide character that is half inside changes whole. */
    const Cell *cells = s->lines[y].cells;
    if (from < s->cols && cell_is_tail(cells, from)) {
        from--;
    }
    if (to < s->cols && cell_is_tail(cells, to)) {
        to++;
    }
    if (selection_in_line(s, s->scrolled_off + y, &sel_from, &sel_to) && from < sel_to &&
        to > sel_from) {
        screen_clear_selection(s);
    }
}

/* After lines have been dropped from the scrollback: a selection that
 * began on one of them has lost text, and is given up whole like one whose
 * text was written over. What is left of it is not what was selected, and
 * the rows it was shown in now show other lines. */
static void drop_selection(Screen *s) {
    if (s->selected && s->sel_start.line < screen_first_line(s)) {
        screen_clear_selection(s);
    }
}

/* To be called when the start of the grid's row y has been erased or
 * written by a program that is painting that row, and not going on with
 * the line that ran over the edge into it: what was there was how the row
 * above went on, and now it is not. The row above ends at the right edge,
 * and the two rows are two lines. Without this a program that lets a line
 * run over the edge and later paints something else in the lower row
 * leaves two lines that are read as one, by a selection, a copy and a
 * search. (When that is, is said at `addressed` in screen.h.) */
static void starts_anew(Screen *s, int y) {
    if (y > 0) {
        s->lines[y - 1].wrapped = false;
    }
}

/* ---- the scrollback and the view ---- */

static SavedLine *saved_line(const Screen *s, int i) {
    return &s->scrollback[(s->scrollback_first + i) % s->scrollback_max];
}

/* Puts a copy of a line that is leaving the top of the grid at the end of
 * the scrollback; the oldest line makes room when it is full. */
static void keep_line(Screen *s, const Line *l) {
    s->scrolled_off++;
    if (s->scrollback_max <= 0) {
        drop_selection(s);
        return;
    }
    if (!s->scrollback) {
        s->scrollback = xmalloc((size_t)s->scrollback_max * sizeof(SavedLine));
    }
    SavedLine *slot;
    if (s->scrollback_count == s->scrollback_max) {
        slot = saved_line(s, 0); /* its cells are used again */
        s->scrollback_first = (s->scrollback_first + 1) % s->scrollback_max;
    } else {
        slot = saved_line(s, s->scrollback_count++);
        slot->cells = NULL;
    }
    /* A line that runs on into the next keeps its blanks: they are part
     * of the text, between two words perhaps. */
    int len = s->cols;
    while (!l->wrapped && len > 0 && cell_is_blank(&l->cells[len - 1]) &&
           same_style(l->cells[len - 1].style, (Style){COLOR_DEFAULT, COLOR_DEFAULT, 0})) {
        len--;
    }
    slot->cells = xrealloc(slot->cells, (size_t)len * sizeof(Cell));
    memcpy(slot->cells, l->cells, (size_t)len * sizeof(Cell));
    slot->len = len;
    slot->wrapped = l->wrapped;

    /* A view that is scrolled back stays on the lines it shows, which are
     * now one line further from the grid. When they are the oldest there
     * are, the first of them has just been dropped. */
    if (s->view_up > 0) {
        if (s->view_up < s->scrollback_count) {
            s->view_up++;
        } else {
            s->view_moved = true;
        }
    }
    drop_selection(s);
}

const Cell *screen_line(const Screen *s, int64_t line, int *len, bool *wrapped) {
    int64_t row = line - s->scrolled_off;
    if (row >= s->rows || row < -s->scrollback_count) {
        return NULL;
    }
    if (row >= 0) {
        *len = s->cols;
        *wrapped = s->lines[row].wrapped;
        return s->lines[row].cells;
    }
    const SavedLine *kept = saved_line(s, s->scrollback_count + (int)row);
    *len = kept->len < s->cols ? kept->len : s->cols;
    *wrapped = kept->wrapped;
    return kept->cells;
}

bool screen_runs_on(const Screen *s, int64_t line) {
    int len;
    bool wrapped = false, next;
    if (!screen_line(s, line, &len, &wrapped) || !wrapped ||
        !screen_line(s, line + 1, &len, &next)) {
        return false;
    }
    int64_t row = line - s->scrolled_off;
    return row >= 0 || saved_line(s, s->scrollback_count + (int)row)->len <= s->cols;
}

const SavedLine *screen_kept_line(const Screen *s, int i) {
    return saved_line(s, i);
}

void screen_clear_scrollback(Screen *s) {
    for (int i = 0; i < s->scrollback_count; i++) {
        free(saved_line(s, i)->cells);
    }
    free(s->scrollback);
    s->scrollback = NULL;
    s->scrollback_first = 0;
    s->scrollback_count = 0;
    drop_selection(s);
    if (s->view_up > 0) {
        s->view_up = 0;
        s->view_moved = true;
    }
}

void screen_set_scrollback(Screen *s, int max_lines) {
    screen_clear_scrollback(s);
    s->scrollback_max = max_lines < 0 ? 0 : max_lines;
}

bool screen_scroll_view(Screen *s, int lines) {
    int count = s->scrollback_count;
    int to = clamp(s->view_up + clamp(lines, -count, count), 0, count);
    if (to == s->view_up) {
        return false;
    }
    s->view_up = to;
    s->view_moved = true;
    return true;
}

bool screen_view_bottom(Screen *s) {
    return screen_scroll_view(s, -s->view_up);
}

const Cell *screen_view_row(const Screen *s, int y, int *len, Line **line) {
    int grid_row = y - s->view_up;
    if (grid_row >= 0) {
        *len = s->cols;
        if (line) {
            *line = &s->lines[grid_row];
        }
        return s->lines[grid_row].cells;
    }
    const SavedLine *kept = saved_line(s, s->scrollback_count + grid_row);
    *len = kept->len < s->cols ? kept->len : s->cols;
    if (line) {
        *line = NULL;
    }
    return kept->cells;
}

bool screen_view_cursor(const Screen *s, int *x, int *y) {
    *x = s->cx;
    *y = s->cy + s->view_up;
    return *y < s->rows && !s->cursor_hidden;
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
    s->scrollback_max = SCREEN_SCROLLBACK_LINES;
}

void screen_free(Screen *s) {
    screen_clear_scrollback(s);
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
    if (cols != s->cols || rows != s->rows) {
        screen_clear_selection(s);
    }

    if (rows < s->rows) {
        int drop_top = s->cy - (rows - 1);
        if (drop_top < 0) {
            drop_top = 0;
        }
        for (int y = 0; y < s->rows; y++) {
            if (y < drop_top) {
                keep_line(s, &s->lines[y]);
            }
            if (y < drop_top || y >= drop_top + rows) {
                free(s->lines[y].cells);
            }
        }
        memmove(s->lines, s->lines + drop_top, (size_t)rows * sizeof(Line));
        s->lines = xrealloc(s->lines, (size_t)rows * sizeof(Line));
        s->cy -= drop_top;
        s->saved_cy = s->saved_cy > drop_top ? s->saved_cy - drop_top : 0;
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
            part_at(l, cols, s->cols); /* half a wide character does not stay */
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
    s->view_moved = true;
}

void screen_hand_over(Screen *to, Screen *from) {
    to->cx = from->cx;
    to->cy = from->cy;
    to->wrap_pending = from->wrap_pending;
    to->addressed = from->addressed;
    to->cursor_hidden = from->cursor_hidden;
    to->cursor_shape = from->cursor_shape;
    to->cursor_blinks = from->cursor_blinks;
    to->pen = from->pen;
    to->charsets = from->charsets;
    to->top = from->top;
    to->bottom = from->bottom;
    to->view_moved = true;
    screen_clear_selection(from);
    screen_view_bottom(from);
}

static void reverse(Line *lines, int from, int to) {
    for (to--; from < to; from++, to--) {
        Line tmp = lines[from];
        lines[from] = lines[to];
        lines[to] = tmp;
    }
}

/* Moves the lines top..bottom up by n, or down by -n. The lines pushed out
 * come back blank at the other end; no cells are moved. With keep, lines
 * pushed out of the top of the grid are copied to the scrollback first. */
/* Moves the lines of rows top to bottom up by n, or down by -n; the rows
 * that come in are blank in the background colour bg. */
static void scroll_lines(Screen *s, int top, int bottom, int n, bool keep, Color bg) {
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
    /* Lines that go off the top into the scrollback take their numbers
     * with them, and so do the lines that follow them up: selected text
     * stays selected. Lines below the region then stand still while the
     * numbers move on, and in every other case the lines that move get the
     * numbers of other lines: there a selection is lost. */
    keep = keep && up && top == 0;
    for (int y = keep ? bottom + 1 : top; y <= (keep ? s->rows - 1 : bottom); y++) {
        changing(s, y, 0, s->cols);
    }
    int gone = up ? top : bottom + 1 - n;
    for (int y = gone; y < gone + n; y++) {
        if (keep) {
            keep_line(s, &s->lines[y]);
        }
        line_blank(&s->lines[y], 0, s->cols, bg);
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
        scroll_lines(s, s->top, s->bottom, n, true, s->pen.bg);
    }
}

void screen_scroll_down(Screen *s, int n) {
    if (n > 0) {
        scroll_lines(s, s->top, s->bottom, -n, false, s->pen.bg);
    }
}

void screen_insert_lines(Screen *s, int n) {
    if (n <= 0 || s->cy < s->top || s->cy > s->bottom) {
        return;
    }
    scroll_lines(s, s->cy, s->bottom, -n, false, s->pen.bg);
    s->cx = 0;
    s->wrap_pending = false;
}

void screen_delete_lines(Screen *s, int n) {
    if (n <= 0 || s->cy < s->top || s->cy > s->bottom) {
        return;
    }
    scroll_lines(s, s->cy, s->bottom, n, false, s->pen.bg);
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
    screen_move_to(s, 0, 0);
    return true;
}

/* Down a line, scrolling on the last line of the scroll region; the row
 * that scrolling brings in has the background colour bg. */
static void line_down(Screen *s, Color bg) {
    s->wrap_pending = false;
    s->addressed = false;
    if (s->cy == s->bottom) {
        scroll_lines(s, s->top, s->bottom, 1, true, bg);
    } else if (s->cy < s->rows - 1) {
        s->cy++;
    }
}

/* A character that takes no cell goes with the character before the
 * cursor. That is the one the cursor is still on when a wrap is owed, and
 * the first cell of a wide one. */
static void put_mark(Screen *s, uint32_t cp) {
    Line *l = &s->lines[s->cy];
    int x = s->wrap_pending ? s->cx : s->cx - 1;
    if (x >= 0 && cell_is_tail(l->cells, x)) {
        x--;
    }
    if (x < 0 || l->cells[x].ch == CELL_NONE) {
        return;
    }
    for (int i = 0; i < CELL_MARKS; i++) {
        if (l->cells[x].marks[i] == 0) {
            changing(s, s->cy, x, x + 1);
            l->cells[x].marks[i] = cp;
            l->dirty = true;
            return;
        }
    }
}

int screen_put(Screen *s, uint32_t cp) {
    int width = char_width(cp);
    if (width == 0) {
        put_mark(s, cp);
        return 0;
    }
    if (width > s->cols) {
        return 0;
    }
    if (width == 2 && s->cx == s->cols - 1 && !s->wrap_pending) {
        /* One cell left and two needed: the character goes to the next
         * line whole, and the cell is left without one. */
        Line *l = &s->lines[s->cy];
        changing(s, s->cy, s->cx, s->cx + 1);
        part_at(l, s->cx, s->cols);
        l->cells[s->cx] = (Cell){CELL_NONE, {COLOR_DEFAULT, s->pen.bg, 0}, {0}};
        l->dirty = true;
        s->wrap_pending = true;
    }
    if (s->wrap_pending) {
        /* The row a wrap scrolls in is plain, whatever the pen: a program
         * that scrolls sets the colour the new row is to have, but one
         * that writes a line in a colour does not know where the line
         * will wrap, and the rest of the row would be in that colour. */
        s->lines[s->cy].wrapped = true;
        s->cx = 0;
        line_down(s, COLOR_DEFAULT);
    } else if (s->cx == 0 && s->addressed) {
        starts_anew(s, s->cy);
    }
    Line *l = &s->lines[s->cy];
    changing(s, s->cy, s->cx, s->cx + width);
    part_at(l, s->cx, s->cols);
    part_at(l, s->cx + width, s->cols);
    l->cells[s->cx] = (Cell){cp, s->pen, {0}};
    if (width == 2) {
        l->cells[s->cx + 1] = (Cell){CELL_NONE, s->pen, {0}};
    }
    l->dirty = true;
    if (s->cx + width > s->cols - 1) {
        s->cx = s->cols - 1;
        s->wrap_pending = true;
    } else {
        s->cx += width;
    }
    return width;
}

void screen_carriage_return(Screen *s) {
    s->cx = 0;
    s->wrap_pending = false;
}

void screen_linefeed(Screen *s) {
    line_down(s, s->pen.bg);
}

void screen_reverse_linefeed(Screen *s) {
    s->wrap_pending = false;
    s->addressed = false;
    if (s->cy == s->top) {
        scroll_lines(s, s->top, s->bottom, -1, false, s->pen.bg);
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
        s->addressed = false;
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

static void place(Screen *s, int x, int y) {
    s->cx = clamp(x, 0, s->cols - 1);
    s->cy = clamp(y, 0, s->rows - 1);
    s->wrap_pending = false;
}

void screen_move_to(Screen *s, int x, int y) {
    place(s, x, y);
    s->addressed = true;
}

void screen_move_to_column(Screen *s, int x) {
    place(s, x, s->cy);
}

void screen_move_by(Screen *s, int dx, int dy) {
    int low = s->cy < s->top ? 0 : s->top;
    int high = s->cy > s->bottom ? s->rows - 1 : s->bottom;
    place(s, s->cx + dx, dy == 0 ? s->cy : clamp(s->cy + dy, low, high));
    if (dy != 0) {
        s->addressed = false;
    }
}

void screen_reset(Screen *s) {
    s->pen = (Style){0};
    s->saved_pen = (Style){0};
    s->charsets = (Charsets){0};
    s->saved_charsets = (Charsets){0};
    s->saved_cx = s->saved_cy = 0;
    s->saved_wrap_pending = false;
    s->top = 0;
    s->bottom = s->rows - 1;
    s->cx = s->cy = 0;
    s->addressed = false;
    s->cursor_hidden = false;
    s->cursor_shape = CURSOR_BLOCK;
    s->cursor_blinks = false;
    screen_erase_display(s, ERASE_ALL);
    screen_clear_scrollback(s);
}

void screen_save_cursor(Screen *s) {
    s->saved_cx = s->cx;
    s->saved_cy = s->cy;
    s->saved_wrap_pending = s->wrap_pending;
    s->saved_pen = s->pen;
    s->saved_charsets = s->charsets;
}

void screen_restore_cursor(Screen *s) {
    /* The screen may have become smaller since. */
    screen_move_to(s, s->saved_cx, s->saved_cy);
    s->wrap_pending = s->saved_wrap_pending && s->saved_cx == s->cols - 1;
    s->pen = s->saved_pen;
    s->charsets = s->saved_charsets;
}

void screen_erase_line(Screen *s, EraseMode mode) {
    Line *l = &s->lines[s->cy];
    int from = mode == ERASE_AFTER ? s->cx : 0;
    int to = mode == ERASE_BEFORE ? s->cx + 1 : s->cols;
    changing(s, s->cy, from, to);
    part_at(l, from, s->cols);
    part_at(l, to, s->cols);
    line_blank(l, from, to, s->pen.bg);
    /* All of the row, or its start up to the cursor, is what a program
     * erases that paints the row; from the cursor on is also how a line
     * editor rubs out the end of its line, which may begin here. */
    if (mode != ERASE_AFTER || (from == 0 && s->addressed)) {
        starts_anew(s, s->cy);
    }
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
        changing(s, y, 0, s->cols);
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
    changing(s, s->cy, s->cx, s->cx + n);
    part_at(l, s->cx, s->cols);
    part_at(l, s->cx + n, s->cols);
    line_blank(l, s->cx, s->cx + n, s->pen.bg);
    if (s->cx == 0 && s->addressed) {
        starts_anew(s, s->cy);
    }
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
    changing(s, s->cy, s->cx, s->cols);
    /* A wide character the gap opens in, and one that is pushed half way
     * off the edge, are given up. */
    part_at(l, s->cx, s->cols);
    part_at(l, s->cols - n, s->cols);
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
    changing(s, s->cy, s->cx, s->cols);
    /* A wide character of which only half is deleted is given up. */
    part_at(l, s->cx, s->cols);
    part_at(l, s->cx + n, s->cols);
    memmove(l->cells + s->cx, l->cells + s->cx + n, (size_t)(room - n) * sizeof(Cell));
    line_blank(l, s->cols - n, s->cols, s->pen.bg);
    l->wrapped = false;
    s->wrap_pending = false;
}

size_t screen_row_text(const Screen *s, int y, char *buf) {
    int end;
    const Cell *cells = screen_view_row(s, y, &end, NULL);
    while (end > 0 && cell_is_blank(&cells[end - 1])) {
        end--;
    }
    size_t len = cells_text(cells, 0, end, buf);
    buf[len] = '\0';
    return len;
}

void screen_write_text(const Screen *s, FILE *out) {
    char *buf = xmalloc((size_t)s->cols * CELL_TEXT_MAX + 1);
    for (int y = 0; y < s->rows; y++) {
        size_t len = screen_row_text(s, y, buf);
        fwrite(buf, 1, len, out);
        fputc('\n', out);
    }
    free(buf);
}

void screen_write_scrollback(const Screen *s, FILE *out) {
    for (int i = 0; i < s->scrollback_count; i++) {
        const SavedLine *kept = saved_line(s, i);
        int end = kept->len;
        while (end > 0 && cell_is_blank(&kept->cells[end - 1])) {
            end--;
        }
        cells_write(kept->cells, 0, end, out);
        fputc('\n', out);
    }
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
        int end;
        const Cell *cells = screen_view_row(s, y, &end, NULL);
        while (end > 0 && cell_is_blank(&cells[end - 1]) &&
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
            cells_write(cells, x, last, out);
            fputs("\"\n", out);
        }
    }
}

bool screen_find(const Screen *s, const char *text, bool whole_row) {
    /* Room for every row at once: rows that wrap are put end to end. */
    char *buf = xmalloc((size_t)s->rows * (size_t)s->cols * CELL_TEXT_MAX + 1);
    size_t len = 0;
    bool found = false;
    for (int y = 0; y < s->rows && !found; y++) {
        int cells_len = 0;
        bool wrapped = false;
        const Cell *cells = screen_line(s, screen_view_top(s) + y, &cells_len, &wrapped);
        if (!whole_row && wrapped && y + 1 < s->rows) {
            /* The line goes on in the next row: all of this one counts,
             * blanks at its end too, and the search waits for the rest. */
            len += cells_text(cells, 0, cells_len, buf + len);
            continue;
        }
        screen_row_text(s, y, buf + len);
        found = whole_row ? strcmp(buf, text) == 0 : strstr(buf, text) != NULL;
        len = 0;
    }
    free(buf);
    return found;
}

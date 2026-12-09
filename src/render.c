#include "render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "util.h"
#include "width.h"

#define PAD_PX 2
/* The least height of the scrollbar's thumb, and the track left showing
 * on either side of it, in font pixels. */
#define THUMB_MIN_PX 12
#define THUMB_INSET_PX 1
/* Two rows under the feet of the letters; descenders cross it. */
#define UNDERLINE_ROW 13
/* The cursor as an underline is the last two rows of the cell, under the
 * row an underlined character has its line in; as a bar, the first two
 * columns. */
#define CURSOR_LINE_PX 2
/* How much of a glyph leans right and left in italics. Rows 6 to 10, where
 * most of a lowercase letter is, stay put. */
#define ITALIC_TOP_ROWS 6
#define ITALIC_FOOT_ROWS 5

void render_init(Renderer *r, int scale) {
    memset(r, 0, sizeof *r);
    r->scale = scale < 1 ? 1 : scale;
    r->cell_w = FONT_W * r->scale;
    r->cell_h = FONT_H * r->scale;
    r->pad = PAD_PX * r->scale;
    r->bar_w = RENDER_SCROLLBAR_PX * r->scale;
    r->epoch = 1;
}

void render_view_init(RenderView *v) {
    memset(v, 0, sizeof *v);
    v->count = 1;
    v->focused = true;
    v->cursor_x = v->cursor_y = -1;
    v->thumb_y = v->thumb_h = -1;
}

void render_view_place(RenderView *v, int index, int count) {
    if (index != v->index || count != v->count) {
        v->index = index;
        v->count = count;
        v->epoch = 0;
    }
}

void render_view_notice(RenderView *v, const char *const *texts, int count) {
    v->notice_count = count < RENDER_NOTICE_TEXTS ? count : RENDER_NOTICE_TEXTS;
    for (int i = 0; i < v->notice_count; i++) {
        snprintf(v->notice[i], sizeof v->notice[i], "%s", texts[i]);
    }
}

void render_view_search(RenderView *v, const uint32_t *text, int len, bool failed) {
    v->search_shown = text != NULL;
    v->search_failed = text != NULL && failed;
    v->search_len = 0;
    if (!text) {
        return;
    }
    /* As many of the last characters as fit the widest box whole, with
     * the marks on the first of them. */
    int start = len, cells = 0;
    for (int i = len - 1; i >= 0; i--) {
        int width = char_width(text[i]);
        if (cells + width > RENDER_SEARCH_COLS) {
            break;
        }
        cells += width;
        if (width > 0) {
            start = i;
        }
    }
    memset(v->search_marks, 0, sizeof v->search_marks);
    int base = -1; /* the cell of the character a mark goes on */
    for (int i = start; i < len; i++) {
        int width = char_width(text[i]);
        if (width == 0) {
            /* As on the screen: one more than a cell keeps is not shown. */
            for (int m = 0; base >= 0 && m < CELL_MARKS; m++) {
                if (v->search_marks[base][m] == 0) {
                    v->search_marks[base][m] = text[i];
                    break;
                }
            }
            continue;
        }
        base = v->search_len;
        v->search_text[v->search_len++] = text[i];
        if (width == 2) {
            v->search_text[v->search_len++] = CELL_NONE;
        }
    }
}

static bool same_link(const RenderLink *a, const RenderLink *b) {
    return a->shown == b->shown &&
           (!a->shown || (a->start.line == b->start.line && a->start.col == b->start.col &&
                          a->end.line == b->end.line && a->end.col == b->end.col));
}

bool render_view_link(RenderView *v, const Pos *start, const Pos *end) {
    RenderLink link = {start != NULL, {0, 0}, {0, 0}};
    if (start) {
        link.start = *start;
        link.end = *end;
    }
    bool changed = !same_link(&link, &v->link);
    v->link = link;
    return changed;
}

void render_invalidate(Renderer *r) {
    r->epoch++;
}

void render_free(Renderer *r) {
    free(r->pixels);
    free(r->tab_px);
    r->pixels = NULL;
    r->tab_px = NULL;
}

bool render_set_size(Renderer *r, int width, int height) {
    if (width < 1) {
        width = 1;
    }
    if (height < 1) {
        height = 1;
    }
    if (r->pixels && width == r->width && height == r->height) {
        return false;
    }
    free(r->pixels);
    free(r->tab_px);
    r->tab_px = NULL;
    r->pixels = xmalloc((size_t)width * (size_t)height * sizeof(uint32_t));
    for (size_t i = 0, n = (size_t)width * (size_t)height; i < n; i++) {
        r->pixels[i] = RENDER_DEFAULT_BG;
    }
    r->width = width;
    r->height = height;
    render_invalidate(r);
    return true;
}

bool render_set_tab_bar(Renderer *r, bool shown) {
    int top = shown ? r->cell_h : 0;
    if (top == r->top) {
        return false;
    }
    r->top = top;
    free(r->tab_px);
    r->tab_px = NULL;
    render_invalidate(r);
    return true;
}

void render_pixels_for_grid(const Renderer *r, int cols, int rows, int *width, int *height) {
    *width = cols * r->cell_w + 2 * r->pad + r->bar_w;
    *height = rows * r->cell_h + 2 * r->pad + r->top;
}

void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows) {
    *cols = (width - 2 * r->pad - r->bar_w) / r->cell_w;
    *rows = (height - r->top - 2 * r->pad) / r->cell_h;
    if (*cols < 1) {
        *cols = 1;
    }
    if (*rows < 1) {
        *rows = 1;
    }
}

/* The 256 colours: xterm's sixteen, a 6x6x6 colour cube, 24 greys. */
static uint32_t palette(unsigned i) {
    static const uint32_t first[16] = {
        0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
        0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
    };
    static const uint32_t level[6] = {0, 95, 135, 175, 215, 255};
    if (i < 16) {
        return first[i];
    }
    if (i < 232) {
        i -= 16;
        return level[i / 36] << 16 | level[i / 6 % 6] << 8 | level[i % 6];
    }
    return (8 + 10 * (i - 232)) * 0x010101u;
}

static uint32_t pixel_color(Color c, uint32_t fallback) {
    if (COLOR_IS_INDEXED(c)) {
        return palette(COLOR_VALUE(c) & 0xff);
    }
    return COLOR_IS_RGB(c) ? COLOR_VALUE(c) : fallback;
}

/* Half way between two colours. */
static uint32_t blend(uint32_t a, uint32_t b) {
    return ((a >> 1) & 0x7f7f7f) + ((b >> 1) & 0x7f7f7f) + (a & b & 0x010101);
}

/* One row of a glyph as the style wants it: sixteen pixels, of which a
 * character of one cell has the left eight. There is one font, so bold is
 * every pixel drawn twice, the second time one to the right, and italic is
 * the top of the glyph pushed right and its foot pushed left. */
static uint16_t styled_bits(uint16_t bits, int y, uint8_t attrs) {
    if (attrs & ATTR_BOLD) {
        bits |= bits >> 1;
    }
    if (attrs & ATTR_ITALIC) {
        if (y < ITALIC_TOP_ROWS) {
            bits >>= 1;
        } else if (y >= FONT_H - ITALIC_FOOT_ROWS) {
            bits = (uint16_t)(bits << 1);
        }
    }
    if ((attrs & ATTR_UNDERLINE) && y == UNDERLINE_ROW) {
        bits = 0xffff;
    }
    return bits;
}

/* What a cell is drawn with on top of its character. */
typedef enum { CELL_PLAIN, CELL_CURSOR, CELL_HOLLOW_CURSOR } CellCursor;

/* Which part of its character a cell shows. */
typedef enum { WHOLE, LEFT_HALF, RIGHT_HALF } CellPart;

/* What one cell of a row shows. ch is the character it shows all or half
 * of, and marks the CELL_MARKS marks on it. */
typedef struct {
    uint32_t ch;
    const uint32_t *marks;
    CellPart part;
    Style style;
} CellPicture;

/* What cell col shows of a row that has len cells; a blank where the row
 * has no cell. */
static CellPicture cell_picture(const Cell *cells, int len, int col) {
    static const uint32_t none[CELL_MARKS];
    CellPicture p = {' ', none, WHOLE, {COLOR_DEFAULT, COLOR_DEFAULT, 0}};
    if (col < len) {
        p.ch = cells[col].ch;
        p.marks = cells[col].marks;
        p.style = cells[col].style;
        if (cell_is_tail(cells, col)) {
            p.ch = cells[col - 1].ch;
            p.part = RIGHT_HALF;
        } else if (p.ch == CELL_NONE) {
            p.ch = ' '; /* left over where a wide character did not fit */
        } else if (char_width(p.ch) == 2) {
            p.part = LEFT_HALF;
        }
    }
    return p;
}

/* The cells a cursor on cell col covers: columns *from up to but not
 * including *to. The cursor is as wide as the character it is on: on
 * either cell of a wide one it covers both. */
static void cursor_span(const Cell *cells, int len, int col, int *from, int *to) {
    *from = col;
    *to = col + 1;
    if (col >= 0 && col < len) {
        if (cell_is_tail(cells, col)) {
            (*from)--;
        } else if (col + 1 < len && cell_is_tail(cells, col + 1)) {
            (*to)++;
        }
    }
}

/* Draws one cell. first and last say that the cursor on it begins and
 * ends with this cell: a bar stands at the left edge of its first cell,
 * and a hollow box has its sides there. */
static void draw_cell(Renderer *r, const RenderView *v, int col, int row, CellPicture p,
                      CellCursor over, bool first, bool last, CursorShape shape, bool selected,
                      bool linked) {
    bool cursor = over == CELL_CURSOR;
    bool hollow = over == CELL_HOLLOW_CURSOR;
    uint8_t attrs = p.style.attrs | (linked ? ATTR_UNDERLINE : 0);
    /* Lines and blocks keep their shape, so that they still join. */
    uint8_t drawn = font_fills_cell(p.ch) ? attrs & (uint8_t)~(ATTR_BOLD | ATTR_ITALIC) : attrs;
    const uint8_t *glyph = p.part == WHOLE ? font_glyph(p.ch) : NULL;
    const uint16_t *wide = p.part == WHOLE ? NULL : font_wide_glyph(p.ch);
    /* The marks are part of the glyph: bold, italic and the colours take
     * them as they take the letter. The box a wide character is drawn as
     * has none. */
    uint8_t with_marks[FONT_H];
    int count = 0;
    while (count < CELL_MARKS && p.marks[count]) {
        count++;
    }
    if (glyph && count > 0) {
        font_glyph_with_marks(p.ch, p.marks, count, with_marks);
        glyph = with_marks;
    }
    uint32_t fg = pixel_color(p.style.fg, RENDER_DEFAULT_FG);
    uint32_t bg = pixel_color(p.style.bg, RENDER_DEFAULT_BG);
    /* Reverse swaps the two, and so does being selected; the cursor as a
     * block is the cell in what is then the text colour, with the
     * character in what is then the background. */
    bool block = cursor && shape == CURSOR_BLOCK;
    if ((((attrs & ATTR_REVERSE) != 0) != selected) != block) {
        uint32_t swap = fg;
        fg = bg;
        bg = swap;
    }
    /* As an underline or a bar it is a line in the text colour, over
     * whatever of the character is there, and so is the box of a view
     * that is not focused. */
    uint32_t line_color = fg;
    int line_px = CURSOR_LINE_PX * r->scale;
    if (attrs & ATTR_DIM) {
        fg = blend(fg, bg);
    }
    int left, right;
    render_view_span(r, v->count, v->index, &left, &right);
    int x0 = left + r->pad + col * r->cell_w;
    int y0 = r->top + r->pad + row * r->cell_h;
    int grid_end = right - r->bar_w; /* cells keep off the scrollbar */
    int x_end = x0 + r->cell_w < grid_end ? x0 + r->cell_w : grid_end;
    int y_end = y0 + r->cell_h < r->height ? y0 + r->cell_h : r->height;
    for (int y = y0; y < y_end; y++) {
        int gy = (y - y0) / r->scale;
        uint16_t both = styled_bits(wide ? wide[gy] : (uint16_t)(glyph[gy] << 8), gy, drawn);
        uint8_t bits = (uint8_t)(p.part == RIGHT_HALF ? both : both >> 8);
        uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
        bool under = cursor && shape == CURSOR_UNDERLINE && y >= y0 + r->cell_h - line_px;
        bool box_row = hollow && (y < y0 + r->scale || y >= y0 + r->cell_h - r->scale);
        for (int x = x0; x < x_end; x++) {
            bool bar = cursor && shape == CURSOR_BAR && first && x < x0 + line_px;
            bool box = hollow && (box_row || (first && x < x0 + r->scale) ||
                                  (last && x >= x0 + r->cell_w - r->scale));
            px[x] = under || bar || box ? line_color
                    : (bits & (0x80 >> ((x - x0) / r->scale))) ? fg : bg;
        }
    }
}

/* The keyboard goes to the screen in this view: it is the focused one, and
 * neither a search box nor a notice takes what is typed. */
static bool typed_in(const RenderView *v) {
    return v->focused && !v->search_shown && v->notice_count == 0;
}

/* The cells of a link in row y of the view: columns *from up to but not
 * including *to. False when there are none. */
static bool link_in_row(const RenderLink *link, const Screen *s, int y, int *from, int *to) {
    int64_t line = screen_view_top(s) + y;
    if (!link->shown || line < link->start.line || line > link->end.line) {
        return false;
    }
    *from = line == link->start.line ? link->start.col : 0;
    *to = line == link->end.line ? link->end.col : s->cols;
    return *to > *from;
}

static void draw_row(Renderer *r, const RenderView *v, const Screen *s, int row,
                     int cursor_col) {
    int len;
    const Cell *cells = screen_view_row(s, row, &len, NULL);
    int from = 0, to = 0; /* the selected columns */
    screen_selection_in_row(s, row, &from, &to);
    int link_from = 0, link_to = 0;
    link_in_row(&v->link, s, row, &link_from, &link_to);
    int cursor_from, cursor_to;
    cursor_span(cells, len, cursor_col, &cursor_from, &cursor_to);
    for (int col = 0; col < s->cols; col++) {
        CellCursor over = col < cursor_from || col >= cursor_to ? CELL_PLAIN
                          : typed_in(v)                         ? CELL_CURSOR
                                                                : CELL_HOLLOW_CURSOR;
        draw_cell(r, v, col, row, cell_picture(cells, len, col), over, col == cursor_from,
                  col == cursor_to - 1, s->cursor_shape, col >= from && col < to,
                  col >= link_from && col < link_to);
    }
}

/* The search box as it is to be drawn over this screen. */
static RenderBox box_picture(const RenderView *v, const Screen *s) {
    static const char label[] = " Find: ";
    RenderBox b;
    memset(&b, 0, sizeof b);
    if (!v->search_shown) {
        return b;
    }
    b.shown = true;
    b.failed = v->search_failed;
    b.width = s->cols < RENDER_SEARCH_COLS ? s->cols : RENDER_SEARCH_COLS;
    b.col = s->cols - b.width;
    int n = 0;
    for (int i = 0; b.width >= RENDER_SEARCH_LABEL_COLS && label[i]; i++) {
        b.cells[n++] = (unsigned char)label[i];
    }
    /* The last cell is kept free, so that the mark always has one. Of a
     * wide character that would be cut in half, nothing is shown. */
    int room = b.width - n - 1;
    int from = v->search_len > room ? v->search_len - room : 0;
    if (from > 0 && v->search_text[from] == CELL_NONE) {
        from++;
    }
    for (int i = from; i < v->search_len; i++) {
        memcpy(b.marks[n], v->search_marks[i], sizeof b.marks[n]);
        b.cells[n++] = v->search_text[i];
    }
    b.caret = n;
    while (n < b.width) {
        b.cells[n++] = ' ';
    }
    /* Out of the way of a hit in the first row. */
    int sel_from, sel_to;
    if (s->rows > 1 && screen_selection_in_row(s, 0, &sel_from, &sel_to) && sel_to > b.col) {
        b.row = s->rows - 1;
    }
    return b;
}

static bool same_box(const RenderBox *a, const RenderBox *b) {
    return a->shown == b->shown && a->failed == b->failed && a->row == b->row &&
           a->col == b->col && a->width == b->width && a->caret == b->caret &&
           memcmp(a->cells, b->cells, sizeof a->cells) == 0 &&
           memcmp(a->marks, b->marks, sizeof a->marks) == 0;
}

static Color direct(uint32_t px) {
    return COLOR_RGB(px >> 16 & 0xff, px >> 8 & 0xff, px & 0xff);
}

static void draw_box(Renderer *r, const RenderView *v, const RenderBox *b) {
    Style style = {direct(RENDER_SEARCH_FG),
                   direct(b->failed ? RENDER_SEARCH_BG_FAILED : RENDER_SEARCH_BG), 0};
    Cell cells[RENDER_SEARCH_COLS];
    for (int i = 0; i < b->width; i++) {
        cells[i].ch = b->cells[i];
        cells[i].style = style;
        memcpy(cells[i].marks, b->marks[i], sizeof cells[i].marks);
    }
    for (int i = 0; i < b->width; i++) {
        draw_cell(r, v, b->col + i, b->row, cell_picture(cells, b->width, i),
                  i == b->caret ? CELL_CURSOR : CELL_PLAIN, true, true, CURSOR_BAR, false,
                  false);
    }
}

bool render_search_covers(const RenderView *v, const Screen *s, int col, int row) {
    RenderBox b = box_picture(v, s);
    return b.shown && row == b.row && col >= b.col && col < b.col + b.width;
}

/* The notice as it is to be drawn over this screen. */
static RenderNotice notice_picture(const RenderView *v, const Screen *s) {
    RenderNotice n;
    memset(&n, 0, sizeof n);
    if (v->notice_count == 0) {
        return n;
    }
    n.shown = true;
    n.row = s->rows - 1;
    n.width = s->cols;
    for (int i = 0; i < v->notice_count; i++) {
        if ((int)strlen(v->notice[i]) < s->cols) {
            snprintf(n.text, sizeof n.text, " %s", v->notice[i]);
            return n;
        }
    }
    snprintf(n.text, sizeof n.text, "%.*s", s->cols, v->notice[v->notice_count - 1]);
    return n;
}

static void draw_notice(Renderer *r, const RenderView *v, const RenderNotice *n) {
    Cell cell;
    memset(&cell, 0, sizeof cell);
    cell.style = (Style){direct(RENDER_NOTICE_FG), direct(RENDER_NOTICE_BG), 0};
    int len = (int)strlen(n->text);
    for (int col = 0; col < n->width; col++) {
        cell.ch = col < len ? (unsigned char)n->text[col] : ' ';
        draw_cell(r, v, col, n->row, cell_picture(&cell, 1, 0), CELL_PLAIN, true, true,
                  CURSOR_BAR, false, false);
    }
}

bool render_notice_covers(const RenderView *v, const Screen *s, int col, int row) {
    RenderNotice n = notice_picture(v, s);
    return n.shown && row == n.row && col >= 0 && col < n.width;
}

bool render_blink_dark(uint64_t ms) {
    return ms % (RENDER_BLINK_ON_MS + RENDER_BLINK_OFF_MS) >= RENDER_BLINK_ON_MS;
}

int render_blink_wait(uint64_t ms) {
    int into = (int)(ms % (RENDER_BLINK_ON_MS + RENDER_BLINK_OFF_MS));
    return into < RENDER_BLINK_ON_MS ? RENDER_BLINK_ON_MS - into
                                     : RENDER_BLINK_ON_MS + RENDER_BLINK_OFF_MS - into;
}

void render_scrollbar(const Renderer *r, const Screen *s, int *y, int *h) {
    int kept = s->scrollback_count;
    int least = THUMB_MIN_PX * r->scale;
    long long all = (long long)kept + s->rows;
    int strip = r->height > r->top ? r->height - r->top : 0;
    *h = (int)((long long)strip * s->rows / all);
    if (*h < least) {
        *h = least;
    }
    if (*h > strip || kept == 0) {
        *h = strip;
    }
    int travel = strip - *h;
    *y = r->top +
         (kept > 0 ? (int)(((long long)travel * (kept - s->view_up) + kept / 2) / kept) : 0);
}

int render_scrollbar_view(const Renderer *r, const Screen *s, int y) {
    int thumb_y, thumb_h;
    render_scrollbar(r, s, &thumb_y, &thumb_h);
    int kept = s->scrollback_count;
    int travel = r->height - r->top - thumb_h;
    if (travel <= 0) {
        return s->view_up;
    }
    y -= r->top;
    y = y < 0 ? 0 : y > travel ? travel : y;
    return kept - (int)(((long long)y * kept + travel / 2) / travel);
}

static void draw_scrollbar(Renderer *r, RenderView *v, int thumb_y, int thumb_h) {
    int left, right;
    render_view_span(r, v->count, v->index, &left, &right);
    int x0 = right - r->bar_w > left ? right - r->bar_w : left;
    int inset = THUMB_INSET_PX * r->scale;
    uint32_t color = v->focused ? RENDER_SCROLLBAR_THUMB : RENDER_SCROLLBAR_THUMB_FAR;
    for (int y = r->top; y < r->height; y++) {
        uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
        bool thumb_row = y >= thumb_y && y < thumb_y + thumb_h;
        for (int x = x0; x < right; x++) {
            bool thumb = thumb_row && x >= x0 + inset && x < right - inset;
            px[x] = thumb ? color : RENDER_SCROLLBAR_TRACK;
        }
    }
    v->thumb_y = thumb_y;
    v->thumb_h = thumb_h;
    v->thumb_far = !v->focused;
}

/* Tabs in the bar and views below it share the width in the same way. */
static void span(const Renderer *r, int count, int i, int *x0, int *x1) {
    *x0 = (int)((long long)r->width * i / count);
    *x1 = (int)((long long)r->width * (i + 1) / count);
}

static int span_at(const Renderer *r, int count, int x) {
    for (int i = 0; i < count - 1; i++) {
        int x0, x1;
        span(r, count, i, &x0, &x1);
        if (x < x1) {
            return i;
        }
    }
    return count - 1;
}

void render_tab_span(const Renderer *r, int count, int i, int *x0, int *x1) {
    span(r, count, i, x0, x1);
}

int render_tab_at(const Renderer *r, int count, int x) {
    return span_at(r, count, x);
}

void render_view_span(const Renderer *r, int count, int i, int *x0, int *x1) {
    span(r, count, i, x0, x1);
}

int render_view_at(const Renderer *r, int count, int x) {
    return span_at(r, count, x);
}

/* The bar is drawn beside the buffer and copied in only if it differs
 * from what is there, which is how the caller learns whether it changed:
 * a name can change with any output of any tab, and most output changes
 * none. */
bool render_tabs(Renderer *r, const char *const *names, int count, int active) {
    int rows = r->top < r->height ? r->top : r->height; /* a window lower than the bar */
    if (rows == 0 || count < 1) {
        return false;
    }
    size_t size = (size_t)rows * (size_t)r->width * sizeof(uint32_t);
    if (!r->tab_px) {
        r->tab_px = xmalloc((size_t)r->top * (size_t)r->width * sizeof(uint32_t));
    }
    int half = r->cell_w / 2; /* left clear on both sides of a name */
    for (int i = 0; i < count; i++) {
        int x0, x1;
        render_tab_span(r, count, i, &x0, &x1);
        uint32_t fg = i == active ? RENDER_DEFAULT_FG : RENDER_TAB_FG;
        uint32_t bg = i == active ? RENDER_DEFAULT_BG : RENDER_TAB_BG;
        int edge = i < count - 1 ? x1 - r->scale : x1;
        for (int y = 0; y < rows; y++) {
            uint32_t *px = r->tab_px + (size_t)y * (size_t)r->width;
            for (int x = x0; x < x1; x++) {
                px[x] = x >= edge ? RENDER_TAB_EDGE : bg;
            }
        }
        /* A name is drawn as the screen would draw it: a wide character
         * takes the room of two, and a mark goes on the character before
         * it. A character that no longer fits whole ends the name. */
        const unsigned char *name = (const unsigned char *)names[i];
        size_t len = strlen(names[i]);
        int x = x0 + half;
        while (len > 0) {
            uint32_t cp, marks[CELL_MARKS] = {0};
            size_t n = utf8_decode(name, len, &cp);
            if (n == 0) {
                cp = 0xFFFD;
                n = 1;
            }
            name += n;
            len -= n;
            int width = char_width(cp), on = 0;
            if (width == 0) {
                continue; /* a mark with nothing to go on */
            }
            uint32_t next;
            while (len > 0 && (n = utf8_decode(name, len, &next)) > 0 && char_width(next) == 0) {
                if (on < CELL_MARKS) {
                    marks[on++] = next;
                }
                name += n;
                len -= n;
            }
            if (x + width * r->cell_w > edge - half) {
                break;
            }
            uint8_t with_marks[FONT_H];
            const uint8_t *glyph = font_glyph(cp);
            const uint16_t *wide = width == 2 ? font_wide_glyph(cp) : NULL;
            if (!wide && on > 0) {
                font_glyph_with_marks(cp, marks, on, with_marks);
                glyph = with_marks;
            }
            for (int y = 0; y < rows; y++) {
                int gy = y / r->scale;
                uint16_t bits = wide ? wide[gy] : (uint16_t)(glyph[gy] << 8);
                uint32_t *px = r->tab_px + (size_t)y * (size_t)r->width + x;
                for (int dx = 0; dx < width * r->cell_w; dx++) {
                    px[dx] = (bits & (0x8000 >> (dx / r->scale))) ? fg : bg;
                }
            }
            x += width * r->cell_w;
        }
    }
    if (memcmp(r->tab_px, r->pixels, size) == 0) {
        return false;
    }
    memcpy(r->pixels, r->tab_px, size);
    return true;
}

bool render_draw(Renderer *r, RenderView *v, Screen *s, int *y0, int *y1) {
    bool anew = v->epoch != r->epoch;
    RenderBox box = box_picture(v, s);
    RenderNotice notice = notice_picture(v, s);
    bool all = anew || s->view_moved || !same_box(&box, &v->box) ||
               memcmp(&notice, &v->notice_drawn, sizeof notice) != 0;
    if (anew) {
        /* Whatever was here before goes: another screen's picture, or
         * this one's at another size. */
        int left, right;
        render_view_span(r, v->count, v->index, &left, &right);
        for (int y = r->top; y < r->height; y++) {
            uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
            for (int x = left; x < right; x++) {
                px[x] = RENDER_DEFAULT_BG;
            }
        }
    }
    /* Where the cursor is in the view; nowhere when the view is scrolled
     * so far back that the cursor's line is below it, and nowhere in the
     * dark half of its blinking. */
    int cx, cy;
    if (!screen_view_cursor(s, &cx, &cy) ||
        (typed_in(v) && s->cursor_blinks && r->cursor_dark)) {
        cx = cy = -1;
    }
    bool cursor_moved = cx != v->cursor_x || cy != v->cursor_y ||
                        s->cursor_shape != v->cursor_shape || v->cursor_hollow == typed_in(v);
    bool link_moved = !same_link(&v->link, &v->link_drawn);
    bool under_box = false; /* the row the box lies over was drawn */
    bool under_notice = false;
    int first = -1, last = -1;
    for (int row = 0; row < s->rows; row++) {
        int len, from, to;
        Line *l; /* NULL for a line of the scrollback, which never changes */
        screen_view_row(s, row, &len, &l);
        bool had_cursor = cursor_moved && (row == v->cursor_y || row == cy);
        bool had_link = link_moved && (link_in_row(&v->link, s, row, &from, &to) ||
                                       link_in_row(&v->link_drawn, s, row, &from, &to));
        if (!all && !(l && l->dirty) && !had_cursor && !had_link) {
            continue;
        }
        draw_row(r, v, s, row, row == cy ? cx : -1);
        if (l) {
            l->dirty = false;
        }
        if (first < 0) {
            first = row;
        }
        last = row;
        under_box = under_box || (box.shown && row == box.row);
        under_notice = under_notice || (notice.shown && row == notice.row);
    }
    if (under_box) {
        draw_box(r, v, &box);
    }
    if (under_notice) {
        draw_notice(r, v, &notice); /* over the box, where they meet */
    }
    v->box = box;
    v->notice_drawn = notice;
    v->link_drawn = v->link;
    v->cursor_x = cx;
    v->cursor_y = cy;
    v->cursor_shape = s->cursor_shape;
    v->cursor_hollow = !typed_in(v);
    s->view_moved = false;

    /* The scrollbar is as tall as the grid's part of the buffer, so when
     * its thumb has moved or changed size or colour the whole height
     * counts as changed. */
    int thumb_y, thumb_h;
    render_scrollbar(r, s, &thumb_y, &thumb_h);
    if (anew || thumb_y != v->thumb_y || thumb_h != v->thumb_h || v->thumb_far == v->focused) {
        draw_scrollbar(r, v, thumb_y, thumb_h);
        all = true;
    }
    v->epoch = r->epoch;

    if (all) {
        *y0 = r->top < r->height ? r->top : r->height;
        *y1 = r->height;
        return *y1 > *y0;
    }
    if (first < 0) {
        return false;
    }
    *y0 = r->top + r->pad + first * r->cell_h;
    *y1 = r->top + r->pad + (last + 1) * r->cell_h;
    if (*y0 > r->height) {
        *y0 = r->height;
    }
    if (*y1 > r->height) {
        *y1 = r->height;
    }
    return *y1 > *y0;
}

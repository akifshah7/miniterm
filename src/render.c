#include "render.h"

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
    r->cursor_x = r->cursor_y = -1;
    r->thumb_y = r->thumb_h = -1;
    r->redraw_all = true;
}

void render_free(Renderer *r) {
    free(r->pixels);
    r->pixels = NULL;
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
    r->pixels = xmalloc((size_t)width * (size_t)height * sizeof(uint32_t));
    r->width = width;
    r->height = height;
    r->redraw_all = true;
    return true;
}

void render_pixels_for_grid(const Renderer *r, int cols, int rows, int *width, int *height) {
    *width = cols * r->cell_w + 2 * r->pad + r->bar_w;
    *height = rows * r->cell_h + 2 * r->pad;
}

void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows) {
    *cols = (width - 2 * r->pad - r->bar_w) / r->cell_w;
    *rows = (height - 2 * r->pad) / r->cell_h;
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

/* Which part of its character a cell shows. */
typedef enum { WHOLE, LEFT_HALF, RIGHT_HALF } CellPart;

/* Draws one cell. ch is the character it shows all or half of, and marks
 * the CELL_MARKS marks on it. bar says that a cursor that is a bar stands
 * at this cell's left edge. */
static void draw_cell(Renderer *r, int col, int row, uint32_t ch, const uint32_t *marks,
                      CellPart part, Style style, bool cursor, CursorShape shape, bool bar,
                      bool selected) {
    uint8_t attrs = style.attrs;
    /* Lines and blocks keep their shape, so that they still join. */
    uint8_t drawn = font_fills_cell(ch) ? attrs & (uint8_t)~(ATTR_BOLD | ATTR_ITALIC) : attrs;
    const uint8_t *glyph = part == WHOLE ? font_glyph(ch) : NULL;
    const uint16_t *wide = part == WHOLE ? NULL : font_wide_glyph(ch);
    /* The marks are part of the glyph: bold, italic and the colours take
     * them as they take the letter. The box a wide character is drawn as
     * has none. */
    uint8_t with_marks[FONT_H];
    int count = 0;
    while (count < CELL_MARKS && marks[count]) {
        count++;
    }
    if (glyph && count > 0) {
        font_glyph_with_marks(ch, marks, count, with_marks);
        glyph = with_marks;
    }
    uint32_t fg = pixel_color(style.fg, RENDER_DEFAULT_FG);
    uint32_t bg = pixel_color(style.bg, RENDER_DEFAULT_BG);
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
     * whatever of the character is there. */
    uint32_t line_color = fg;
    int line_px = CURSOR_LINE_PX * r->scale;
    if (attrs & ATTR_DIM) {
        fg = blend(fg, bg);
    }
    int x0 = r->pad + col * r->cell_w;
    int y0 = r->pad + row * r->cell_h;
    int grid_end = r->width - r->bar_w; /* cells keep off the scrollbar */
    int x_end = x0 + r->cell_w < grid_end ? x0 + r->cell_w : grid_end;
    int y_end = y0 + r->cell_h < r->height ? y0 + r->cell_h : r->height;
    for (int y = y0; y < y_end; y++) {
        int gy = (y - y0) / r->scale;
        uint16_t both = styled_bits(wide ? wide[gy] : (uint16_t)(glyph[gy] << 8), gy, drawn);
        uint8_t bits = (uint8_t)(part == RIGHT_HALF ? both : both >> 8);
        uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
        bool under = cursor && shape == CURSOR_UNDERLINE && y >= y0 + r->cell_h - line_px;
        for (int x = x0; x < x_end; x++) {
            bool bar_px = bar && x < x0 + line_px;
            px[x] = under || bar_px ? line_color
                    : (bits & (0x80 >> ((x - x0) / r->scale))) ? fg : bg;
        }
    }
}

static void draw_row(Renderer *r, const Screen *s, int row, int cursor_col) {
    int len;
    const Cell *cells = screen_view_row(s, row, &len, NULL);
    int from = 0, to = 0; /* the selected columns */
    screen_selection_in_row(s, row, &from, &to);
    /* The cursor is as wide as the character it is on: on either cell of
     * a wide one it covers both. As a bar it stands before the character. */
    int cursor_from = cursor_col, cursor_to = cursor_col + 1;
    if (cursor_col >= 0 && cursor_col < len) {
        if (cell_is_tail(cells, cursor_col)) {
            cursor_from--;
        } else if (cursor_col + 1 < len && cell_is_tail(cells, cursor_col + 1)) {
            cursor_to++;
        }
    }
    for (int col = 0; col < s->cols; col++) {
        static const uint32_t none[CELL_MARKS];
        uint32_t ch = ' ';
        const uint32_t *marks = none;
        Style style = {COLOR_DEFAULT, COLOR_DEFAULT, 0};
        CellPart part = WHOLE;
        if (col < len) {
            ch = cells[col].ch;
            marks = cells[col].marks;
            style = cells[col].style;
            if (cell_is_tail(cells, col)) {
                ch = cells[col - 1].ch;
                part = RIGHT_HALF;
            } else if (ch == CELL_NONE) {
                ch = ' '; /* left over where a wide character did not fit */
            } else if (char_width(ch) == 2) {
                part = LEFT_HALF;
            }
        }
        bool cursor = col >= cursor_from && col < cursor_to;
        draw_cell(r, col, row, ch, marks, part, style, cursor, s->cursor_shape,
                  cursor && s->cursor_shape == CURSOR_BAR && col == cursor_from,
                  col >= from && col < to);
    }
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
    *h = (int)((long long)r->height * s->rows / all);
    if (*h < least) {
        *h = least;
    }
    if (*h > r->height || kept == 0) {
        *h = r->height;
    }
    int travel = r->height - *h;
    *y = kept > 0 ? (int)(((long long)travel * (kept - s->view_up) + kept / 2) / kept) : 0;
}

int render_scrollbar_view(const Renderer *r, const Screen *s, int y) {
    int thumb_y, thumb_h;
    render_scrollbar(r, s, &thumb_y, &thumb_h);
    int kept = s->scrollback_count;
    int travel = r->height - thumb_h;
    if (travel <= 0) {
        return s->view_up;
    }
    y = y < 0 ? 0 : y > travel ? travel : y;
    return kept - (int)(((long long)y * kept + travel / 2) / travel);
}

static void draw_scrollbar(Renderer *r, int thumb_y, int thumb_h) {
    int x0 = r->width - r->bar_w > 0 ? r->width - r->bar_w : 0;
    int inset = THUMB_INSET_PX * r->scale;
    for (int y = 0; y < r->height; y++) {
        uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
        bool thumb_row = y >= thumb_y && y < thumb_y + thumb_h;
        for (int x = x0; x < r->width; x++) {
            bool thumb = thumb_row && x >= x0 + inset && x < r->width - inset;
            px[x] = thumb ? RENDER_SCROLLBAR_THUMB : RENDER_SCROLLBAR_TRACK;
        }
    }
    r->thumb_y = thumb_y;
    r->thumb_h = thumb_h;
}

bool render_draw(Renderer *r, Screen *s, int *y0, int *y1) {
    bool all = r->redraw_all || s->view_moved;
    if (r->redraw_all) {
        for (size_t i = 0, n = (size_t)r->width * (size_t)r->height; i < n; i++) {
            r->pixels[i] = RENDER_DEFAULT_BG;
        }
    }
    /* Where the cursor is in the view; nowhere when the view is scrolled
     * so far back that the cursor's line is below it, and nowhere in the
     * dark half of its blinking. */
    int cx, cy;
    if (!screen_view_cursor(s, &cx, &cy) || (s->cursor_blinks && r->cursor_dark)) {
        cx = cy = -1;
    }
    bool cursor_moved = cx != r->cursor_x || cy != r->cursor_y ||
                        s->cursor_shape != r->cursor_shape;
    int first = -1, last = -1;
    for (int row = 0; row < s->rows; row++) {
        int len;
        Line *l; /* NULL for a line of the scrollback, which never changes */
        screen_view_row(s, row, &len, &l);
        bool had_cursor = cursor_moved && (row == r->cursor_y || row == cy);
        if (!all && !(l && l->dirty) && !had_cursor) {
            continue;
        }
        draw_row(r, s, row, row == cy ? cx : -1);
        if (l) {
            l->dirty = false;
        }
        if (first < 0) {
            first = row;
        }
        last = row;
    }
    r->cursor_x = cx;
    r->cursor_y = cy;
    r->cursor_shape = s->cursor_shape;
    s->view_moved = false;

    /* The scrollbar is as tall as the buffer, so when its thumb has moved
     * or changed size the whole height counts as changed. */
    int thumb_y, thumb_h;
    render_scrollbar(r, s, &thumb_y, &thumb_h);
    if (r->redraw_all || thumb_y != r->thumb_y || thumb_h != r->thumb_h) {
        draw_scrollbar(r, thumb_y, thumb_h);
        all = true;
    }
    r->redraw_all = false;

    if (all) {
        *y0 = 0;
        *y1 = r->height;
        return true;
    }
    if (first < 0) {
        return false;
    }
    *y0 = r->pad + first * r->cell_h;
    *y1 = r->pad + (last + 1) * r->cell_h;
    if (*y0 > r->height) {
        *y0 = r->height;
    }
    if (*y1 > r->height) {
        *y1 = r->height;
    }
    return *y1 > *y0;
}

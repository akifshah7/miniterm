#include <stdlib.h>

#include "font.h"
#include "render.h"
#include "test.h"

/* How many pixels of one cell differ from the top-left pixel of the buffer,
 * which is always background (it lies in the border). */
static int ink(const Renderer *r, int col, int row) {
    uint32_t bg = r->pixels[0];
    int n = 0;
    for (int y = 0; y < r->cell_h; y++) {
        for (int x = 0; x < r->cell_w; x++) {
            int px = r->pad + col * r->cell_w + x;
            int py = r->pad + row * r->cell_h + y;
            n += r->pixels[(size_t)py * (size_t)r->width + (size_t)px] != bg;
        }
    }
    return n;
}

static int glyph_pixels(uint32_t cp) {
    const uint8_t *g = font_glyph(cp);
    int n = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            n += (g[y] >> x) & 1;
        }
    }
    return n;
}

static void check_drawing(int scale) {
    Renderer r;
    Screen s;
    int w, h, cols, rows, y0, y1;
    int cell = FONT_W * FONT_H * scale * scale;

    render_init(&r, scale);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 4, 3);
    render_pixels_for_grid(&r, 4, 3, &w, &h);
    /* Four cells, two pixels around them, and the scrollbar beside them. */
    CHECK(w == (4 * FONT_W + 4 + RENDER_SCROLLBAR_PX) * scale && h == (3 * FONT_H + 4) * scale);
    render_grid_for_pixels(&r, w, h, &cols, &rows);
    CHECK(cols == 4 && rows == 3);
    render_grid_for_pixels(&r, w + r.cell_w - 1, h - 1, &cols, &rows);
    CHECK(cols == 4 && rows == 2); /* part of a cell does not count */
    render_grid_for_pixels(&r, 1, 1, &cols, &rows);
    CHECK(cols == 1 && rows == 1);

    CHECK(render_set_size(&r, w, h));
    CHECK(!render_set_size(&r, w, h));

    /* An empty screen: only the cursor block, top left. */
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == cell);
    CHECK(ink(&r, 1, 0) == 0 && ink(&r, 0, 1) == 0 && ink(&r, 3, 2) == 0);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1)); /* nothing changed */

    /* A letter: its pixels where it was written, the cursor after it. */
    screen_put(&s, 'A');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h); /* only the first row */
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 1, 0) == cell);

    /* Under the cursor a letter is drawn in reverse. */
    screen_backspace(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 1, 0) == 0);

    /* A hidden cursor is not drawn: the letter is itself again. Shown
     * again, it is back. Only its row is redrawn each time. */
    s.cursor_hidden = true;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    s.cursor_hidden = false;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * scale * scale);

    /* Moving the cursor to another row redraws the row it left as well. */
    screen_linefeed(&s);
    screen_linefeed(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + 3 * r.cell_h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 0, 2) == cell);

    /* A buffer smaller than the grid is clipped, not overrun. */
    CHECK(render_set_size(&r, w - 3, h - 3));
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y1 == h - 3);

    screen_free(&s);
    render_free(&r);
}

/* How many pixels of a glyph are set outside its first `left` columns and
 * its last `bottom` rows. */
static int glyph_pixels_outside(uint32_t cp, int left, int bottom) {
    const uint8_t *g = font_glyph(cp);
    int n = 0;
    for (int y = 0; y < FONT_H - bottom; y++) {
        for (int x = left; x < FONT_W; x++) {
            n += (g[y] >> (FONT_W - 1 - x)) & 1;
        }
    }
    return n;
}

/* How many pixels of a glyph are set away from the edge of its cell. */
static int glyph_pixels_inside(uint32_t cp) {
    const uint8_t *g = font_glyph(cp);
    int n = 0;
    for (int y = 1; y < FONT_H - 1; y++) {
        for (int x = 1; x < FONT_W - 1; x++) {
            n += (g[y] >> (FONT_W - 1 - x)) & 1;
        }
    }
    return n;
}

/* The cursor as an underline and as a bar, and one that blinks. */
static void check_cursor_shapes(int scale) {
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    int px = scale * scale;
    int cell = FONT_W * FONT_H * px;

    render_init(&r, scale);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 4, 3);
    render_pixels_for_grid(&r, 4, 3, &w, &h);
    render_set_size(&r, w, h);
    screen_put(&s, 'A');
    screen_backspace(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * px);

    /* An underline: the letter as it is, and the last two rows of the
     * cell filled. Only the cursor's row is drawn again. */
    s.cursor_shape = CURSOR_UNDERLINE;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == (glyph_pixels_outside('A', 0, 2) + 2 * FONT_W) * px);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    uint32_t *last = r.pixels + (size_t)(r.pad + r.cell_h - 1) * (size_t)r.width + (size_t)r.pad;
    uint32_t *above = last - (size_t)(2 * scale) * (size_t)r.width;
    CHECK(last[0] == RENDER_DEFAULT_FG && last[r.cell_w - 1] == RENDER_DEFAULT_FG);
    CHECK(last[r.cell_w] == RENDER_DEFAULT_BG); /* the next cell is not touched */
    CHECK(above[0] == RENDER_DEFAULT_BG);

    /* A bar: the first two columns of the cell filled. */
    s.cursor_shape = CURSOR_BAR;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == (glyph_pixels_outside('A', 2, 0) + 2 * FONT_H) * px);
    uint32_t *first = r.pixels + (size_t)r.pad * (size_t)r.width + (size_t)r.pad;
    CHECK(first[0] == RENDER_DEFAULT_FG && first[2 * scale - 1] == RENDER_DEFAULT_FG);
    CHECK(last[0] == RENDER_DEFAULT_FG && last[2 * scale] == RENDER_DEFAULT_BG);

    /* On an empty cell it is the line alone, and it moves with the cursor. */
    screen_move_to(&s, 2, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * px);
    CHECK(ink(&r, 2, 1) == 2 * FONT_H * px);
    s.cursor_shape = CURSOR_UNDERLINE;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);

    /* In the dark half of its blinking a cursor that blinks is not drawn,
     * and only its row is drawn again when it goes and when it comes back. */
    s.cursor_blinks = true;
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    r.cursor_dark = true;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad + r.cell_h && y1 == r.pad + 2 * r.cell_h);
    CHECK(ink(&r, 2, 1) == 0);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    r.cursor_dark = false;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);
    /* One that does not blink is always drawn. */
    r.cursor_dark = true;
    s.cursor_blinks = false;
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);
    /* A block again. */
    s.cursor_shape = CURSOR_BLOCK;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == cell);

    screen_free(&s);
    render_free(&r);
}

/* When a cursor that blinks is shown and when it is dark, by the time
 * since something last happened at it. */
static void check_blink_times(void) {
    int on = RENDER_BLINK_ON_MS, off = RENDER_BLINK_OFF_MS;
    CHECK(!render_blink_dark(0) && render_blink_wait(0) == on);
    CHECK(!render_blink_dark((uint64_t)on - 1) && render_blink_wait((uint64_t)on - 1) == 1);
    CHECK(render_blink_dark((uint64_t)on) && render_blink_wait((uint64_t)on) == off);
    CHECK(render_blink_dark((uint64_t)(on + off) - 1));
    CHECK(render_blink_wait((uint64_t)(on + off) - 1) == 1);
    CHECK(!render_blink_dark((uint64_t)(on + off)) && render_blink_wait((uint64_t)(on + off)) == on);
    CHECK(render_blink_dark(1000u * (uint64_t)(on + off) + (uint64_t)on + 5));
    CHECK(render_blink_wait(1000u * (uint64_t)(on + off) + (uint64_t)on + 5) == off - 5);
}

/* How many pixels of a cell have this colour. */
static int count(const Renderer *r, int col, int row, uint32_t colour) {
    int n = 0;
    for (int y = 0; y < r->cell_h; y++) {
        for (int x = 0; x < r->cell_w; x++) {
            int px = r->pad + col * r->cell_w + x;
            int py = r->pad + row * r->cell_h + y;
            n += r->pixels[(size_t)py * (size_t)r->width + (size_t)px] == colour;
        }
    }
    return n;
}

/* One pixel of a cell at scale 1: is it the text colour? */
static bool lit(const Renderer *r, int col, int x, int y, uint32_t fg) {
    return r->pixels[(size_t)(r->pad + y) * (size_t)r->width +
                     (size_t)(r->pad + col * r->cell_w + x)] == fg;
}

/* Draws the letter R in a style and checks which two colours its cell is
 * made of, and that the letter's pixels have the first of them. */
static void check_colours(Style style, uint32_t fg, uint32_t bg) {
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    render_init(&r, 1);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 2, 2);
    render_pixels_for_grid(&r, 2, 2, &w, &h);
    render_set_size(&r, w, h);
    s.pen = style;
    screen_put(&s, 'R');
    screen_move_to(&s, 1, 1); /* the cursor out of the way */
    render_draw(&r, &v, &s, &y0, &y1);
    int letter = glyph_pixels('R');
    if (count(&r, 0, 0, fg) != letter || count(&r, 0, 0, bg) != FONT_W * FONT_H - letter) {
        fprintf(stderr, "expected %06x on %06x\n", (unsigned)fg, (unsigned)bg);
    }
    CHECK(count(&r, 0, 0, fg) == letter);
    CHECK(count(&r, 0, 0, bg) == FONT_W * FONT_H - letter);
    screen_free(&s);
    render_free(&r);
}

static void check_styles(void) {
    const uint32_t fg = RENDER_DEFAULT_FG, bg = RENDER_DEFAULT_BG;
    const Color none = COLOR_DEFAULT;

    /* The sixteen colours are xterm's. */
    static const uint32_t sixteen[16] = {
        0x000000, 0xcd0000, 0x00cd00, 0xcdcd00, 0x0000ee, 0xcd00cd, 0x00cdcd, 0xe5e5e5,
        0x7f7f7f, 0xff0000, 0x00ff00, 0xffff00, 0x5c5cff, 0xff00ff, 0x00ffff, 0xffffff,
    };
    check_colours((Style){none, none, 0}, fg, bg);
    for (int i = 0; i < 16; i++) {
        check_colours((Style){COLOR_INDEXED(i), none, 0}, sixteen[i], bg);
        check_colours((Style){none, COLOR_INDEXED(i), 0}, fg, sixteen[i]);
    }
    check_colours((Style){COLOR_INDEXED(0), COLOR_INDEXED(7), 0}, 0x000000, 0xe5e5e5);
    /* The colour cube: six steps of red, green and blue from 16 to 231. */
    check_colours((Style){COLOR_INDEXED(16), COLOR_INDEXED(231), 0}, 0x000000, 0xffffff);
    check_colours((Style){COLOR_INDEXED(21), COLOR_INDEXED(46), 0}, 0x0000ff, 0x00ff00);
    check_colours((Style){COLOR_INDEXED(196), COLOR_INDEXED(17), 0}, 0xff0000, 0x00005f);
    check_colours((Style){COLOR_INDEXED(67), COLOR_INDEXED(208), 0}, 0x5f87af, 0xff8700);
    check_colours((Style){COLOR_INDEXED(110), COLOR_INDEXED(145), 0}, 0x87afd7, 0xafafaf);
    /* The greys from 232 to 255. */
    check_colours((Style){COLOR_INDEXED(232), COLOR_INDEXED(255), 0}, 0x080808, 0xeeeeee);
    check_colours((Style){COLOR_INDEXED(244), COLOR_INDEXED(233), 0}, 0x808080, 0x121212);
    /* Red, green and blue as given. */
    check_colours((Style){COLOR_RGB(0x12, 0x34, 0x56), none, 0}, 0x123456, bg);
    check_colours((Style){none, COLOR_RGB(0xfe, 0xdc, 0xba), 0}, fg, 0xfedcba);
    check_colours((Style){COLOR_RGB(0, 0, 0), COLOR_RGB(255, 255, 255), 0}, 0x000000, 0xffffff);

    /* Reverse swaps the two colours, whatever they are. */
    check_colours((Style){none, none, ATTR_REVERSE}, bg, fg);
    check_colours((Style){COLOR_INDEXED(1), COLOR_INDEXED(4), ATTR_REVERSE}, 0x0000ee, 0xcd0000);
    check_colours((Style){COLOR_RGB(1, 2, 3), none, ATTR_REVERSE}, bg, 0x010203);
    /* Dim text is half way to its background. */
    check_colours((Style){COLOR_RGB(255, 255, 255), COLOR_RGB(0, 0, 0), ATTR_DIM}, 0x7f7f7f,
                  0x000000);
    check_colours((Style){COLOR_RGB(200, 100, 0), COLOR_RGB(0, 100, 200), ATTR_DIM}, 0x646464,
                  0x0064c8);
    check_colours((Style){COLOR_RGB(255, 255, 255), COLOR_RGB(0, 0, 0), ATTR_DIM | ATTR_REVERSE},
                  0x7f7f7f, 0xffffff);

    /* Bold, italic and underline change the shape. Five letters H in a
     * row: plain, bold, italic, underlined, and all three. */
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    render_init(&r, 1);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 5, 2);
    render_pixels_for_grid(&r, 5, 2, &w, &h);
    render_set_size(&r, w, h);
    static const uint8_t attrs[5] = {0, ATTR_BOLD, ATTR_ITALIC, ATTR_UNDERLINE,
                                     ATTR_BOLD | ATTR_ITALIC | ATTR_UNDERLINE};
    for (int i = 0; i < 5; i++) {
        s.pen.attrs = attrs[i];
        screen_put(&s, 'H');
    }
    screen_move_to(&s, 0, 1);
    render_draw(&r, &v, &s, &y0, &y1);
    int plain = glyph_pixels('H');
    CHECK(count(&r, 0, 0, fg) == plain);
    int bold_only = 0, italic_moved = 0, underline_row = 0, underline_else = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            bool p = lit(&r, 0, x, y, fg);
            bool left = x > 0 && lit(&r, 0, x - 1, y, fg);
            bool right = x < FONT_W - 1 && lit(&r, 0, x + 1, y, fg);
            /* Bold: every pixel of the plain letter and the one to its right. */
            bold_only += lit(&r, 1, x, y, fg) != (p || left);
            /* Italic: rows 0-5 one to the right, rows 11-15 one to the left. */
            italic_moved += lit(&r, 2, x, y, fg) != (y < 6 ? left : y >= 11 ? right : p);
            /* Underline: row 13 filled, the rest as it was. */
            if (y == 13) {
                underline_row += lit(&r, 3, x, y, fg);
            } else {
                underline_else += lit(&r, 3, x, y, fg) != p;
            }
        }
    }
    CHECK(bold_only == 0);
    CHECK(count(&r, 1, 0, fg) > plain);
    CHECK(italic_moved == 0);
    CHECK(count(&r, 2, 0, fg) == plain); /* nothing of an H is pushed out of its cell */
    CHECK(underline_row == FONT_W && underline_else == 0);
    CHECK(count(&r, 4, 0, fg) > count(&r, 1, 0, fg)); /* bold and underlined */
    CHECK(count(&r, 4, 0, fg) + count(&r, 4, 0, bg) == FONT_W * FONT_H);

    /* The cursor on a coloured cell is a block in the cell's text colour,
     * with the letter in its background colour; on reversed text it is the
     * other way round. */
    s.pen = (Style){COLOR_INDEXED(1), COLOR_INDEXED(4), 0};
    screen_move_to(&s, 0, 1);
    screen_put(&s, 'H');
    s.pen.attrs = ATTR_REVERSE;
    screen_put(&s, 'H');
    screen_move_to(&s, 0, 1);
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(count(&r, 0, 1, 0x0000ee) == plain && count(&r, 0, 1, 0xcd0000) == FONT_W * FONT_H - plain);
    CHECK(count(&r, 1, 1, 0x0000ee) == plain);
    screen_move_to(&s, 1, 1);
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(count(&r, 0, 1, 0xcd0000) == plain);
    CHECK(count(&r, 1, 1, 0xcd0000) == plain && count(&r, 1, 1, 0x0000ee) == FONT_W * FONT_H - plain);
    screen_free(&s);
    render_free(&r);
}

/* The view scrolled back: kept lines are drawn above the grid's, and the
 * cursor where its line now is, or not at all. */
static void check_scrolled_view(void) {
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    int cell = FONT_W * FONT_H;
    render_init(&r, 1);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 3, 3);
    render_pixels_for_grid(&r, 3, 3, &w, &h);
    render_set_size(&r, w, h);
    for (const char *p = "ABC"; *p; p++) {
        screen_put(&s, (unsigned char)*p);
        screen_put(&s, 'x');
        screen_carriage_return(&s);
        screen_linefeed(&s);
    }
    /* "Ax" has left the top; the grid is "Bx", "Cx" and an empty row. */
    screen_move_to(&s, 2, 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == glyph_pixels('B') && ink(&r, 0, 1) == glyph_pixels('C'));
    CHECK(ink(&r, 2, 0) == cell && ink(&r, 0, 2) == 0);

    /* One line back: every row is drawn again, a row lower. The cursor
     * goes down with its line. */
    screen_scroll_view(&s, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 1, 0) == glyph_pixels('x'));
    CHECK(ink(&r, 0, 1) == glyph_pixels('B') && ink(&r, 0, 2) == glyph_pixels('C'));
    CHECK(ink(&r, 2, 0) == 0 && ink(&r, 2, 1) == cell);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* A cursor whose line is below the view is not drawn; the row it left
     * is drawn again without it. */
    screen_move_to(&s, 0, 2);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad + r.cell_h && y1 == r.pad + 2 * r.cell_h);
    CHECK(ink(&r, 2, 1) == 0 && ink(&r, 0, 2) == glyph_pixels('C'));

    /* Output while scrolled back. The grid scrolls and the view stays on
     * the same three lines: the rows are what they were. What changes is
     * the scrollbar, there being one more line kept each time. */
    int thumb_y, thumb_h, old_y, old_h;
    render_scrollbar(&r, &s, &old_y, &old_h);
    screen_put(&s, 'D');
    screen_carriage_return(&s);
    screen_linefeed(&s);
    CHECK(s.view_up == 2);
    render_scrollbar(&r, &s, &thumb_y, &thumb_h);
    CHECK(thumb_h < old_h);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 0, 1) == glyph_pixels('B'));
    CHECK(ink(&r, 0, 2) == glyph_pixels('C') && ink(&r, 2, 2) == 0);
    screen_put(&s, 'E');
    screen_carriage_return(&s);
    screen_linefeed(&s);
    CHECK(s.view_up == 3);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 0, 1) == glyph_pixels('B'));
    CHECK(ink(&r, 0, 2) == glyph_pixels('C'));
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* A kept line is as long as its text; the rest of its row is blank,
     * whatever was drawn there before. */
    screen_view_bottom(&s);
    screen_move_to(&s, 0, 0);
    screen_erase_line(&s, ERASE_ALL);
    screen_move_to(&s, 2, 1);
    screen_put(&s, 'Z'); /* the grid: an empty row, "E Z", an empty row */
    screen_scroll_up(&s, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('E') && ink(&r, 2, 0) == glyph_pixels('Z'));
    CHECK(ink(&r, 2, 1) == cell);
    screen_scroll_view(&s, 1);
    CHECK(s.scrollback_count == 4 && screen_kept_line(&s, 3)->len == 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == 0 && ink(&r, 1, 0) == 0 && ink(&r, 2, 0) == 0);
    CHECK(ink(&r, 0, 1) == glyph_pixels('E') && ink(&r, 2, 1) == glyph_pixels('Z'));
    CHECK(ink(&r, 2, 2) == cell);

    /* Back at the bottom the grid and its cursor are drawn as before. */
    screen_view_bottom(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('E') && ink(&r, 2, 0) == glyph_pixels('Z'));
    CHECK(ink(&r, 2, 1) == cell && ink(&r, 2, 2) == 0);
    screen_free(&s);
    render_free(&r);
}

static uint32_t pixel(const Renderer *r, int x, int y) {
    return r->pixels[(size_t)y * (size_t)r->width + (size_t)x];
}

static void scroll_off(Screen *s, int lines) {
    while (lines-- > 0) {
        screen_put(s, 'x');
        screen_carriage_return(s);
        screen_linefeed(s);
    }
}

/* The scrollbar: where its thumb is and how tall, which view a place of
 * the thumb stands for, and what is drawn. */
static void check_scrollbar(int scale) {
    const uint32_t track = RENDER_SCROLLBAR_TRACK, thumb = RENDER_SCROLLBAR_THUMB;
    Renderer r;
    Screen s;
    int w, h, y, th, y0, y1;
    render_init(&r, scale);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 4, 10);
    render_pixels_for_grid(&r, 4, 10, &w, &h);
    render_set_size(&r, w, h);
    int bar = RENDER_SCROLLBAR_PX * scale; /* the strip is the last bar columns */
    int mid = w - bar / 2;
    CHECK(r.bar_w == bar && h == 164 * scale);

    /* Nothing kept: the thumb fills the strip, and there is nowhere for
     * it to go. A little track shows on either side of it. */
    render_scrollbar(&r, &s, &y, &th);
    CHECK(y == 0 && th == h);
    CHECK(render_scrollbar_view(&r, &s, 50) == 0);
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(pixel(&r, mid, 0) == thumb && pixel(&r, mid, h - 1) == thumb);
    CHECK(pixel(&r, w - bar, 0) == track && pixel(&r, w - 1, h / 2) == track);
    CHECK(pixel(&r, w - bar - 1, h / 2) == RENDER_DEFAULT_BG);

    /* As many lines kept as the window has rows: the thumb is half the
     * strip, at the bottom while the view is; half way back it is in the
     * middle of its travel, all the way back at the top. */
    scroll_off(&s, 19);
    CHECK(s.scrollback_count == 10);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == h / 2 && y == h / 2);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(pixel(&r, mid, h / 2 - 1) == track && pixel(&r, mid, h / 2) == thumb);
    CHECK(pixel(&r, mid, 0) == track && pixel(&r, mid, h - 1) == thumb);
    screen_scroll_view(&s, 5);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == h / 2 && y == h / 4);
    screen_scroll_view(&s, 5);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == h / 2 && y == 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(pixel(&r, mid, 0) == thumb && pixel(&r, mid, h / 2 - 1) == thumb);
    CHECK(pixel(&r, mid, h / 2) == track && pixel(&r, mid, h - 1) == track);

    /* The other way round: the view that a place of the thumb's top edge
     * stands for. Past either end is the end. */
    CHECK(render_scrollbar_view(&r, &s, 0) == 10);
    CHECK(render_scrollbar_view(&r, &s, h / 4) == 5);
    CHECK(render_scrollbar_view(&r, &s, h / 2) == 0);
    CHECK(render_scrollbar_view(&r, &s, -1000) == 10);
    CHECK(render_scrollbar_view(&r, &s, 1000) == 0);
    /* Every view has a place, and that place stands for that view. */
    for (int up = 0; up <= 10; up++) {
        screen_scroll_view(&s, up - s.view_up);
        render_scrollbar(&r, &s, &y, &th);
        CHECK(render_scrollbar_view(&r, &s, y) == up);
    }

    /* Many lines kept: the thumb is no smaller than can be seen and taken
     * hold of, and its travel is the rest of the strip. */
    screen_view_bottom(&s);
    scroll_off(&s, 284);
    CHECK(s.scrollback_count == 294);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == 12 * scale && y == h - th);
    screen_scroll_view(&s, 294);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == 12 * scale && y == 0);
    CHECK(render_scrollbar_view(&r, &s, 68 * scale) == 162);
    screen_free(&s);

    /* Cells are not drawn on the strip, even when the window is too
     * narrow for the grid it has. */
    screen_init(&s, 4, 10);
    s.pen.attrs = ATTR_REVERSE;
    screen_move_to(&s, 3, 1);
    screen_put(&s, ' '); /* a cell of nothing but the text colour */
    screen_move_to(&s, 0, 0);
    render_set_size(&r, w - 3 * scale, h);
    render_draw(&r, &v, &s, &y0, &y1);
    int strip = w - 3 * scale - bar, row = r.pad + r.cell_h + 1;
    CHECK(pixel(&r, strip - 1, row) == RENDER_DEFAULT_FG);
    CHECK(pixel(&r, strip, row) == track && pixel(&r, strip + bar / 2, row) == thumb);
    /* Nor when the row is drawn again and the strip is not. */
    screen_move_to(&s, 0, 1);
    screen_put(&s, ' ');
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y1 < h);
    CHECK(pixel(&r, strip - 1, row) == RENDER_DEFAULT_FG);
    CHECK(pixel(&r, strip, row) == track && pixel(&r, strip + bar / 2, row) == thumb);
    screen_free(&s);
    render_free(&r);
}

/* How many pixels of one colour there are in the pixel columns x0 up to
 * x1 of the rows y0 up to y1. */
static int count_in(const Renderer *r, int x0, int x1, int y0, int y1, uint32_t colour) {
    int n = 0;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            n += pixel(r, x, y) == colour;
        }
    }
    return n;
}

/* The tab bar: a strip one cell high above the grid and the scrollbar,
 * which both move down by it; the tabs in it, their names and which is in
 * front. */
static void check_tab_bar(int scale) {
    const uint32_t fg = RENDER_DEFAULT_FG, bg = RENDER_DEFAULT_BG;
    const uint32_t tab_fg = RENDER_TAB_FG, tab_bg = RENDER_TAB_BG, edge = RENDER_TAB_EDGE;
    Renderer r;
    Screen s;
    int w, h, cols, rows, y0, y1, y, th, x0, x1;
    int px = scale * scale; /* buffer pixels to one font pixel */
    render_init(&r, scale);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 20, 4);
    render_pixels_for_grid(&r, 20, 4, &w, &h);
    render_set_size(&r, w, h);
    render_draw(&r, &v, &s, &y0, &y1);

    /* Switched off, which it is at first, there is no bar to draw. */
    const char *two[] = {"one", "two"};
    CHECK(r.top == 0 && !render_tabs(&r, two, 2, 0));
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* Switched on, it is one cell high and the same window holds a row
     * less; a window for the same grid is that much higher. */
    CHECK(render_set_tab_bar(&r, true) && !render_set_tab_bar(&r, true));
    int top = FONT_H * scale;
    CHECK(r.top == top);
    render_grid_for_pixels(&r, w, h, &cols, &rows);
    CHECK(cols == 20 && rows == 3);
    int taller_w, taller_h;
    render_pixels_for_grid(&r, 20, 4, &taller_w, &taller_h);
    CHECK(taller_w == w && taller_h == h + top);

    /* Everything below the bar is drawn again: the cursor's block is
     * under it. The bar's own rows are for the tabs to fill. */
    screen_resize(&s, 20, 3);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == top && y1 == h);
    CHECK(count_in(&r, r.pad, r.pad + r.cell_w, top + r.pad, top + r.pad + r.cell_h, fg) ==
          FONT_W * FONT_H * px);

    /* Two tabs share the width. The one in front has the screen's
     * colours and the other is grey. The line that ends the first is in
     * the screen's background colour, so it shows only beside a grey tab. */
    CHECK(edge == bg);
    CHECK(render_tabs(&r, two, 2, 0));
    CHECK(!render_tabs(&r, two, 2, 0)); /* nothing changed */
    int half = w / 2, letters = glyph_pixels('o') + glyph_pixels('n') + glyph_pixels('e');
    render_tab_span(&r, 2, 0, &x0, &x1);
    CHECK(x0 == 0 && x1 == half);
    render_tab_span(&r, 2, 1, &x0, &x1);
    CHECK(x0 == half && x1 == w);
    CHECK(count_in(&r, 0, half, 0, top, fg) == letters * px);
    CHECK(count_in(&r, 0, half, 0, top, bg) == half * top - letters * px);
    letters = glyph_pixels('t') + glyph_pixels('w') + glyph_pixels('o');
    CHECK(count_in(&r, half, w, 0, top, tab_fg) == letters * px);
    CHECK(count_in(&r, half, w, 0, top, tab_bg) == (w - half) * top - letters * px);
    /* A name starts half a cell in from its tab's left edge. */
    CHECK(count_in(&r, 0, r.cell_w / 2, 0, top, fg) == 0);
    CHECK(count_in(&r, r.cell_w / 2, r.cell_w / 2 + r.cell_w, 0, top, fg) ==
          glyph_pixels('o') * px);
    /* The bar is not part of the grid: nothing below it changed. */
    CHECK(count_in(&r, r.pad, r.pad + r.cell_w, top + r.pad, top + r.pad + r.cell_h, fg) ==
          FONT_W * FONT_H * px);

    /* The other tab in front: the colours change places. */
    CHECK(render_tabs(&r, two, 2, 1));
    CHECK(count_in(&r, half, w, 0, top, fg) == letters * px);
    letters = glyph_pixels('o') + glyph_pixels('n') + glyph_pixels('e');
    CHECK(count_in(&r, 0, half - scale, 0, top, tab_fg) == letters * px);
    CHECK(count_in(&r, 0, half - scale, 0, top, tab_bg) == (half - scale) * top - letters * px);
    CHECK(count_in(&r, half - scale, half, 0, top, edge) == scale * top);
    letters = glyph_pixels('t') + glyph_pixels('w') + glyph_pixels('o');
    /* A new name is drawn, the same one is not. */
    const char *renamed[] = {"one", "twos"};
    CHECK(render_tabs(&r, renamed, 2, 1) && !render_tabs(&r, renamed, 2, 1));
    CHECK(count_in(&r, half, w, 0, top, fg) == (letters + glyph_pixels('s')) * px);

    /* Which tab a place is on. */
    CHECK(render_tab_at(&r, 2, 0) == 0 && render_tab_at(&r, 2, half - 1) == 0);
    CHECK(render_tab_at(&r, 2, half) == 1 && render_tab_at(&r, 2, w - 1) == 1);
    CHECK(render_tab_at(&r, 2, -5) == 0 && render_tab_at(&r, 2, w + 5) == 1);
    /* Any number of tabs fills the bar, each beginning where the one
     * before it ends, and every place is on the tab whose span it is in. */
    for (int count = 1; count <= RENDER_MAX_TABS; count++) {
        int end = 0, wrong = 0;
        for (int i = 0; i < count; i++) {
            render_tab_span(&r, count, i, &x0, &x1);
            wrong += x0 != end || x1 <= x0;
            wrong += render_tab_at(&r, count, x0) != i || render_tab_at(&r, count, x1 - 1) != i;
            end = x1;
        }
        CHECK(wrong == 0 && end == w);
    }

    /* A name too long for its tab is cut where the tab ends, half a cell
     * short of the line: nothing of it is on the next tab. With an empty
     * name there, that tab is all background. */
    const char *longer[] = {"MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMM", ""};
    CHECK(render_tabs(&r, longer, 2, 0));
    int fits = (half - scale - r.cell_w) / r.cell_w;
    CHECK(count_in(&r, 0, half, 0, top, fg) == fits * glyph_pixels('M') * px);
    CHECK(count_in(&r, half - scale - r.cell_w / 2, half - scale, 0, top, fg) == 0);
    CHECK(count_in(&r, half, w, 0, top, tab_bg) == (w - half) * top);

    /* A character the font does not have is the stand-in box, and so is
     * a byte that is not UTF-8; each takes one place. */
    const char *odd[] = {"\xc3\xa9", "\xff\xe2\x82"};
    CHECK(render_tabs(&r, odd, 2, 0));
    CHECK(count_in(&r, 0, half, 0, top, fg) == glyph_pixels(0xE9) * px);
    CHECK(count_in(&r, half, w, 0, top, tab_fg) == 3 * glyph_pixels(0xFFFD) * px);

    /* The scrollbar starts under the bar: its strip is that much shorter,
     * and a place of the thumb still stands for the view it shows. */
    int mid = w - r.bar_w / 2;
    render_scrollbar(&r, &s, &y, &th);
    CHECK(y == top && th == h - top);
    CHECK(pixel(&r, mid, top) == RENDER_SCROLLBAR_THUMB && pixel(&r, mid, top - 1) == tab_bg);
    scroll_off(&s, 5);
    CHECK(s.scrollback_count == 3);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == (h - top) / 2 && y == h - th);
    for (int up = 0; up <= 3; up++) {
        screen_scroll_view(&s, up - s.view_up);
        render_scrollbar(&r, &s, &y, &th);
        CHECK(y >= top && render_scrollbar_view(&r, &s, y) == up);
    }
    CHECK(render_scrollbar_view(&r, &s, 0) == 3); /* on the bar is above the strip */
    screen_view_bottom(&s);
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(pixel(&r, mid, top) == RENDER_SCROLLBAR_TRACK);
    CHECK(count_in(&r, w - r.bar_w, w, 0, top, RENDER_SCROLLBAR_TRACK) == 0);

    /* A row that changes is drawn where it now is, and the bar is left
     * alone: drawing the tabs again changes nothing. */
    screen_move_to(&s, 0, 1);
    render_draw(&r, &v, &s, &y0, &y1);
    screen_put(&s, 'x');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == top + r.pad + r.cell_h && y1 == top + r.pad + 2 * r.cell_h);
    CHECK(!render_tabs(&r, odd, 2, 0));

    /* A new size of the window, and the bar has to be drawn again. A
     * window lower than the bar gets as much of it as fits. */
    CHECK(render_set_size(&r, w + 10, h));
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(render_tabs(&r, two, 2, 0));
    CHECK(render_set_size(&r, w, top / 2));
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(render_tabs(&r, two, 2, 0));
    CHECK(count_in(&r, w - 1, w, 0, top / 2, tab_bg) == top / 2);

    /* Switched off again, the grid has its row back. */
    render_set_size(&r, w, h);
    CHECK(render_set_tab_bar(&r, false) && r.top == 0);
    render_grid_for_pixels(&r, w, h, &cols, &rows);
    CHECK(cols == 20 && rows == 4);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(!render_tabs(&r, two, 2, 0));
    CHECK(count_in(&r, 0, w, 0, r.pad, tab_bg) == 0);
    screen_free(&s);
    render_free(&r);
}

/* Views side by side: each has its share of the width, its own grid and
 * scrollbar, and is drawn without touching the other; the one that is not
 * focused shows it. */
static void check_views(int scale) {
    const uint32_t fg = RENDER_DEFAULT_FG, bg = RENDER_DEFAULT_BG;
    const uint32_t track = RENDER_SCROLLBAR_TRACK, thumb = RENDER_SCROLLBAR_THUMB;
    const uint32_t far = RENDER_SCROLLBAR_THUMB_FAR;
    Renderer r;
    RenderView left, right;
    Screen a, b;
    int w, h, one_w, y0, y1, x0, x1, cols, rows;
    int px = scale * scale;
    int cell = FONT_W * FONT_H * px;
    /* The box of a cursor that is not focused: a line one font pixel wide
     * round the cell. */
    int box = cell - (FONT_W - 2) * (FONT_H - 2) * px;
    render_init(&r, scale);
    render_view_init(&left);
    render_view_init(&right);
    render_pixels_for_grid(&r, 5, 3, &one_w, &h);
    w = 2 * one_w + 1; /* an odd width: the views are not quite equal */
    render_set_size(&r, w, h);

    /* A view alone has the whole width; two share it, the second from
     * where the first ends, and each holds the grid its width has room
     * for. */
    render_view_span(&r, 1, 0, &x0, &x1);
    CHECK(x0 == 0 && x1 == w);
    render_view_span(&r, 2, 0, &x0, &x1);
    CHECK(x0 == 0 && x1 == one_w);
    render_grid_for_pixels(&r, x1 - x0, h, &cols, &rows);
    CHECK(cols == 5 && rows == 3);
    render_view_span(&r, 2, 1, &x0, &x1);
    CHECK(x0 == one_w && x1 == w);
    render_grid_for_pixels(&r, x1 - x0, h, &cols, &rows);
    CHECK(cols == 5 && rows == 3);
    CHECK(render_view_at(&r, 2, 0) == 0 && render_view_at(&r, 2, one_w - 1) == 0);
    CHECK(render_view_at(&r, 2, one_w) == 1 && render_view_at(&r, 2, w - 1) == 1);
    CHECK(render_view_at(&r, 2, -3) == 0 && render_view_at(&r, 2, w + 3) == 1);
    CHECK(render_view_at(&r, 1, w - 1) == 0);

    screen_init(&a, 5, 3);
    screen_init(&b, 5, 3);
    screen_put(&a, 'A');
    screen_put(&b, 'B');
    screen_put(&b, 'C');
    render_view_place(&left, 0, 2);
    render_view_place(&right, 1, 2);
    left.focused = false;

    /* The left view is drawn in its half, and the other half is left as
     * it was: blank. */
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && y0 == 0 && y1 == h);
    int bar = r.bar_w, gx = r.pad, gy = r.pad;
    CHECK(count_in(&r, gx, gx + r.cell_w, gy, gy + r.cell_h, fg) == glyph_pixels('A') * px);
    CHECK(count_in(&r, one_w, w, 0, h, bg) == (w - one_w) * h);
    /* Its scrollbar is at its own right edge, in the middle of the
     * buffer, with the thumb of a view that is not focused. */
    CHECK(pixel(&r, one_w - bar - 1, h / 2) == bg && pixel(&r, one_w - bar, h / 2) == track);
    CHECK(pixel(&r, one_w - bar / 2, h / 2) == far && pixel(&r, one_w - 1, h / 2) == track);
    /* Its cursor, after the A, is a hollow box. */
    CHECK(count_in(&r, gx + r.cell_w, gx + 2 * r.cell_w, gy, gy + r.cell_h, fg) == box);
    CHECK(pixel(&r, gx + r.cell_w, gy) == fg);
    CHECK(pixel(&r, gx + r.cell_w + scale, gy + scale) == bg);
    CHECK(pixel(&r, gx + 2 * r.cell_w - 1, gy + r.cell_h - 1) == fg);

    /* The right view begins where the left one ends, and drawing it
     * leaves the left one alone. */
    int before = count_in(&r, 0, one_w, 0, h, bg);
    CHECK(render_draw(&r, &right, &b, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(count_in(&r, 0, one_w, 0, h, bg) == before);
    int rx = one_w + r.pad;
    CHECK(count_in(&r, rx, rx + r.cell_w, gy, gy + r.cell_h, fg) == glyph_pixels('B') * px);
    CHECK(count_in(&r, rx + r.cell_w, rx + 2 * r.cell_w, gy, gy + r.cell_h, fg) ==
          glyph_pixels('C') * px);
    /* It is focused: a block for a cursor and the brighter thumb. */
    CHECK(count_in(&r, rx + 2 * r.cell_w, rx + 3 * r.cell_w, gy, gy + r.cell_h, fg) == cell);
    CHECK(pixel(&r, w - bar, h / 2) == track && pixel(&r, w - bar / 2, h / 2) == thumb);
    CHECK(!render_draw(&r, &left, &a, &y0, &y1) && !render_draw(&r, &right, &b, &y0, &y1));

    /* A change in one screen draws that view's row only. */
    screen_put(&a, 'x');
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && y0 == gy && y1 == gy + r.cell_h);
    CHECK(!render_draw(&r, &right, &b, &y0, &y1));
    CHECK(count_in(&r, gx + r.cell_w, gx + 2 * r.cell_w, gy, gy + r.cell_h, fg) ==
          glyph_pixels('x') * px);

    /* The focus goes over: the cursors and the thumbs change places, and
     * nothing else is drawn twice. */
    left.focused = true;
    right.focused = false;
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && render_draw(&r, &right, &b, &y0, &y1));
    CHECK(count_in(&r, gx + 2 * r.cell_w, gx + 3 * r.cell_w, gy, gy + r.cell_h, fg) == cell);
    CHECK(count_in(&r, rx + 2 * r.cell_w, rx + 3 * r.cell_w, gy, gy + r.cell_h, fg) == box);
    CHECK(pixel(&r, one_w - bar / 2, h / 2) == thumb && pixel(&r, w - bar / 2, h / 2) == far);
    CHECK(!render_draw(&r, &left, &a, &y0, &y1) && !render_draw(&r, &right, &b, &y0, &y1));

    /* The box is the same for every shape of cursor, in the colour of the
     * text, round whatever character is there; and it does not blink:
     * only the focused view's cursor goes dark. */
    b.cursor_shape = CURSOR_BAR;
    b.cursor_blinks = true;
    a.cursor_blinks = true;
    screen_move_to(&b, 0, 0);
    CHECK(render_draw(&r, &right, &b, &y0, &y1));
    CHECK(pixel(&r, rx, gy) == fg && pixel(&r, rx + r.cell_w - 1, gy + r.cell_h - 1) == fg);
    CHECK(count_in(&r, rx + scale, rx + r.cell_w - scale, gy + scale, gy + r.cell_h - scale,
                   fg) == glyph_pixels_inside('B') * px);
    CHECK(count_in(&r, rx, rx + r.cell_w, gy, gy + r.cell_h, fg) ==
          box + glyph_pixels_inside('B') * px);
    r.cursor_dark = true;
    CHECK(render_draw(&r, &left, &a, &y0, &y1));
    CHECK(count_in(&r, gx + 2 * r.cell_w, gx + 3 * r.cell_w, gy, gy + r.cell_h, fg) == 0);
    CHECK(!render_draw(&r, &right, &b, &y0, &y1));
    CHECK(pixel(&r, rx, gy) == fg);
    r.cursor_dark = false;
    CHECK(render_draw(&r, &left, &a, &y0, &y1));

    /* A cursor that is hidden stays hidden in a view that is not focused. */
    b.cursor_hidden = true;
    CHECK(render_draw(&r, &right, &b, &y0, &y1));
    CHECK(pixel(&r, rx, gy) == bg);
    CHECK(count_in(&r, rx, rx + r.cell_w, gy, gy + r.cell_h, fg) == glyph_pixels('B') * px);

    /* Under the tab bar both views begin below it. */
    render_set_tab_bar(&r, true);
    int top = r.top;
    screen_resize(&a, 5, 2);
    screen_resize(&b, 5, 2);
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && y0 == top && y1 == h);
    CHECK(render_draw(&r, &right, &b, &y0, &y1) && y0 == top && y1 == h);
    CHECK(count_in(&r, gx, gx + r.cell_w, top + gy, top + gy + r.cell_h, fg) ==
          glyph_pixels('A') * px);
    CHECK(count_in(&r, rx, rx + r.cell_w, top + gy, top + gy + r.cell_h, fg) ==
          glyph_pixels('B') * px);
    CHECK(pixel(&r, one_w - bar, top) == track && pixel(&r, w - bar, top) == track);
    render_set_tab_bar(&r, false);
    screen_resize(&a, 5, 3);
    screen_resize(&b, 5, 3);
    render_draw(&r, &left, &a, &y0, &y1);
    render_draw(&r, &right, &b, &y0, &y1);

    /* The right view goes and the left one has the whole width: it is
     * drawn anew, over what the other left behind, with its scrollbar at
     * the buffer's edge. */
    render_view_place(&left, 0, 1);
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(count_in(&r, one_w - bar, w - bar, 0, h, bg) == (w - one_w) * h);
    CHECK(pixel(&r, w - bar, h / 2) == track && pixel(&r, w - bar / 2, h / 2) == thumb);
    CHECK(count_in(&r, gx, gx + r.cell_w, gy, gy + r.cell_h, fg) == glyph_pixels('A') * px);
    /* Placed where it is already, a view has nothing to draw. */
    render_view_place(&left, 0, 1);
    CHECK(!render_draw(&r, &left, &a, &y0, &y1));

    /* Another screen where one was: after render_invalidate a view draws
     * all of itself, once. */
    render_invalidate(&r);
    CHECK(render_draw(&r, &right, &b, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(!render_draw(&r, &right, &b, &y0, &y1));
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && y0 == 0 && y1 == h);

    /* Views with no room for a cell or even a scrollbar draw inside the
     * buffer all the same. */
    render_set_size(&r, 3, h);
    render_view_place(&left, 0, 2);
    render_view_place(&right, 1, 2);
    CHECK(render_draw(&r, &left, &a, &y0, &y1) && render_draw(&r, &right, &b, &y0, &y1));
    CHECK(count_in(&r, 0, 3, 0, h, bg) == 0);
    screen_free(&a);
    screen_free(&b);
    render_free(&r);
}

/* Selected cells are drawn with their two colours swapped. */
static void check_selection(void) {
    const uint32_t fg = RENDER_DEFAULT_FG, bg = RENDER_DEFAULT_BG;
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    int cell = FONT_W * FONT_H, a = glyph_pixels('a'), b = glyph_pixels('b');
    render_init(&r, 1);
    RenderView v;
    render_view_init(&v);
    screen_init(&s, 4, 2);
    render_pixels_for_grid(&r, 4, 2, &w, &h);
    render_set_size(&r, w, h);
    screen_put(&s, 'a');
    s.pen.attrs = ATTR_REVERSE;
    screen_put(&s, 'b');
    s.pen.attrs = 0;
    screen_put(&s, 'a');
    screen_move_to(&s, 3, 1);
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(count(&r, 0, 0, fg) == a && count(&r, 0, 0, bg) == cell - a);
    CHECK(count(&r, 1, 0, bg) == b && count(&r, 1, 0, fg) == cell - b);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* The first two cells of the first row, and the second row to its
     * end. A cell that was reverse already looks plain. */
    screen_select(&s, (Pos){0, 0}, (Pos){0, 2});
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, bg) == a && count(&r, 0, 0, fg) == cell - a);
    CHECK(count(&r, 1, 0, fg) == b && count(&r, 1, 0, bg) == cell - b);
    CHECK(count(&r, 2, 0, fg) == a && count(&r, 3, 0, bg) == cell);
    screen_select(&s, (Pos){0, 2}, (Pos){1, 5});
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, fg) == a && count(&r, 2, 0, bg) == a);
    CHECK(count(&r, 3, 0, fg) == cell && count(&r, 0, 1, fg) == cell);
    /* The cursor in selected text is the one cell that is not swapped. */
    CHECK(count(&r, 2, 1, fg) == cell && count(&r, 3, 1, bg) == cell);

    /* With the selection gone everything is drawn as it was. */
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    screen_clear_selection(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 2, 0, fg) == a && count(&r, 3, 0, bg) == cell);
    CHECK(count(&r, 0, 1, bg) == cell && count(&r, 3, 1, fg) == cell);
    screen_free(&s);
    render_free(&r);
}

/* The search box: where it is drawn, what is in it, and when the view is
 * drawn again for it. */
static void check_search_box(int scale) {
    const uint32_t fg = RENDER_SEARCH_FG, bg = RENDER_SEARCH_BG, red = RENDER_SEARCH_BG_FAILED;
    const uint32_t text = RENDER_DEFAULT_FG, ground = RENDER_DEFAULT_BG;
    Renderer r;
    Screen s;
    RenderView v;
    int w, h, y0, y1;
    int px = scale * scale, cell = FONT_W * FONT_H * px;
    int mark = 2 * FONT_H * px;                          /* a bar two font pixels wide */
    int hollow = cell - (FONT_W - 2) * (FONT_H - 2) * px; /* a line round the cell */
    uint32_t typed[40];
    for (int i = 0; i < 40; i++) {
        typed[i] = (uint32_t)('a' + i % 26);
    }
    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 40, 3);
    render_pixels_for_grid(&r, 40, 3, &w, &h);
    render_set_size(&r, w, h);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, text) == cell && !v.box.shown);

    /* An empty box: the last twenty-four cells of the first row, the word
     * and the mark after it. Everything is drawn anew for it. */
    render_view_search(&v, typed, 0, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(v.box.shown && !v.box.failed && v.box.row == 0 && v.box.col == 16);
    CHECK(v.box.width == RENDER_SEARCH_COLS && v.box.width == 24 && v.box.caret == 7);
    CHECK(count(&r, 15, 0, ground) == cell && count(&r, 16, 0, bg) == cell);
    CHECK(count(&r, 17, 0, fg) == glyph_pixels('F') * px);
    CHECK(count(&r, 17, 0, bg) == cell - glyph_pixels('F') * px);
    CHECK(count(&r, 21, 0, fg) == glyph_pixels(':') * px);
    CHECK(count(&r, 23, 0, fg) == mark && count(&r, 23, 0, bg) == cell - mark);
    CHECK(count(&r, 24, 0, bg) == cell && count(&r, 39, 0, bg) == cell);
    CHECK(count(&r, 16, 1, ground) == cell && count(&r, 39, 2, ground) == cell);
    /* It keeps off the scrollbar, as the cells do. */
    CHECK(count_in(&r, w - r.bar_w, w, 0, h, bg) == 0);
    /* The keyboard is the box's now: the screen's cursor is hollow. */
    CHECK(count(&r, 0, 0, text) == hollow);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* What is typed stands after the word, and the mark after that. */
    render_view_search(&v, typed, 2, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(v.box.caret == 9);
    CHECK(count(&r, 23, 0, fg) == glyph_pixels('a') * px);
    CHECK(count(&r, 24, 0, fg) == glyph_pixels('b') * px);
    CHECK(count(&r, 25, 0, fg) == mark && count(&r, 26, 0, bg) == cell);
    render_view_search(&v, typed, 2, false);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* Not found: the same in another colour. */
    render_view_search(&v, typed, 2, true);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && v.box.failed);
    CHECK(count(&r, 16, 0, red) == cell && count(&r, 25, 0, fg) == mark);
    CHECK(count(&r, 24, 0, red) == cell - glyph_pixels('b') * px);
    CHECK(count_in(&r, 0, w, 0, h, bg) == 0);

    /* More than there is room for: the end of it, and the mark in the
     * last cell. */
    render_view_search(&v, typed, 40, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.caret == 23 && v.box.cells[7] == typed[24] && v.box.cells[22] == typed[39]);
    CHECK(count(&r, 23, 0, fg) == glyph_pixels(typed[24]) * px);
    CHECK(count(&r, 38, 0, fg) == glyph_pixels(typed[39]) * px);
    CHECK(count(&r, 39, 0, fg) == mark);
    render_view_search(&v, typed, 2, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));

    /* What a program writes in the first row is drawn, and the box over
     * it again: only that row is drawn for it. */
    screen_move_to(&s, 18, 0);
    screen_put(&s, 'Q');
    screen_move_to(&s, 0, 0);
    screen_put(&s, 'Z');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(count(&r, 0, 0, text) == glyph_pixels('Z') * px);
    CHECK(count(&r, 1, 0, text) == hollow);
    CHECK(count(&r, 18, 0, fg) == glyph_pixels('i') * px && count(&r, 18, 0, text) == 0);
    CHECK(count(&r, 16, 0, bg) == cell);
    /* A change in another row leaves the box's row alone. */
    screen_move_to(&s, 0, 2);
    screen_put(&s, 'Z');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y1 == r.pad + 3 * r.cell_h && count(&r, 16, 0, bg) == cell);

    /* A cursor that blinks does not blink while it is hollow. */
    s.cursor_blinks = true;
    r.cursor_dark = true;
    render_draw(&r, &v, &s, &y0, &y1);
    CHECK(count(&r, 1, 2, text) == hollow);
    s.cursor_blinks = false;
    r.cursor_dark = false;

    /* Selected cells of the first row that the box would hide: the box
     * goes to the last row. Selected cells beside it, or in another row,
     * leave it where it is. */
    screen_select(&s, (Pos){0, 18}, (Pos){0, 19});
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && v.box.row == 2 && v.box.col == 16);
    CHECK(count(&r, 18, 0, ground) == glyph_pixels('Q') * px);
    CHECK(count(&r, 18, 0, text) == cell - glyph_pixels('Q') * px);
    CHECK(count(&r, 16, 0, ground) == cell && count(&r, 16, 2, bg) == cell);
    CHECK(count(&r, 25, 2, fg) == mark);
    screen_select(&s, (Pos){0, 0}, (Pos){0, 16});
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && v.box.row == 0);
    CHECK(count(&r, 16, 0, bg) == cell && count(&r, 16, 2, ground) == cell);
    screen_select(&s, (Pos){0, 0}, (Pos){0, 17});
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && v.box.row == 2);
    screen_select(&s, (Pos){1, 0}, (Pos){2, 40});
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && v.box.row == 0);
    screen_clear_selection(&s);
    render_draw(&r, &v, &s, &y0, &y1);

    /* The box is taken away: the row under it is as the screen has it,
     * and the cursor is a block again. */
    render_view_search(&v, NULL, 0, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(!v.box.shown && count_in(&r, 0, w, 0, h, bg) == 0);
    CHECK(count(&r, 18, 0, text) == glyph_pixels('Q') * px);
    CHECK(count(&r, 1, 2, text) == cell);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    screen_free(&s);

    /* A grid narrower than the box: the box is as wide as the grid, and
     * under sixteen cells the word is left out. With one row there is no
     * other row to go to. */
    screen_init(&s, 10, 1);
    render_pixels_for_grid(&r, 10, 1, &w, &h);
    render_set_size(&r, w, h);
    render_view_search(&v, typed, 2, false);
    screen_select(&s, (Pos){0, 0}, (Pos){0, 5});
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.row == 0 && v.box.col == 0 && v.box.width == 10 && v.box.caret == 2);
    CHECK(count(&r, 0, 0, fg) == glyph_pixels('a') * px && count(&r, 2, 0, fg) == mark);
    CHECK(count(&r, 9, 0, bg) == cell && count_in(&r, w - r.bar_w, w, 0, h, bg) == 0);
    render_view_search(&v, typed, 40, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.caret == 9 && v.box.cells[0] == typed[31] && v.box.cells[8] == typed[39]);
    screen_free(&s);
    screen_init(&s, 16, 2);
    render_pixels_for_grid(&r, 16, 2, &w, &h);
    render_set_size(&r, w, h);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.col == 0 && v.box.width == 16 && v.box.caret == 15 && v.box.cells[1] == 'F');
    CHECK(v.box.cells[7] == typed[32]);
    screen_free(&s);

    /* Of two views side by side each has its own box, in its own part of
     * the buffer. */
    Screen left, right;
    RenderView a, b;
    screen_init(&left, 12, 2);
    screen_init(&right, 12, 2);
    render_pixels_for_grid(&r, 12, 2, &w, &h);
    render_set_size(&r, 2 * w, h);
    render_view_init(&a);
    render_view_init(&b);
    render_view_place(&a, 0, 2);
    render_view_place(&b, 1, 2);
    b.focused = false;
    render_view_search(&b, typed, 1, false);
    render_draw(&r, &a, &left, &y0, &y1);
    render_draw(&r, &b, &right, &y0, &y1);
    CHECK(count_in(&r, 0, w, 0, h, bg) == 0);
    CHECK(count_in(&r, w + r.pad, w + r.pad + 12 * r.cell_w, r.pad, r.pad + r.cell_h, bg) ==
          12 * cell - glyph_pixels('a') * px - mark);
    CHECK(count_in(&r, w, 2 * w, r.pad + r.cell_h, h, bg) == 0);
    screen_free(&left);
    screen_free(&right);
    render_free(&r);
}

/* A link: the cells of a stretch of text are drawn underlined, in the
 * rows it is in, wherever the view shows its text, and plain again when
 * it goes. */
static void check_link(int scale) {
    const uint32_t fg = RENDER_DEFAULT_FG, bg = RENDER_DEFAULT_BG;
    Renderer r;
    Screen s;
    RenderView v;
    int w, h, y0, y1;
    int px = scale * scale, cell = FONT_W * FONT_H * px;
    int line = FONT_W * px; /* one row of font pixels across the cell */
    int plain = glyph_pixels('H') * px, lined = plain + line;
    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 4, 4);
    render_pixels_for_grid(&r, 4, 4, &w, &h);
    render_set_size(&r, w, h);
    /* Six letters, which run on into the second row, and three in the
     * third. */
    for (int i = 0; i < 6; i++) {
        screen_put(&s, 'H');
    }
    screen_move_to(&s, 0, 2);
    for (int i = 0; i < 3; i++) {
        screen_put(&s, 'H');
    }
    screen_move_to(&s, 3, 3);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, fg) == plain && count(&r, 1, 1, fg) == plain);
    CHECK(count(&r, 2, 1, fg) == 0 && count(&r, 3, 2, fg) == 0);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* From the third cell of the first row to the first of the second:
     * those cells have the line, and those two rows are all that is
     * drawn. */
    Pos start = {0, 2}, end = {1, 1};
    CHECK(render_view_link(&v, &start, &end));
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + 2 * r.cell_h);
    CHECK(count(&r, 0, 0, fg) == plain && count(&r, 1, 0, fg) == plain);
    CHECK(count(&r, 2, 0, fg) == lined && count(&r, 3, 0, fg) == lined);
    CHECK(count(&r, 0, 1, fg) == lined && count(&r, 1, 1, fg) == plain);
    CHECK(count(&r, 2, 1, fg) == 0 && count(&r, 0, 2, fg) == plain);
    CHECK(count(&r, 2, 0, fg) + count(&r, 2, 0, bg) == cell);
    /* The line is where an underlined character has its line: the
     * fourteenth row of font pixels, all the way across. */
    CHECK(count_in(&r, r.pad + 2 * r.cell_w, r.pad + 4 * r.cell_w, r.pad + 13 * scale,
                   r.pad + 14 * scale, fg) == 2 * line);
    /* The same link once more is nothing new. */
    CHECK(!render_view_link(&v, &start, &end));
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* Another one, in the third row and on into its blank rest: the rows
     * of the old one are drawn plain and the row of the new one with the
     * line, which a blank has too. */
    start = (Pos){2, 1};
    end = (Pos){2, 4};
    CHECK(render_view_link(&v, &start, &end));
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + 3 * r.cell_h);
    CHECK(count(&r, 2, 0, fg) == plain && count(&r, 0, 1, fg) == plain);
    CHECK(count(&r, 0, 2, fg) == plain && count(&r, 1, 2, fg) == lined);
    CHECK(count(&r, 2, 2, fg) == lined && count(&r, 3, 2, fg) == line);

    /* A row that is drawn because its text changed keeps the line, and a
     * cell that a program underlined looks no different for it. */
    screen_move_to(&s, 0, 2);
    screen_put(&s, 'H');
    s.pen.attrs = ATTR_UNDERLINE;
    screen_put(&s, 'H');
    s.pen.attrs = 0;
    screen_move_to(&s, 3, 3);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad + 2 * r.cell_h && y1 == r.pad + 3 * r.cell_h);
    CHECK(count(&r, 0, 2, fg) == plain && count(&r, 1, 2, fg) == lined);
    CHECK(count(&r, 2, 2, fg) == lined && count(&r, 3, 2, fg) == line);

    /* In selected cells the line has the colour the text has there. */
    screen_select(&s, (Pos){2, 2}, (Pos){2, 5});
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 1, 2, fg) == lined && count(&r, 2, 2, bg) == lined);
    CHECK(count(&r, 2, 2, fg) == cell - lined && count(&r, 3, 2, bg) == line);
    screen_clear_selection(&s);

    /* The link is a stretch of the text and stays on it: when the lines
     * move up a row, and when the view goes back to where they were. */
    screen_move_to(&s, 0, 3);
    screen_linefeed(&s);
    CHECK(s.scrolled_off == 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 1, fg) == plain && count(&r, 1, 1, fg) == lined);
    CHECK(count(&r, 3, 1, fg) == line && count(&r, 1, 2, fg) == 0);
    screen_scroll_view(&s, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 1, 1, fg) == plain && count(&r, 1, 2, fg) == lined);
    CHECK(count(&r, 3, 2, fg) == line);
    screen_view_bottom(&s);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* Taken away, its cells are plain again, and its row is all that is
     * drawn for that. */
    CHECK(render_view_link(&v, NULL, NULL));
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(y0 == r.pad + r.cell_h && y1 == r.pad + 2 * r.cell_h);
    CHECK(count(&r, 0, 1, fg) == plain && count(&r, 2, 1, fg) == plain);
    CHECK(count(&r, 3, 1, fg) == 0);
    CHECK(count(&r, 1, 1, fg) == lined); /* the program's own line stays */
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    CHECK(!render_view_link(&v, NULL, NULL));
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));
    screen_free(&s);
    render_free(&r);
}

/* Box drawing joins from cell to cell: a frame three cells wide and three
 * tall is one closed line, with no pixel missing between two cells and
 * none besides. Bold and italic leave it as it is; drawn like letters,
 * thicker and leaning, the pieces would no longer meet. */
static void check_lines(int scale) {
    static const uint32_t frame[3][3] = {
        {0x250C, 0x2500, 0x2510}, {0x2502, ' ', 0x2502}, {0x2514, 0x2500, 0x2518}};
    Renderer r;
    Screen s;
    RenderView v;
    int w, h, y0, y1;

    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 4, 4);
    render_pixels_for_grid(&r, 4, 4, &w, &h);
    render_set_size(&r, w, h);
    s.cursor_hidden = true;
    uint32_t *plain = NULL;
    for (int pass = 0; pass < 2; pass++) {
        s.pen.attrs = pass == 0 ? 0 : ATTR_BOLD | ATTR_ITALIC;
        for (int row = 0; row < 3; row++) {
            screen_move_to(&s, 0, row);
            for (int col = 0; col < 3; col++) {
                screen_put(&s, frame[row][col]);
            }
        }
        CHECK(render_draw(&r, &v, &s, &y0, &y1));

        /* The line is in column 3 and row 7 of its cells. */
        int left = r.pad + 3 * scale, right = r.pad + (2 * FONT_W + 3) * scale + scale - 1;
        int top = r.pad + 7 * scale, bottom = r.pad + (2 * FONT_H + 7) * scale + scale - 1;
        uint32_t bg = r.pixels[0];
        int gaps = 0, on_the_line = 0, drawn = 0;
        for (int y = top; y <= bottom; y++) {
            for (int x = left; x <= right; x++) {
                bool edge = y < top + scale || y > bottom - scale || x < left + scale ||
                            x > right - scale;
                if (edge) {
                    on_the_line++;
                    gaps += r.pixels[(size_t)y * (size_t)r.width + (size_t)x] == bg;
                }
            }
        }
        for (int row = 0; row < 4; row++) {
            for (int col = 0; col < 4; col++) {
                drawn += ink(&r, col, row);
            }
        }
        CHECK(gaps == 0);
        CHECK(drawn == on_the_line);

        size_t bytes = (size_t)r.width * (size_t)r.height * sizeof *r.pixels;
        if (pass == 0) {
            plain = malloc(bytes);
            memcpy(plain, r.pixels, bytes);
        } else {
            CHECK(memcmp(plain, r.pixels, bytes) == 0);
        }
    }
    free(plain);

    /* A letter in the same pen is not left as it is. */
    screen_move_to(&s, 0, 3);
    screen_put(&s, 'l');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 0, 3) > glyph_pixels('l') * scale * scale);

    screen_free(&s);
    render_free(&r);
}

/* Characters that are not one cell each, in what is drawn besides a
 * screen's own text: the search box, the cursor of a view that is not
 * typed in, the line under a web address, and the names in the tab bar. */
static void check_characters(int scale) {
    const uint32_t fg = RENDER_SEARCH_FG, bg = RENDER_SEARCH_BG;
    const uint32_t text = RENDER_DEFAULT_FG, ground = RENDER_DEFAULT_BG;
    Renderer r;
    Screen s;
    RenderView v;
    int w, h, y0, y1;
    int px = scale * scale, cell = FONT_W * FONT_H * px;
    int mark = 2 * FONT_H * px;
    /* The box every wide character is drawn as: 42 pixels, half of them
     * in each cell, none in the first and last row and column. */
    int wide = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < 2 * FONT_W; x++) {
            wide += (font_wide_glyph(0x65E5)[y] >> x) & 1;
        }
    }
    CHECK(wide == 42);

    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 40, 3);
    render_pixels_for_grid(&r, 40, 3, &w, &h);
    render_set_size(&r, w, h);
    s.cursor_hidden = true;

    /* The search box. A wide character has two cells of it and a mark
     * none: it is drawn on the letter before it, as the character Latin-1
     * has for the two. The mark where the next character goes is after
     * the cells, not after the characters. */
    uint32_t typed[40] = {'a', 0x65E5, 'e', 0x301, 'b'};
    render_view_search(&v, typed, 5, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.col == 16 && v.box.caret == 12);
    CHECK(v.box.cells[7] == 'a' && v.box.cells[8] == 0x65E5 && v.box.cells[9] == CELL_NONE);
    CHECK(v.box.cells[10] == 'e' && v.box.marks[10][0] == 0x301 && v.box.marks[10][1] == 0);
    CHECK(v.box.cells[11] == 'b' && v.box.marks[11][0] == 0 && v.box.cells[12] == ' ');
    CHECK(count(&r, 23, 0, fg) == glyph_pixels('a') * px);
    CHECK(count(&r, 24, 0, fg) == wide / 2 * px && count(&r, 25, 0, fg) == wide / 2 * px);
    CHECK(count(&r, 26, 0, fg) == glyph_pixels(0xE9) * px);
    CHECK(count(&r, 27, 0, fg) == glyph_pixels('b') * px);
    CHECK(count(&r, 28, 0, fg) == mark && count(&r, 29, 0, bg) == cell);
    /* A second mark is kept, a third is not, and a mark with nothing
     * before it is not shown. */
    uint32_t marks[] = {0x301, 'o', 0x308, 0x323, 0x301, 'k'};
    render_view_search(&v, marks, 6, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.caret == 9 && v.box.cells[7] == 'o' && v.box.cells[8] == 'k');
    CHECK(v.box.marks[7][0] == 0x308 && v.box.marks[7][1] == 0x323 && v.box.marks[8][0] == 0);

    /* More than there is room for, and the room begins in the middle of
     * a wide character: nothing of that one is shown. Sixteen cells are
     * free; eight wide characters and a letter are seventeen. */
    for (int i = 0; i < 8; i++) {
        typed[i] = 0x4E00 + (uint32_t)i;
    }
    typed[8] = 'x';
    render_view_search(&v, typed, 9, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.caret == 22 && v.box.cells[7] == 0x4E01 && v.box.cells[8] == CELL_NONE);
    CHECK(v.box.cells[19] == 0x4E07 && v.box.cells[21] == 'x' && v.box.cells[22] == ' ');
    CHECK(count(&r, 23, 0, fg) == wide / 2 * px && count(&r, 37, 0, fg) == glyph_pixels('x') * px);
    CHECK(count(&r, 38, 0, fg) == mark && count(&r, 39, 0, bg) == cell);
    /* The view keeps no more of what is typed than the widest box has
     * cells, and no half character. */
    for (int i = 0; i < 40; i++) {
        typed[i] = i == 28 ? 'y' : 0x4E00 + (uint32_t)i;
    }
    render_view_search(&v, typed, 40, false);
    CHECK(v.search_len == 23 && v.search_text[0] == 'y' && v.search_text[1] == 0x4E00 + 29);
    CHECK(v.search_text[22] == CELL_NONE && v.search_text[21] == 0x4E00 + 39);
    render_view_search(&v, typed, 13, false);
    CHECK(v.search_len == 24 && v.search_text[0] == 0x4E00 + 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.box.caret == 23 && v.box.cells[7] == 0x4E00 + 5 && v.box.cells[21] == 0x4E00 + 12);
    render_view_search(&v, NULL, 0, false);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count_in(&r, 0, w, 0, h, bg) == 0 && count_in(&r, 0, w, 0, h, fg) == 0);

    /* The cursor of a view that is not typed in is one hollow box round
     * both cells of a wide character, whichever of them the cursor is on:
     * no line between the two. */
    screen_move_to(&s, 2, 1);
    screen_put(&s, 0x65E5);
    screen_put(&s, 'z');
    s.cursor_hidden = false;
    v.focused = false;
    int outline = (2 * 2 * FONT_W + 2 * (FONT_H - 2)) * px;
    for (int at = 2; at <= 3; at++) {
        screen_move_to(&s, at, 1);
        CHECK(render_draw(&r, &v, &s, &y0, &y1));
        CHECK(count(&r, 2, 1, text) + count(&r, 3, 1, text) == outline + wide * px);
        CHECK(count(&r, 2, 1, text) == count(&r, 3, 1, text));
        /* Where the two cells meet, above the character. */
        int x = r.pad + 3 * r.cell_w, y = r.pad + r.cell_h;
        CHECK(count_in(&r, x - scale, x + scale, y, y + scale, text) == 2 * px);
        CHECK(count_in(&r, x - scale, x + scale, y + scale, y + 3 * scale, text) == 0);
        CHECK(count(&r, 4, 1, text) == glyph_pixels('z') * px);
    }
    /* On the letter after it, the box is one cell again. */
    screen_move_to(&s, 4, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 2, 1, text) + count(&r, 3, 1, text) == wide * px);
    v.focused = true;
    s.cursor_hidden = true;
    CHECK(render_draw(&r, &v, &s, &y0, &y1));

    /* The line under a link goes through both cells of a wide character
     * and under a letter with a mark, which keeps the mark. */
    screen_move_to(&s, 5, 1);
    screen_put(&s, 'e');
    screen_put(&s, 0x301);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 5, 1, text) == glyph_pixels(0xE9) * px);
    Pos from = {s.scrolled_off + 1, 2}, to = {s.scrolled_off + 1, 6};
    CHECK(render_view_link(&v, &from, &to));
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 2, 1, text) == (wide / 2 + FONT_W) * px);
    CHECK(count(&r, 3, 1, text) == (wide / 2 + FONT_W) * px);
    CHECK(count(&r, 5, 1, text) > glyph_pixels(0xE9) * px);
    CHECK(count(&r, 5, 1, text) <= (glyph_pixels(0xE9) + FONT_W) * px);
    CHECK(count(&r, 6, 1, ground) == cell);
    CHECK(render_view_link(&v, NULL, NULL));

    /* The tab bar: a name's wide character takes the room of two, and a
     * mark is drawn on the letter before it. */
    CHECK(render_set_tab_bar(&r, true));
    int top = r.top, x0, x1, cw = r.cell_w;
    const char *two[] = {"a\xe6\x97\xa5" "e\xcc\x81" "b", "x"};
    CHECK(render_tabs(&r, two, 2, 0));
    int letters = glyph_pixels('a') + wide + glyph_pixels(0xE9) + glyph_pixels('b');
    CHECK(count_in(&r, 0, w / 2, 0, top, text) == letters * px);
    CHECK(count_in(&r, cw / 2 + cw, cw / 2 + 2 * cw, 0, top, text) == wide / 2 * px);
    CHECK(count_in(&r, cw / 2 + 2 * cw, cw / 2 + 3 * cw, 0, top, text) == wide / 2 * px);
    CHECK(count_in(&r, cw / 2 + 3 * cw, cw / 2 + 4 * cw, 0, top, text) ==
          glyph_pixels(0xE9) * px);
    CHECK(count_in(&r, cw / 2 + 4 * cw, cw / 2 + 5 * cw, 0, top, text) == glyph_pixels('b') * px);
    /* Fifteen tabs have room for one cell each: a wide character does
     * not fit, and none of it is drawn; it ends the name. */
    const char *many[15] = {"\xe6\x97\xa5" "a", "a\xe6\x97\xa5" "b"};
    for (int i = 2; i < 15; i++) {
        many[i] = "c";
    }
    CHECK(render_tabs(&r, many, 15, 0));
    render_tab_span(&r, 15, 0, &x0, &x1);
    CHECK(x1 - x0 == 2 * cw + 6 * scale);
    CHECK(count_in(&r, x0, x1, 0, top, text) == 0);
    render_tab_span(&r, 15, 1, &x0, &x1);
    CHECK(count_in(&r, x0, x1, 0, top, RENDER_TAB_FG) == glyph_pixels('a') * px);
    render_tab_span(&r, 15, 2, &x0, &x1);
    CHECK(count_in(&r, x0, x1, 0, top, RENDER_TAB_FG) == glyph_pixels('c') * px);

    screen_free(&s);
    render_free(&r);
}

/* Which cells the search box covers, before it is drawn. */
static void check_search_covers(void) {
    Screen s;
    RenderView v;
    uint32_t typed[2] = {'a', 'b'};
    render_view_init(&v);
    screen_init(&s, 40, 3);
    CHECK(!render_search_covers(&v, &s, 39, 0));
    render_view_search(&v, typed, 2, false);
    CHECK(render_search_covers(&v, &s, 16, 0) && render_search_covers(&v, &s, 39, 0));
    CHECK(!render_search_covers(&v, &s, 15, 0) && !render_search_covers(&v, &s, 16, 1));
    CHECK(!render_search_covers(&v, &s, 39, 2));
    /* A hit under it in the first row sends it to the last. */
    screen_select(&s, (Pos){0, 20}, (Pos){0, 22});
    CHECK(render_search_covers(&v, &s, 16, 2) && render_search_covers(&v, &s, 39, 2));
    CHECK(!render_search_covers(&v, &s, 16, 0) && !render_search_covers(&v, &s, 15, 2));
    render_view_search(&v, NULL, 0, false);
    CHECK(!render_search_covers(&v, &s, 39, 2) && !render_search_covers(&v, &s, 39, 0));
    /* In a view narrower than the box it is the whole row. */
    screen_free(&s);
    screen_init(&s, 10, 2);
    render_view_search(&v, typed, 2, false);
    CHECK(render_search_covers(&v, &s, 0, 0) && render_search_covers(&v, &s, 9, 0));
    CHECK(!render_search_covers(&v, &s, 0, 1));
    screen_free(&s);
}

/* The notice: the whole last row in colours of its own, the longest of
 * its wordings that fits, and the view drawn again when it comes, changes
 * and goes. */
static void check_notice(int scale) {
    const uint32_t fg = RENDER_NOTICE_FG, bg = RENDER_NOTICE_BG;
    const uint32_t text = RENDER_DEFAULT_FG, ground = RENDER_DEFAULT_BG;
    const char *const texts[] = {"vim is running. Close the tab? (y/n)", "Close the tab? (y/n)",
                                 "Close? (y/n)"};
    Renderer r;
    Screen s;
    RenderView v;
    int w, h, y0, y1;
    int px = scale * scale, cell = FONT_W * FONT_H * px;
    int hollow = cell - (FONT_W - 2) * (FONT_H - 2) * px; /* a line round the cell */
    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 40, 3);
    render_pixels_for_grid(&r, 40, 3, &w, &h);
    render_set_size(&r, w, h);
    screen_move_to(&s, 5, 2);
    screen_put(&s, 'Q');
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(!v.notice_drawn.shown && count(&r, 6, 2, text) == cell);
    CHECK(!render_notice_covers(&v, &s, 0, 2));

    /* The longest wording fits 40 columns with a blank before it. It has
     * the last row from end to end, over what the screen has there, and
     * keeps off the scrollbar. Everything is drawn anew for it. */
    render_view_notice(&v, texts, 3);
    CHECK(render_notice_covers(&v, &s, 0, 2) && render_notice_covers(&v, &s, 39, 2));
    CHECK(!render_notice_covers(&v, &s, 0, 1));
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(v.notice_drawn.shown && v.notice_drawn.row == 2 && v.notice_drawn.width == 40);
    CHECK(strcmp(v.notice_drawn.text, " vim is running. Close the tab? (y/n)") == 0);
    CHECK(count(&r, 0, 2, bg) == cell && count(&r, 39, 2, bg) == cell);
    CHECK(count(&r, 1, 2, fg) == glyph_pixels('v') * px);
    CHECK(count(&r, 1, 2, bg) == cell - glyph_pixels('v') * px);
    CHECK(count(&r, 5, 2, fg) == glyph_pixels('i') * px && count(&r, 5, 2, text) == 0);
    CHECK(count(&r, 36, 2, fg) == glyph_pixels(')') * px && count(&r, 37, 2, fg) == 0);
    CHECK(count_in(&r, 0, w, 0, r.pad + 2 * r.cell_h, bg) == 0);
    CHECK(count_in(&r, w - r.bar_w, w, 0, h, bg) == 0);
    /* The keyboard is the notice's now: the screen's cursor is hollow. */
    screen_move_to(&s, 0, 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, text) == hollow);
    render_view_notice(&v, texts, 3);
    CHECK(!render_draw(&r, &v, &s, &y0, &y1));

    /* What a program writes in the last row is drawn, and the notice over
     * it again. */
    screen_move_to(&s, 20, 2);
    screen_put(&s, 'Z');
    screen_move_to(&s, 0, 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(count(&r, 20, 2, text) == 0 && count(&r, 20, 2, fg) == glyph_pixels('s') * px);

    /* Gone: the row is the screen's again, and the cursor a block. */
    render_view_notice(&v, NULL, 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(!v.notice_drawn.shown && count_in(&r, 0, w, 0, h, bg) == 0);
    CHECK(count(&r, 5, 2, text) == glyph_pixels('Q') * px && count(&r, 0, 0, text) == cell);
    CHECK(count(&r, 39, 2, ground) == cell);
    screen_free(&s);

    /* Narrower views get the shorter wordings: the first that fits with
     * its blank, and in a view too narrow for any, the start of the last. */
    screen_init(&s, 21, 2);
    render_view_notice(&v, texts, 3);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(v.notice_drawn.row == 1 && strcmp(v.notice_drawn.text, " Close the tab? (y/n)") == 0);
    screen_free(&s);
    screen_init(&s, 20, 2);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(strcmp(v.notice_drawn.text, " Close? (y/n)") == 0 && v.notice_drawn.width == 20);
    screen_free(&s);
    screen_init(&s, 8, 2);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(strcmp(v.notice_drawn.text, "Close? (") == 0);
    CHECK(render_notice_covers(&v, &s, 7, 1) && !render_notice_covers(&v, &s, 7, 0));
    screen_free(&s);
    render_free(&r);
}

void test_render(void) {
    check_notice(1);
    check_notice(2);
    check_lines(1);
    check_lines(2);
    check_scrollbar(1);
    check_scrollbar(2);
    check_tab_bar(1);
    check_tab_bar(2);
    check_views(1);
    check_views(2);
    check_selection();
    check_search_box(1);
    check_search_box(2);
    check_search_covers();
    check_link(1);
    check_link(2);
    check_characters(1);
    check_characters(2);
    check_scrolled_view();
    check_styles();
    check_drawing(1);
    check_drawing(2);
    check_cursor_shapes(1);
    check_cursor_shapes(2);
    check_blink_times();
}

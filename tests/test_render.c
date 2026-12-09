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
    screen_init(&s, 4, 3);
    render_pixels_for_grid(&r, 4, 3, &w, &h);
    CHECK(w == (4 * FONT_W + 4) * scale && h == (3 * FONT_H + 4) * scale);
    render_grid_for_pixels(&r, w, h, &cols, &rows);
    CHECK(cols == 4 && rows == 3);
    render_grid_for_pixels(&r, w + r.cell_w - 1, h - 1, &cols, &rows);
    CHECK(cols == 4 && rows == 2); /* part of a cell does not count */
    render_grid_for_pixels(&r, 1, 1, &cols, &rows);
    CHECK(cols == 1 && rows == 1);

    CHECK(render_set_size(&r, w, h));
    CHECK(!render_set_size(&r, w, h));

    /* An empty screen: only the cursor block, top left. */
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == cell);
    CHECK(ink(&r, 1, 0) == 0 && ink(&r, 0, 1) == 0 && ink(&r, 3, 2) == 0);
    CHECK(!render_draw(&r, &s, &y0, &y1)); /* nothing changed */

    /* A letter: its pixels where it was written, the cursor after it. */
    screen_put(&s, 'A');
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h); /* only the first row */
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 1, 0) == cell);

    /* Under the cursor a letter is drawn in reverse. */
    screen_backspace(&s);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 1, 0) == 0);

    /* Moving the cursor to another row redraws the row it left as well. */
    screen_linefeed(&s);
    screen_linefeed(&s);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + 3 * r.cell_h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(ink(&r, 0, 2) == cell);

    /* A buffer smaller than the grid is clipped, not overrun. */
    CHECK(render_set_size(&r, w - 3, h - 3));
    CHECK(render_draw(&r, &s, &y0, &y1) && y1 == h - 3);

    screen_free(&s);
    render_free(&r);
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
    screen_init(&s, 2, 2);
    render_pixels_for_grid(&r, 2, 2, &w, &h);
    render_set_size(&r, w, h);
    s.pen = style;
    screen_put(&s, 'R');
    screen_move_to(&s, 1, 1); /* the cursor out of the way */
    render_draw(&r, &s, &y0, &y1);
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
    render_draw(&r, &s, &y0, &y1);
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
    render_draw(&r, &s, &y0, &y1);
    CHECK(count(&r, 0, 1, 0x0000ee) == plain && count(&r, 0, 1, 0xcd0000) == FONT_W * FONT_H - plain);
    CHECK(count(&r, 1, 1, 0x0000ee) == plain);
    screen_move_to(&s, 1, 1);
    render_draw(&r, &s, &y0, &y1);
    CHECK(count(&r, 0, 1, 0xcd0000) == plain);
    CHECK(count(&r, 1, 1, 0xcd0000) == plain && count(&r, 1, 1, 0x0000ee) == FONT_W * FONT_H - plain);
    screen_free(&s);
    render_free(&r);
}

void test_render(void) {
    check_styles();
    check_drawing(1);
    check_drawing(2);
}

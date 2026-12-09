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

    /* A hidden cursor is not drawn: the letter is itself again. Shown
     * again, it is back. Only its row is redrawn each time. */
    s.cursor_hidden = true;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * scale * scale);
    CHECK(!render_draw(&r, &s, &y0, &y1));
    s.cursor_hidden = false;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * scale * scale);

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

/* The cursor as an underline and as a bar, and one that blinks. */
static void check_cursor_shapes(int scale) {
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    int px = scale * scale;
    int cell = FONT_W * FONT_H * px;

    render_init(&r, scale);
    screen_init(&s, 4, 3);
    render_pixels_for_grid(&r, 4, 3, &w, &h);
    render_set_size(&r, w, h);
    screen_put(&s, 'A');
    screen_backspace(&s);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == cell - glyph_pixels('A') * px);

    /* An underline: the letter as it is, and the last two rows of the
     * cell filled. Only the cursor's row is drawn again. */
    s.cursor_shape = CURSOR_UNDERLINE;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == (glyph_pixels_outside('A', 0, 2) + 2 * FONT_W) * px);
    CHECK(!render_draw(&r, &s, &y0, &y1));
    uint32_t *last = r.pixels + (size_t)(r.pad + r.cell_h - 1) * (size_t)r.width + (size_t)r.pad;
    uint32_t *above = last - (size_t)(2 * scale) * (size_t)r.width;
    CHECK(last[0] == RENDER_DEFAULT_FG && last[r.cell_w - 1] == RENDER_DEFAULT_FG);
    CHECK(last[r.cell_w] == RENDER_DEFAULT_BG); /* the next cell is not touched */
    CHECK(above[0] == RENDER_DEFAULT_BG);

    /* A bar: the first two columns of the cell filled. */
    s.cursor_shape = CURSOR_BAR;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad && y1 == r.pad + r.cell_h);
    CHECK(ink(&r, 0, 0) == (glyph_pixels_outside('A', 2, 0) + 2 * FONT_H) * px);
    uint32_t *first = r.pixels + (size_t)r.pad * (size_t)r.width + (size_t)r.pad;
    CHECK(first[0] == RENDER_DEFAULT_FG && first[2 * scale - 1] == RENDER_DEFAULT_FG);
    CHECK(last[0] == RENDER_DEFAULT_FG && last[2 * scale] == RENDER_DEFAULT_BG);

    /* On an empty cell it is the line alone, and it moves with the cursor. */
    screen_move_to(&s, 2, 1);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') * px);
    CHECK(ink(&r, 2, 1) == 2 * FONT_H * px);
    s.cursor_shape = CURSOR_UNDERLINE;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);

    /* In the dark half of its blinking a cursor that blinks is not drawn,
     * and only its row is drawn again when it goes and when it comes back. */
    s.cursor_blinks = true;
    CHECK(!render_draw(&r, &s, &y0, &y1));
    r.cursor_dark = true;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(y0 == r.pad + r.cell_h && y1 == r.pad + 2 * r.cell_h);
    CHECK(ink(&r, 2, 1) == 0);
    CHECK(!render_draw(&r, &s, &y0, &y1));
    r.cursor_dark = false;
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);
    /* One that does not blink is always drawn. */
    r.cursor_dark = true;
    s.cursor_blinks = false;
    CHECK(!render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 2, 1) == 2 * FONT_W * px);
    /* A block again. */
    s.cursor_shape = CURSOR_BLOCK;
    CHECK(render_draw(&r, &s, &y0, &y1));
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

/* The view scrolled back: kept lines are drawn above the grid's, and the
 * cursor where its line now is, or not at all. */
static void check_scrolled_view(void) {
    Renderer r;
    Screen s;
    int w, h, y0, y1;
    int cell = FONT_W * FONT_H;
    render_init(&r, 1);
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
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == glyph_pixels('B') && ink(&r, 0, 1) == glyph_pixels('C'));
    CHECK(ink(&r, 2, 0) == cell && ink(&r, 0, 2) == 0);

    /* One line back: every row is drawn again, a row lower. The cursor
     * goes down with its line. */
    screen_scroll_view(&s, 1);
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 1, 0) == glyph_pixels('x'));
    CHECK(ink(&r, 0, 1) == glyph_pixels('B') && ink(&r, 0, 2) == glyph_pixels('C'));
    CHECK(ink(&r, 2, 0) == 0 && ink(&r, 2, 1) == cell);
    CHECK(!render_draw(&r, &s, &y0, &y1));

    /* A cursor whose line is below the view is not drawn; the row it left
     * is drawn again without it. */
    screen_move_to(&s, 0, 2);
    CHECK(render_draw(&r, &s, &y0, &y1));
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
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 0, 1) == glyph_pixels('B'));
    CHECK(ink(&r, 0, 2) == glyph_pixels('C') && ink(&r, 2, 2) == 0);
    screen_put(&s, 'E');
    screen_carriage_return(&s);
    screen_linefeed(&s);
    CHECK(s.view_up == 3);
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('A') && ink(&r, 0, 1) == glyph_pixels('B'));
    CHECK(ink(&r, 0, 2) == glyph_pixels('C'));
    CHECK(!render_draw(&r, &s, &y0, &y1));

    /* A kept line is as long as its text; the rest of its row is blank,
     * whatever was drawn there before. */
    screen_view_bottom(&s);
    screen_move_to(&s, 0, 0);
    screen_erase_line(&s, ERASE_ALL);
    screen_move_to(&s, 2, 1);
    screen_put(&s, 'Z'); /* the grid: an empty row, "E Z", an empty row */
    screen_scroll_up(&s, 1);
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(ink(&r, 0, 0) == glyph_pixels('E') && ink(&r, 2, 0) == glyph_pixels('Z'));
    CHECK(ink(&r, 2, 1) == cell);
    screen_scroll_view(&s, 1);
    CHECK(s.scrollback_count == 4 && screen_kept_line(&s, 3)->len == 0);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 0) == 0 && ink(&r, 1, 0) == 0 && ink(&r, 2, 0) == 0);
    CHECK(ink(&r, 0, 1) == glyph_pixels('E') && ink(&r, 2, 1) == glyph_pixels('Z'));
    CHECK(ink(&r, 2, 2) == cell);

    /* Back at the bottom the grid and its cursor are drawn as before. */
    screen_view_bottom(&s);
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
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
    render_draw(&r, &s, &y0, &y1);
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
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
    CHECK(pixel(&r, mid, h / 2 - 1) == track && pixel(&r, mid, h / 2) == thumb);
    CHECK(pixel(&r, mid, 0) == track && pixel(&r, mid, h - 1) == thumb);
    screen_scroll_view(&s, 5);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == h / 2 && y == h / 4);
    screen_scroll_view(&s, 5);
    render_scrollbar(&r, &s, &y, &th);
    CHECK(th == h / 2 && y == 0);
    CHECK(render_draw(&r, &s, &y0, &y1) && y0 == 0 && y1 == h);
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
    render_draw(&r, &s, &y0, &y1);
    int strip = w - 3 * scale - bar, row = r.pad + r.cell_h + 1;
    CHECK(pixel(&r, strip - 1, row) == RENDER_DEFAULT_FG);
    CHECK(pixel(&r, strip, row) == track && pixel(&r, strip + bar / 2, row) == thumb);
    /* Nor when the row is drawn again and the strip is not. */
    screen_move_to(&s, 0, 1);
    screen_put(&s, ' ');
    CHECK(render_draw(&r, &s, &y0, &y1) && y1 < h);
    CHECK(pixel(&r, strip - 1, row) == RENDER_DEFAULT_FG);
    CHECK(pixel(&r, strip, row) == track && pixel(&r, strip + bar / 2, row) == thumb);
    screen_free(&s);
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
    screen_init(&s, 4, 2);
    render_pixels_for_grid(&r, 4, 2, &w, &h);
    render_set_size(&r, w, h);
    screen_put(&s, 'a');
    s.pen.attrs = ATTR_REVERSE;
    screen_put(&s, 'b');
    s.pen.attrs = 0;
    screen_put(&s, 'a');
    screen_move_to(&s, 3, 1);
    render_draw(&r, &s, &y0, &y1);
    CHECK(count(&r, 0, 0, fg) == a && count(&r, 0, 0, bg) == cell - a);
    CHECK(count(&r, 1, 0, bg) == b && count(&r, 1, 0, fg) == cell - b);
    CHECK(!render_draw(&r, &s, &y0, &y1));

    /* The first two cells of the first row, and the second row to its
     * end. A cell that was reverse already looks plain. */
    screen_select(&s, (Pos){0, 0}, (Pos){0, 2});
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, bg) == a && count(&r, 0, 0, fg) == cell - a);
    CHECK(count(&r, 1, 0, fg) == b && count(&r, 1, 0, bg) == cell - b);
    CHECK(count(&r, 2, 0, fg) == a && count(&r, 3, 0, bg) == cell);
    screen_select(&s, (Pos){0, 2}, (Pos){1, 5});
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(count(&r, 0, 0, fg) == a && count(&r, 2, 0, bg) == a);
    CHECK(count(&r, 3, 0, fg) == cell && count(&r, 0, 1, fg) == cell);
    /* The cursor in selected text is the one cell that is not swapped. */
    CHECK(count(&r, 2, 1, fg) == cell && count(&r, 3, 1, bg) == cell);

    /* With the selection gone everything is drawn as it was. */
    CHECK(!render_draw(&r, &s, &y0, &y1));
    screen_clear_selection(&s);
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(count(&r, 2, 0, fg) == a && count(&r, 3, 0, bg) == cell);
    CHECK(count(&r, 0, 1, bg) == cell && count(&r, 3, 1, fg) == cell);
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
    int w, h, y0, y1;

    render_init(&r, scale);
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
        CHECK(render_draw(&r, &s, &y0, &y1));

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
    CHECK(render_draw(&r, &s, &y0, &y1));
    CHECK(ink(&r, 0, 3) > glyph_pixels('l') * scale * scale);

    screen_free(&s);
    render_free(&r);
}

void test_render(void) {
    check_lines(1);
    check_lines(2);
    check_scrollbar(1);
    check_scrollbar(2);
    check_selection();
    check_scrolled_view();
    check_styles();
    check_drawing(1);
    check_drawing(2);
    check_cursor_shapes(1);
    check_cursor_shapes(2);
    check_blink_times();
}

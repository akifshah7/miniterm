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

void test_render(void) {
    check_drawing(1);
    check_drawing(2);
}

#include "render.h"

#include <stdlib.h>
#include <string.h>

#include "font.h"
#include "util.h"

#define COLOR_BG 0x00161616u
#define COLOR_FG 0x00d8d8d8u
#define PAD_PX 2

void render_init(Renderer *r, int scale) {
    memset(r, 0, sizeof *r);
    r->scale = scale < 1 ? 1 : scale;
    r->cell_w = FONT_W * r->scale;
    r->cell_h = FONT_H * r->scale;
    r->pad = PAD_PX * r->scale;
    r->cursor_x = r->cursor_y = -1;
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
    *width = cols * r->cell_w + 2 * r->pad;
    *height = rows * r->cell_h + 2 * r->pad;
}

void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows) {
    *cols = (width - 2 * r->pad) / r->cell_w;
    *rows = (height - 2 * r->pad) / r->cell_h;
    if (*cols < 1) {
        *cols = 1;
    }
    if (*rows < 1) {
        *rows = 1;
    }
}

static void draw_cell(Renderer *r, int col, int row, uint32_t ch, uint32_t fg, uint32_t bg) {
    const uint8_t *glyph = font_glyph(ch);
    int x0 = r->pad + col * r->cell_w;
    int y0 = r->pad + row * r->cell_h;
    int x_end = x0 + r->cell_w < r->width ? x0 + r->cell_w : r->width;
    int y_end = y0 + r->cell_h < r->height ? y0 + r->cell_h : r->height;
    for (int y = y0; y < y_end; y++) {
        uint8_t bits = glyph[(y - y0) / r->scale];
        uint32_t *px = r->pixels + (size_t)y * (size_t)r->width;
        for (int x = x0; x < x_end; x++) {
            px[x] = (bits & (0x80 >> ((x - x0) / r->scale))) ? fg : bg;
        }
    }
}

static void draw_row(Renderer *r, const Screen *s, int row) {
    const Cell *cells = s->lines[row].cells;
    for (int col = 0; col < s->cols; col++) {
        bool cursor = row == s->cy && col == s->cx;
        draw_cell(r, col, row, cells[col].ch, cursor ? COLOR_BG : COLOR_FG,
                  cursor ? COLOR_FG : COLOR_BG);
    }
}

bool render_draw(Renderer *r, Screen *s, int *y0, int *y1) {
    bool all = r->redraw_all;
    if (all) {
        for (size_t i = 0, n = (size_t)r->width * (size_t)r->height; i < n; i++) {
            r->pixels[i] = COLOR_BG;
        }
    }
    bool cursor_moved = s->cx != r->cursor_x || s->cy != r->cursor_y;
    int first = -1, last = -1;
    for (int row = 0; row < s->rows; row++) {
        Line *l = &s->lines[row];
        bool had_cursor = cursor_moved && (row == r->cursor_y || row == s->cy);
        if (!all && !l->dirty && !had_cursor) {
            continue;
        }
        draw_row(r, s, row);
        l->dirty = false;
        if (first < 0) {
            first = row;
        }
        last = row;
    }
    r->cursor_x = s->cx;
    r->cursor_y = s->cy;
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

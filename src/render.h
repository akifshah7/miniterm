#ifndef MINITERM_RENDER_H
#define MINITERM_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

/* The colours of a cell that names none, as 0x00RRGGBB. */
#define RENDER_DEFAULT_FG 0x00d8d8d8u
#define RENDER_DEFAULT_BG 0x00161616u

/* Draws a Screen into a plain pixel buffer. Nothing here touches the window
 * system, so the same pixels can go to the window or into a picture file. */
typedef struct {
    int scale;          /* each font pixel covers scale x scale buffer pixels */
    int cell_w, cell_h;
    int pad;            /* empty border around the grid */
    int width, height;
    uint32_t *pixels;   /* width * height, 0x00RRGGBB, top row first */
    int cursor_x, cursor_y; /* cell the cursor was last drawn in */
    bool redraw_all;
} Renderer;

void render_init(Renderer *r, int scale);
void render_free(Renderer *r);

/* Sets the buffer size in pixels. Returns true if the buffer was replaced. */
bool render_set_size(Renderer *r, int width, int height);

/* Window size that shows exactly cols x rows cells, and the reverse. */
void render_pixels_for_grid(const Renderer *r, int cols, int rows, int *width, int *height);
void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows);

/* Brings the buffer up to date with the screen, redrawing only rows that
 * changed. Returns false if nothing was drawn; otherwise *y0..*y1 is the
 * band of pixel rows that changed. */
bool render_draw(Renderer *r, Screen *s, int *y0, int *y1);

#endif

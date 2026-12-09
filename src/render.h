#ifndef MINITERM_RENDER_H
#define MINITERM_RENDER_H

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

/* The colours of a cell that names none, as 0x00RRGGBB. */
#define RENDER_DEFAULT_FG 0x00d8d8d8u
#define RENDER_DEFAULT_BG 0x00161616u

/* The scrollbar: a strip this many font pixels wide at the right edge of
 * the buffer, beside the grid and not on it. */
#define RENDER_SCROLLBAR_PX 6
#define RENDER_SCROLLBAR_TRACK 0x00262626u
#define RENDER_SCROLLBAR_THUMB 0x00808080u

/* Draws a Screen into a plain pixel buffer. Nothing here touches the window
 * system, so the same pixels can go to the window or into a picture file. */
typedef struct {
    int scale;          /* each font pixel covers scale x scale buffer pixels */
    int cell_w, cell_h;
    int pad;            /* empty border around the grid */
    int bar_w;          /* width of the scrollbar strip right of that */
    int width, height;
    uint32_t *pixels;   /* width * height, 0x00RRGGBB, top row first */
    int cursor_x, cursor_y; /* cell the cursor was last drawn in */
    CursorShape cursor_shape; /* and as what */
    /* A cursor that blinks is in its dark half and is not to be drawn.
     * Whoever knows the time sets this (see render_blink_dark). */
    bool cursor_dark;
    int thumb_y, thumb_h;   /* where the scrollbar's thumb was last drawn */
    bool redraw_all;
} Renderer;

void render_init(Renderer *r, int scale);
void render_free(Renderer *r);

/* Sets the buffer size in pixels. Returns true if the buffer was replaced. */
bool render_set_size(Renderer *r, int width, int height);

/* Window size that shows exactly cols x rows cells with the scrollbar
 * beside them, and the reverse. */
void render_pixels_for_grid(const Renderer *r, int cols, int rows, int *width, int *height);
void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows);

/* Brings the buffer up to date with the screen's view (the grid, or older
 * lines when it is scrolled back), redrawing only rows that changed. The
 * cursor is drawn where its line is in view, in the shape the screen says
 * (not at all while cursor_dark is set and it blinks), and selected cells
 * with their two colours swapped. Returns false if nothing was drawn; otherwise *y0..*y1 is the
 * band of pixel rows that changed. */
bool render_draw(Renderer *r, Screen *s, int *y0, int *y1);

/* A cursor that blinks is shown for RENDER_BLINK_ON_MS and then dark for
 * RENDER_BLINK_OFF_MS, over and over, counted from the moment something
 * last happened at it (a key, output): so it is always shown while
 * something is going on. Given the milliseconds since that moment:
 * whether it is dark now, and how long until it changes. */
#define RENDER_BLINK_ON_MS 600
#define RENDER_BLINK_OFF_MS 300
bool render_blink_dark(uint64_t ms);
int render_blink_wait(uint64_t ms);

/* The scrollbar's thumb: pixel rows *y up to *y + *h of the buffer, the
 * strip being as tall as the buffer. Its height is to the strip's as the
 * rows of the window are to all lines, kept ones and the grid's, but no
 * less than a size that can be seen and taken hold of; its place is the
 * view's place among them, at the very bottom when the view is not
 * scrolled back. With no kept lines it fills the strip. */
void render_scrollbar(const Renderer *r, const Screen *s, int *y, int *h);
/* How many lines the view is scrolled back when the thumb's top is at
 * pixel row y, or as near to it as the thumb can go. */
int render_scrollbar_view(const Renderer *r, const Screen *s, int y);

#endif

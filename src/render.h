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

/* The tab bar: a strip one cell high across the top of the buffer, above
 * the grid and the scrollbar, there only while it is switched on. The tabs
 * share its width equally. The tab in front has the colours of the screen
 * below it; the others are RENDER_TAB_BG with their names in RENDER_TAB_FG,
 * and a line of RENDER_TAB_EDGE one font pixel wide ends each tab but the
 * last. The line has the screen's background colour: it parts two tabs
 * that are not in front, and beside the one in front it is not seen. */
#define RENDER_MAX_TABS 32
#define RENDER_TAB_BG 0x00303030u
#define RENDER_TAB_FG 0x00909090u
#define RENDER_TAB_EDGE RENDER_DEFAULT_BG

/* Draws Screens into a plain pixel buffer. Nothing here touches the window
 * system, so the same pixels can go to the window or into a picture file. */
typedef struct {
    int scale;          /* each font pixel covers scale x scale buffer pixels */
    int cell_w, cell_h;
    int pad;            /* empty border around a grid */
    int bar_w;          /* width of the scrollbar strip right of that */
    int top;            /* height of the tab bar above both; 0 while there is none */
    uint32_t *tab_px;   /* scratch for drawing the tab bar, top * width */
    int width, height;
    uint32_t *pixels;   /* width * height, 0x00RRGGBB, top row first */
    /* A cursor that blinks is in its dark half and is not to be drawn.
     * Whoever knows the time sets this (see render_blink_dark). */
    bool cursor_dark;
    unsigned epoch;     /* counts what makes every view draw itself anew */
} Renderer;

/* A view is the part of the buffer one screen is drawn in: its grid with
 * its own scrollbar on the right. The views that are shown together lie
 * side by side below the tab bar and share the buffer's width equally; a
 * view is the index-th of count, from 0 at the left. One view alone has the
 * whole width.
 *
 * Of the views shown together one is focused: the one the keyboard goes
 * to. The others show it by a cursor that is a hollow box, whatever its
 * shape, and does not blink, and by a scrollbar thumb in
 * RENDER_SCROLLBAR_THUMB_FAR. */
#define RENDER_SCROLLBAR_THUMB_FAR 0x00484848u
typedef struct {
    int index, count;
    bool focused;
    /* What was last drawn, to draw only what has changed since. */
    unsigned epoch;     /* the renderer's when it was; 0 for never */
    int cursor_x, cursor_y; /* the cell the cursor is drawn in */
    CursorShape cursor_shape; /* and as what */
    bool cursor_hollow;
    int thumb_y, thumb_h;   /* where the scrollbar's thumb is drawn */
    bool thumb_far;
} RenderView;

void render_init(Renderer *r, int scale);
void render_free(Renderer *r);

/* A view that has the whole width and the focus, and has not been drawn. */
void render_view_init(RenderView *v);
/* Makes it the index-th of count views side by side. */
void render_view_place(RenderView *v, int index, int count);
/* The pixel columns *x0 up to *x1 that view i of count takes up, and the
 * view that pixel column x is on; left of the buffer is the first view,
 * right of it the last. */
void render_view_span(const Renderer *r, int count, int i, int *x0, int *x1);
int render_view_at(const Renderer *r, int count, int x);
/* Makes every view draw all of itself the next time it is drawn: another
 * screen is to be shown where one was. */
void render_invalidate(Renderer *r);

/* Sets the buffer size in pixels. Returns true if the buffer was replaced. */
bool render_set_size(Renderer *r, int width, int height);

/* Switches the tab bar on or off. The grids and the scrollbars move down by
 * its height, or back up, so the same buffer holds a row less or more.
 * Returns true if that changed anything. */
bool render_set_tab_bar(Renderer *r, bool shown);

/* Draws the tab bar: count tabs with these names (UTF-8; a name is cut
 * where its tab ends), the one numbered active, from 0, in front. Does
 * nothing while the bar is switched off. Returns true if any pixel of the
 * bar changed: its rows are 0 up to r->top. */
bool render_tabs(Renderer *r, const char *const *names, int count, int active);
/* The pixel columns *x0 up to *x1 that tab i of count takes up, and the tab
 * that pixel column x is on; left of the bar is the first tab, right of it
 * the last. */
void render_tab_span(const Renderer *r, int count, int i, int *x0, int *x1);
int render_tab_at(const Renderer *r, int count, int x);

/* Buffer size that shows exactly cols x rows cells in one view, with the
 * scrollbar beside them and the tab bar, if it is on, above them; and the
 * reverse. For views side by side, width is that of one view. */
void render_pixels_for_grid(const Renderer *r, int cols, int rows, int *width, int *height);
void render_grid_for_pixels(const Renderer *r, int width, int height, int *cols, int *rows);

/* Brings a view's part of the buffer up to date with the screen's view
 * (the grid, or older lines when it is scrolled back), redrawing only rows
 * that changed. The cursor is drawn where its line is in view, in the shape
 * the screen says (not at all while cursor_dark is set and it blinks; a
 * hollow box if the view is not focused), and selected cells with their two
 * colours swapped. Returns false if nothing was drawn; otherwise *y0..*y1
 * is the band of pixel rows that changed, which when all of the view was
 * drawn is everything below the tab bar. */
bool render_draw(Renderer *r, RenderView *v, Screen *s, int *y0, int *y1);

/* A cursor that blinks is shown for RENDER_BLINK_ON_MS and then dark for
 * RENDER_BLINK_OFF_MS, over and over, counted from the moment something
 * last happened at it (a key, output): so it is always shown while
 * something is going on. Given the milliseconds since that moment:
 * whether it is dark now, and how long until it changes. */
#define RENDER_BLINK_ON_MS 600
#define RENDER_BLINK_OFF_MS 300
bool render_blink_dark(uint64_t ms);
int render_blink_wait(uint64_t ms);

/* A scrollbar's thumb: pixel rows *y up to *y + *h of the buffer, the
 * strip being as tall as the buffer less the tab bar. Its height is to the strip's as the
 * rows of the window are to all lines, kept ones and the grid's, but no
 * less than a size that can be seen and taken hold of; its place is the
 * view's place among them, at the very bottom when the view is not
 * scrolled back. With no kept lines it fills the strip. */
void render_scrollbar(const Renderer *r, const Screen *s, int *y, int *h);
/* How many lines the view is scrolled back when the thumb's top is at
 * pixel row y, or as near to it as the thumb can go. */
int render_scrollbar_view(const Renderer *r, const Screen *s, int y);

#endif

#ifndef MINITERM_SCREEN_H
#define MINITERM_SCREEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* The screen model: a grid of character cells and a cursor. It knows nothing
 * about escape codes, windows or pixels. */

#define SCREEN_TAB_WIDTH 8

/* A colour: the terminal's default, one of the 256 of the palette, or
 * red, green and blue given directly. Which colour the default and each
 * palette entry is, is the renderer's business. */
typedef uint32_t Color;
#define COLOR_DEFAULT 0u
#define COLOR_INDEXED(n) (0x01000000u | (uint32_t)(n))
#define COLOR_RGB(r, g, b) \
    (0x02000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
#define COLOR_IS_INDEXED(c) ((c) >> 24 == 1)
#define COLOR_IS_RGB(c) ((c) >> 24 == 2)
#define COLOR_VALUE(c) ((c) & 0x00ffffffu) /* the index, or 0xRRGGBB */

enum {
    ATTR_BOLD = 1,
    ATTR_DIM = 2,
    ATTR_ITALIC = 4,
    ATTR_UNDERLINE = 8,
    ATTR_REVERSE = 16
};

/* How a character looks. */
typedef struct {
    Color fg, bg;
    uint8_t attrs; /* ATTR_ bits */
} Style;

typedef struct {
    uint32_t ch; /* Unicode code point; a blank cell holds ' ' */
    Style style;
} Cell;

typedef struct {
    Cell *cells;
    /* The text ran off the right edge and continues on the next line; there
     * is no newline between them. Cleared again when the end of the line is
     * erased or the cursor backs up onto it from the line below. */
    bool wrapped;
    bool dirty; /* changed since it was last drawn */
} Line;

typedef struct {
    int cols, rows;
    Line *lines; /* rows entries, top first */
    int cx, cy;  /* cursor column and row, zero-based */
    /* A character was written in the last column: the cursor stays there and
     * the next printed character goes to the start of the next line. */
    bool wrap_pending;
    /* The style characters are written in from now on. Erased cells and
     * the blank lines that scrolling brings in take its background colour
     * and nothing else of it. */
    Style pen;
    /* The scroll region: the first and last row that move when the screen
     * scrolls, zero-based. The whole screen unless a program narrows it. */
    int top, bottom;
    /* Where the cursor was when it was last saved; the top left corner
     * before anything was. */
    int saved_cx, saved_cy;
    bool saved_wrap_pending;
    Style saved_pen;
} Screen;

void screen_init(Screen *s, int cols, int rows);
void screen_free(Screen *s);

/* Keeps the text that still fits. When rows are lost, lines leave from the
 * top only as far as needed to keep the cursor's line on screen. The scroll
 * region becomes the whole screen again. */
void screen_resize(Screen *s, int cols, int rows);

/* Writes a character at the cursor and advances, wrapping at the right edge. */
void screen_put(Screen *s, uint32_t cp);

void screen_carriage_return(Screen *s);
/* Moves down a line in the same column. On the last line of the scroll
 * region the region scrolls up instead; on the last line of the screen
 * below the region nothing happens. */
void screen_linefeed(Screen *s);
/* The opposite: up a line, scrolling the region down from its first line. */
void screen_reverse_linefeed(Screen *s);
/* Moves left one column. From the left edge of a line that the line above
 * wrapped onto, it goes back up to the end of that line, so that text can be
 * rubbed out across a wrap with nothing but backspaces and blanks. */
void screen_backspace(Screen *s);
void screen_tab(Screen *s);

/* Cursor movement that stops at the edges and never scrolls. Moving by a
 * number of rows also stops at the edge of the scroll region, unless the
 * cursor is already past that edge. */
void screen_move_to(Screen *s, int x, int y);
void screen_move_by(Screen *s, int dx, int dy);

/* Remembers the cursor's place and the pen, and goes back to them. */
void screen_save_cursor(Screen *s);
void screen_restore_cursor(Screen *s);

typedef enum {
    ERASE_AFTER,  /* from the cursor to the end, the cursor's cell included */
    ERASE_BEFORE, /* from the start to the cursor, the cursor's cell included */
    ERASE_ALL
} EraseMode;

/* Blanks part of the cursor's line, or of the screen. The cursor stays. */
void screen_erase_line(Screen *s, EraseMode mode);
void screen_erase_display(Screen *s, EraseMode mode);
/* Blanks n cells from the cursor on; nothing moves. */
void screen_erase_chars(Screen *s, int n);

/* Opens a gap of n blanks at the cursor, pushing the rest of the line right
 * and off the edge; or closes one, pulling the rest left. */
void screen_insert_chars(Screen *s, int n);
void screen_delete_chars(Screen *s, int n);

/* Opens n blank lines at the cursor's line, pushing it and the lines below
 * down and off the end of the scroll region; or removes n lines there,
 * pulling the rest up. The cursor goes to the left edge. Nothing happens
 * when the cursor is outside the scroll region. */
void screen_insert_lines(Screen *s, int n);
void screen_delete_lines(Screen *s, int n);

/* Sets the scroll region to rows top..bottom, zero-based, and puts the
 * cursor in the top left corner. A region of less than two lines is refused
 * (false) and changes nothing. */
bool screen_set_scroll_region(Screen *s, int top, int bottom);

/* Moves the lines of the scroll region up or down by n; blank lines come in
 * at the other end. The cursor stays. */
void screen_scroll_up(Screen *s, int n);
void screen_scroll_down(Screen *s, int n);

/* Row y as UTF-8 without trailing blanks. Returns the length; buf needs
 * cols * 4 + 1 bytes. */
size_t screen_row_text(const Screen *s, int y, char *buf);

/* Every row as a line of UTF-8, trailing blanks removed. */
void screen_write_text(const Screen *s, FILE *out);

/* The colours and attributes of every cell, one line for each stretch of
 * cells in a row that look alike:
 *
 *     ROW:FIRST-LAST fg=COLOUR bg=COLOUR ATTRIBUTES "the characters"
 *
 * Rows and columns count from 1. A colour is "default", a palette index
 * from 0 to 255, or #rrggbb. The attributes are bold, dim, italic,
 * underline and reverse, with commas between, or "-" for none. Blank cells
 * in the default style at the end of a row are left out. */
void screen_write_cells(const Screen *s, FILE *out);

/* True if some row contains text; with whole_row the row must equal it. */
bool screen_find(const Screen *s, const char *text, bool whole_row);

#endif

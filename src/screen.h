#ifndef MINITERM_SCREEN_H
#define MINITERM_SCREEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* The screen model: a grid of character cells and a cursor. It knows nothing
 * about escape codes, windows or pixels. */

#define SCREEN_TAB_WIDTH 8

typedef struct {
    uint32_t ch; /* Unicode code point; a blank cell holds ' ' */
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
} Screen;

void screen_init(Screen *s, int cols, int rows);
void screen_free(Screen *s);

/* Keeps the text that still fits. When rows are lost, lines leave from the
 * top only as far as needed to keep the cursor's line on screen. */
void screen_resize(Screen *s, int cols, int rows);

/* Writes a character at the cursor and advances, wrapping at the right edge. */
void screen_put(Screen *s, uint32_t cp);

void screen_carriage_return(Screen *s);
/* Moves down a line in the same column; scrolls up when on the last line. */
void screen_linefeed(Screen *s);
/* Moves left one column. From the left edge of a line that the line above
 * wrapped onto, it goes back up to the end of that line, so that text can be
 * rubbed out across a wrap with nothing but backspaces and blanks. */
void screen_backspace(Screen *s);
void screen_tab(Screen *s);

/* Cursor movement that stops at the edges and never scrolls. */
void screen_move_to(Screen *s, int x, int y);
void screen_move_by(Screen *s, int dx, int dy);

typedef enum {
    ERASE_AFTER,  /* from the cursor to the end, the cursor's cell included */
    ERASE_BEFORE, /* from the start to the cursor, the cursor's cell included */
    ERASE_ALL
} EraseMode;

/* Blanks part of the cursor's line, or of the screen. The cursor stays. */
void screen_erase_line(Screen *s, EraseMode mode);
void screen_erase_display(Screen *s, EraseMode mode);

/* Opens a gap of n blanks at the cursor, pushing the rest of the line right
 * and off the edge; or closes one, pulling the rest left. */
void screen_insert_chars(Screen *s, int n);
void screen_delete_chars(Screen *s, int n);

/* Moves every line up by n; blank lines come in at the bottom. */
void screen_scroll_up(Screen *s, int n);

/* Row y as UTF-8 without trailing blanks. Returns the length; buf needs
 * cols * 4 + 1 bytes. */
size_t screen_row_text(const Screen *s, int y, char *buf);

/* Every row as a line of UTF-8, trailing blanks removed. */
void screen_write_text(const Screen *s, FILE *out);

/* True if some row contains text; with whole_row the row must equal it. */
bool screen_find(const Screen *s, const char *text, bool whole_row);

#endif

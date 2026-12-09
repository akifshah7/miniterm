#ifndef MINITERM_SEARCH_H
#define MINITERM_SEARCH_H

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

/* Searching a Screen's text, the kept lines and the grid: where a text
 * stands, and the search box a person types it into. Like select.c it
 * knows lines and cells and nothing of keys or pixels. */

/* How many characters the box takes; what is typed past that is dropped. */
#define SEARCH_MAX 256

/* The place nearest to `from` where the len characters of text stand: with
 * up, the last one that begins at or before the cell `from`, else the
 * first one that begins after it. *start is the first cell of it and *end
 * the edge after its last cell, as a selection has them; neither is
 * touched when there is none. Looking up from past the last line is
 * looking up from its end; a line that has been dropped is no place to
 * look from, and nothing is found from there.
 *
 * A line that ran over the right edge is read with the rows it ran on
 * into as the one line it is, so the text may begin in one row and end in
 * the next; it never reaches from one line into another. Blanks at the
 * end of a line are not text. Letters match in either case as long as the
 * text has no capital letter in it; with one, they match as written. That
 * goes for A to Z only: other characters match themselves.
 *
 * The text is compared with the characters and not with the cells: a wide
 * character is one character in two cells, and a mark is a character
 * after the one it is on, in no cell of its own. What is found is whole
 * cells, so a letter does not find the same letter with a mark on it, and
 * a mark alone finds nothing. *end is the edge after the second cell of a
 * wide character that the text ends with. */
bool search_find(const Screen *s, const uint32_t *text, int len, Pos from, bool up, Pos *start,
                 Pos *end);

/* A search box and what it has found. */
typedef struct {
    bool open;
    uint32_t text[SEARCH_MAX]; /* what has been typed into it */
    int len;
    /* Where the search looks up from: the hit is the nearest one that
     * begins at or before this cell. The end of the window's last row when
     * the box opens; search_step moves it. */
    Pos origin;
    /* The hit, when the text was found the last time it was looked for.
     * The hit is the screen's selection from then on, which is what shows
     * it, and the screen gives it up like any selection when its text
     * changes. */
    bool found;
    Pos hit_start, hit_end;
} Search;

/* An empty box that looks up from the end of the last row the window
 * shows. Nothing is selected or moved until something is typed. */
void search_open(Search *q, const Screen *s);
/* The box goes; the hit stays selected and the view where it is. */
void search_close(Search *q);

/* Each of the four below looks for the text and, when it is found, selects
 * the hit and moves the view so that the hit is in the window: not at all
 * when it already is, else so that it is in the middle row. When it is
 * not found, the last hit is no longer selected and the view stays. */

/* Typed text, as UTF-8, goes onto the end of what the box holds; control
 * characters and bytes that are not UTF-8 are left out. The hit is the
 * nearest at or above where the search stands, so a hit that still fits
 * the longer text stays. */
void search_type(Search *q, Screen *s, const char *utf8);
/* Takes the last character off again, with the marks on it. */
void search_erase(Search *q, Screen *s);
/* To the next hit further up (older) or further down, and the search
 * stands there from now on. When there is none that way, the hit stays. */
void search_step(Search *q, Screen *s, bool older);
/* The window shows another screen than the one that was searched: looks
 * for the same text on it, up from the end of its last row. */
void search_again(Search *q, Screen *s);

#endif

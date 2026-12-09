#ifndef MINITERM_SELECT_H
#define MINITERM_SELECT_H

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

/* Selecting text with the mouse: what a press, a drag and a release of the
 * button select on a Screen, and the selected text as a string. It is told
 * where the pointer is in lines and cells; pixels are the caller's affair. */

/* Where the pointer is. */
typedef struct {
    int64_t line; /* the numbered line it is on (see Pos in screen.h) */
    int cell;     /* the column of the cell it is in, from 0 */
    int edge;     /* the edge between two cells nearest to it, from 0 to cols */
} SelectPoint;

typedef enum { SELECT_CHARS, SELECT_WORDS, SELECT_LINES } SelectUnit;

/* A selection being made: the button is down. */
typedef struct {
    bool active;
    SelectUnit unit;
    /* What the press itself selected, which stays selected wherever the
     * pointer goes: a word, a line, or for characters nothing yet, both
     * ends being the place of the press. */
    Pos from, to;
} Selector;

/* The button goes down for the clicks-th time in a row. Once selects by
 * characters and selects nothing until the pointer moves; the old
 * selection is given up. Twice selects the word under the pointer, three
 * times the line, a fourth time is once again. */
void select_press(Selector *sel, Screen *s, SelectPoint at, int clicks);
/* The button goes down with Shift held: the selection there is is carried
 * on to the pointer. Its end nearer to the pointer moves there and the
 * other stays, by characters, words or lines as it was made; the pointer
 * can go on from there until the button comes up. With nothing selected
 * this is an ordinary first press. */
void select_extend(Selector *sel, Screen *s, SelectPoint at);
/* The pointer is somewhere else, or the text has moved under it: selects
 * from what the press selected to the character, word or line here. When
 * the line of the press has been dropped from the scrollback since, there
 * is nothing left to select from, and the button is as good as up. */
void select_move(Selector *sel, Screen *s, SelectPoint at);
void select_release(Selector *sel);

/* The selected text as UTF-8, for the caller to free; NULL when nothing is
 * selected. Blanks at the end of a line are left out. A line that ran on
 * into the next at the right edge is joined to it; other lines end with a
 * newline, the last one only when the selection goes past its end. */
char *select_text(const Screen *s);

#endif

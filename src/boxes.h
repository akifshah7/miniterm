#ifndef MINITERM_BOXES_H
#define MINITERM_BOXES_H

#include <stdint.h>

#include "font.h"

/* Box drawing (U+2500 to U+257F) and block elements (U+2580 to U+259F).
 * They are not pictures like the rest of the font: they are drawn by rule,
 * so that a line leaves every cell at the same pixels and what one cell
 * draws to its edge goes on in the next. */
#define BOXES_FIRST 0x2500
#define BOXES_COUNT 160

/* Draws one of them: FONT_H bytes, top row first, bit 7 is the leftmost
 * pixel. cp has to be one of the 160. */
void boxes_draw(uint32_t cp, uint8_t rows[FONT_H]);

#endif

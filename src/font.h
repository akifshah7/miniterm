#ifndef MINITERM_FONT_H
#define MINITERM_FONT_H

#include <stdbool.h>
#include <stdint.h>

/* The built-in fixed-width font: one bitmap per character cell. */
#define FONT_W 8
#define FONT_H 16

/* Decodes the glyph pictures. Returns false if the pictures are malformed. */
bool font_init(void);

bool font_has_glyph(uint32_t cp);

/* True for box drawing and block elements, and for the horizontal lines
 * at other heights that the VT100's graphics set has (U+23BA to U+23BD),
 * whose glyphs reach the edges of the cell and go on in the next one.
 * They have to be drawn as they are: made bold or italic they would no
 * longer meet. */
bool font_fills_cell(uint32_t cp);

/* FONT_H bytes, top row first, bit 7 is the leftmost pixel. Code points the
 * font does not cover get a hollow box. */
const uint8_t *font_glyph(uint32_t cp);

/* True if the font can draw this combining mark on a character: the
 * accents and other marks of the Latin alphabet, from U+0300 on. */
bool font_has_mark(uint32_t cp);

/* The glyph of a character one cell wide with count combining marks on
 * it, in the order they are given: FONT_H bytes as above. A letter and
 * an accent that Latin-1 has as one character get that character's
 * glyph; any other mark is drawn onto the glyph, over, under or through
 * it, and one the font cannot draw leaves the glyph as it is. */
void font_glyph_with_marks(uint32_t cp, const uint32_t *marks, int count, uint8_t glyph[FONT_H]);

/* The glyph of a character that is two cells wide: FONT_H rows of twice
 * FONT_W pixels, bit 15 the leftmost. The font has none of these
 * characters, so it is always the same hollow box, two cells wide. */
const uint16_t *font_wide_glyph(uint32_t cp);

#endif

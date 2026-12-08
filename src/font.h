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

/* FONT_H bytes, top row first, bit 7 is the leftmost pixel. Code points the
 * font does not cover get a hollow box. */
const uint8_t *font_glyph(uint32_t cp);

#endif

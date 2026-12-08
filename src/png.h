#ifndef MINITERM_PNG_H
#define MINITERM_PNG_H

#include <stdbool.h>
#include <stdint.h>

/* Saves 0x00RRGGBB pixels, top row first, as an 8-bit RGB PNG file. */
bool png_write(const char *path, const uint32_t *pixels, int width, int height);

#endif

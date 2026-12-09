#ifndef MINITERM_UTIL_H
#define MINITERM_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Allocation that ends the program instead of returning NULL. */
void *xmalloc(size_t size);
void *xrealloc(void *ptr, size_t size);
char *xstrdup(const char *s);

/* Writes one code point as UTF-8; returns the number of bytes (1-4). */
int utf8_encode(uint32_t cp, char out[4]);

/* The length in bytes of the well-formed UTF-8 character that s begins
 * with, of at most len bytes, and the character in *cp; 0 if it does not
 * begin with one. */
size_t utf8_decode(const unsigned char *s, size_t len, uint32_t *cp);

#endif

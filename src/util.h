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

#endif

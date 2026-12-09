#ifndef MINITERM_WIDTH_H
#define MINITERM_WIDTH_H

#include <stdint.h>

/* How many cells a character takes: 2 for the wide ones (Chinese,
 * Japanese and Korean, fullwidth forms, most emoji), 0 for those that
 * only change their neighbours (combining marks, joiners, variation
 * selectors), 1 for everything else. These are the widths the C library
 * gives a shell that asks how far a character moves the cursor. */
int char_width(uint32_t cp);

#endif

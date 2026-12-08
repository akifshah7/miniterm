#ifndef MINITERM_TERM_H
#define MINITERM_TERM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "parser.h"
#include "screen.h"

/* One terminal: the shell's output goes in, the screen changes. This is
 * where control characters and escape sequences get their meaning.
 *
 * Acted on so far: BS HT LF VT FF CR, and the control sequences CUU CUD CUF
 * CUB CUP HVP ED EL DCH ICH. Everything else is recognised and skipped. */
typedef struct {
    Screen screen;
    Parser parser;
    /* Complete escape sequences that were skipped because they are not
     * implemented yet. */
    unsigned long skipped_sequences;
} Term;

void term_init(Term *t, int cols, int rows);
void term_free(Term *t);
void term_feed(Term *t, const uint8_t *data, size_t len);
void term_resize(Term *t, int cols, int rows);

/* For output that started a string (a window title, say) and never ended
 * it, which would swallow everything after it for good: see
 * parser_give_up_string. Call when the shell has been silent for a while.
 * Returns true if there was such a string. */
bool term_give_up_string(Term *t);

#endif

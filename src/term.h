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
 * Acted on so far, by the names the standards give them:
 *   control characters  BS HT LF VT FF CR
 *   cursor              CUU CUD CUF CUB CNL CPL CHA HPA HPR VPA VPR CUP HVP
 *   erasing             ED EL ECH
 *   characters, lines   ICH DCH IL DL
 *   scrolling           DECSTBM SU SD IND RI NEL
 *   saved cursor        DECSC DECRC SCOSC SCORC
 *   colours, attributes SGR: 16, 256 and direct colours; bold, dim, italic,
 *                       underline, reverse
 *   repeating           REP
 *   questions           OSC 10 ; ? and OSC 11 ; ? (the default text and
 *                       background colours), answered through the reply
 *                       function
 * Everything else is recognised and skipped. */
typedef struct {
    Screen screen;
    Parser parser;
    /* Complete escape sequences that were skipped because they are not
     * implemented yet. */
    unsigned long skipped_sequences;

    /* The last character printed, for REP, and whether it still is the
     * last thing that happened: a control character or any other sequence
     * in between leaves nothing to repeat. */
    uint32_t last_printed;
    bool can_repeat;

    /* Where answers to the program's questions go: back to the program, as
     * if typed. Nothing is answered while this is not set. */
    void (*reply)(void *ctx, const char *data, size_t len);
    void *reply_ctx;
    /* The colours of a cell that names none, as 0x00RRGGBB, for programs
     * that ask. The renderer is the one that knows. */
    uint32_t default_fg, default_bg;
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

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
 *   erasing             ED (with 3: the scrollback) EL ECH
 *   characters, lines   ICH DCH IL DL
 *   scrolling           DECSTBM SU SD IND RI NEL
 *   saved cursor        DECSC DECRC SCOSC SCORC
 *   reset               RIS
 *   the other screen    DECSET and DECRST 1049, 1047, 47 (see `alt` below)
 *                       and 1048, which only saves the cursor
 *   colours, attributes SGR: 16, 256 and direct colours; bold, dim, italic,
 *                       underline, reverse
 *   repeating           REP
 *   questions           OSC 10 ; ? and OSC 11 ; ? (the default text and
 *                       background colours), answered through the reply
 *                       function
 *   modes               the cursor shown or hidden (DECTCEM, 25);
 *                       bracketed paste (2004) and application cursor
 *                       keys (DECCKM, 1), which only set bracketed_paste
 *                       and app_cursor_keys for whoever pastes and types;
 *                       the keypad modes DECKPAM and DECKPNM, which are
 *                       taken and change nothing (see input.h)
 * Everything else is recognised and skipped. */
typedef struct {
    /* The screen in use: the one programs write to and the window shows. */
    Screen screen;
    /* A terminal has two screens. The shell lives on the first, which has
     * the scrollback. A program that fills the window (an editor, a
     * pager) asks for the alternate screen when it starts and for the
     * first again when it ends, and so leaves the shell's screen as it
     * found it. The alternate screen keeps no lines that scroll off it.
     * `other` is the one not in use; `alt` says which that is. */
    Screen other;
    bool alt;
    Parser parser;
    /* Complete escape sequences that were skipped because they are not
     * implemented yet. */
    unsigned long skipped_sequences;

    /* The last character printed, for REP, and whether it still is the
     * last thing that happened: a control character or any other sequence
     * in between leaves nothing to repeat. */
    uint32_t last_printed;
    bool can_repeat;

    /* The program has asked for pasted text to be marked as such. */
    bool bracketed_paste;
    /* The program has asked for the arrow keys, Home and End to be sent
     * the other way: ESC O and a letter instead of ESC [ and the letter. */
    bool app_cursor_keys;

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

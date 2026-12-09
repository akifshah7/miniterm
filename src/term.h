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
 *   control characters  BS HT LF VT FF CR SO SI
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
 *   character sets      ESC ( 0 and ESC ( B make G0 the VT100's graphics
 *                       set, with the pieces of a frame for its small
 *                       letters, and ASCII again; ESC ) 0 and ESC ) B
 *                       do that for G1; SO and SI say which of the two
 *                       is in use. Any other set named for G0 or G1 is
 *                       counted as skipped and taken for ASCII
 *   questions           OSC 10 ; ? and OSC 11 ; ? (the default text and
 *                       background colours), DA1 and DA2 (which
 *                       terminal this is; see TERM_DA1 and TERM_DA2),
 *                       and DSR 6 and 5 (where the cursor is, and
 *                       whether the terminal is well), answered through
 *                       the reply function
 *   the cursor's look   DECSCUSR: a block, an underline or a bar, blinking
 *                       or not
 *   modes               the cursor shown or hidden (DECTCEM, 25);
 *                       bracketed paste (2004) and application cursor
 *                       keys (DECCKM, 1), which only set bracketed_paste
 *                       and app_cursor_keys for whoever pastes and types;
 *                       the keypad modes DECKPAM and DECKPNM, which are
 *                       taken and change nothing (see input.h);
 *                       mouse reporting (1000, 1002, 1003) and its SGR
 *                       form (1006), which only set mouse_mode and
 *                       mouse_sgr for whoever has the mouse; the
 *                       wheel as arrow keys on the alternate screen
 *                       (1007), which only sets alt_scroll
 *   the window's title  OSC 0 and OSC 2 set it; ESC [ 22 ; 0 t and
 *                       ESC [ 23 ; 0 t (or 2 for the 0) put it away and
 *                       take it back. Kept in `title` for whoever owns
 *                       the window
 * Everything else is recognised and skipped. */
/* What a program has asked to be told about the mouse. Each of the three
 * modes takes the place of the one before, and switching any of them off
 * switches reporting off, as in xterm. */
typedef enum {
    MOUSE_OFF,
    MOUSE_CLICKS, /* 1000: buttons going down and coming up, and the wheel */
    MOUSE_DRAGS,  /* 1002: also the pointer moving while a button is down */
    MOUSE_MOVES   /* 1003: also the pointer moving with no button down */
} MouseMode;

/* What a program is told when it asks which terminal this is, in the
 * words xterm uses.
 *
 * DA1 (ESC [ c): "a VT100 with the advanced video option", which is what
 * xterm says when it is set up as a VT100, and what most programs take
 * for "an ordinary terminal". An xterm of today, left as it comes, says
 * it is a VT420 and lists a dozen things it can do, of which miniterm
 * has few; so that answer is not copied.
 *
 * DA2 (ESC [ > c): three numbers. The first is the kind of terminal, 0
 * for the VT100 of the first answer. The second is the version; for
 * xterm that is its patch number, and programs compare it with the patch
 * in which xterm learned something. 277 is the one from which vim takes
 * the mouse in the SGR form to be there, the newest thing miniterm has
 * that a program is known to ask this number about. The third is
 * always 0. */
#define TERM_DA1 "\x1b[?1;2c"
#define TERM_DA2 "\x1b[>0;277;0c"

/* The longest title that is kept, in bytes, the 0 at its end included; a
 * longer one is cut at the end of a character. And how many titles can be
 * put away at a time (ten in xterm, from memory). */
#define TERM_TITLE_MAX 1024
#define TERM_TITLE_SAVED 10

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
    /* The program has asked for the mouse, and whether in the SGR form
     * (1006: numbers written out, no limit on the column) or the old one
     * (three bytes). See input_mouse. */
    MouseMode mouse_mode;
    bool mouse_sgr;
    /* On the alternate screen, where there is nothing to scroll back
     * through, the wheel is sent as Up and Down keys to a program that has
     * not asked for the mouse (mode 1007, alternate scroll). On from the
     * start; a program can switch it off. */
    bool alt_scroll;

    /* What the program wants the window to be called (OSC 0 and OSC 2), as
     * UTF-8 that is safe to hand on: bytes that are not UTF-8 have become
     * U+FFFD, and control characters are left out. Empty until a program
     * sets one, and again when it sets an empty one: the window then goes
     * by its own name. It belongs to the terminal, not to either screen,
     * and a full reset leaves it alone. */
    char title[TERM_TITLE_MAX];
    /* Titles a program has put away (ESC [ 22 ; 0 t) to take back later
     * (ESC [ 23 ; 0 t), the last one put away first: an editor does that
     * around its own title. When there are TERM_TITLE_SAVED already, the
     * oldest is forgotten. */
    char saved_titles[TERM_TITLE_SAVED][TERM_TITLE_MAX];
    int saved_title_count;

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

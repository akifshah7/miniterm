#include "term.h"

#include <stdbool.h>

static void on_print(void *ctx, uint32_t cp) {
    Term *t = ctx;
    screen_put(&t->screen, cp);
}

static void on_execute(void *ctx, uint8_t c) {
    Term *t = ctx;
    switch (c) {
    case 0x08: /* BS */
        screen_backspace(&t->screen);
        break;
    case 0x09: /* HT */
        screen_tab(&t->screen);
        break;
    case 0x0A: /* LF */
    case 0x0B: /* VT */
    case 0x0C: /* FF */
        screen_linefeed(&t->screen);
        break;
    case 0x0D: /* CR */
        screen_carriage_return(&t->screen);
        break;
    default: /* BEL and the rest have no effect yet */
        break;
    }
}

/* A count parameter: left out or zero means one. */
static int count(const CsiSeq *seq, int i) {
    int v = i < seq->nparams ? seq->params[i] : -1;
    return v <= 0 ? 1 : v;
}

/* Returns false for a sequence that is not implemented. */
static bool csi(Screen *s, const CsiSeq *seq) {
    if (seq->prefix || seq->nintermediates > 0) {
        return false;
    }
    int n = count(seq, 0);
    int selector = seq->nparams > 0 && seq->params[0] > 0 ? seq->params[0] : 0;
    switch (seq->final) {
    case 'A': /* CUU: cursor up */
        screen_move_by(s, 0, -n);
        return true;
    case 'B': /* CUD: cursor down */
        screen_move_by(s, 0, n);
        return true;
    case 'C': /* CUF: cursor forward */
        screen_move_by(s, n, 0);
        return true;
    case 'D': /* CUB: cursor back */
        screen_move_by(s, -n, 0);
        return true;
    case 'H': /* CUP: cursor to row;column, counted from 1 */
    case 'f': /* HVP: the same */
        screen_move_to(s, count(seq, 1) - 1, n - 1);
        return true;
    case 'J': /* ED: erase in display */
        if (selector == 3) {
            return true; /* erase what has scrolled off: nothing is kept yet */
        }
        if (selector > ERASE_ALL) {
            return false;
        }
        screen_erase_display(s, (EraseMode)selector);
        return true;
    case 'K': /* EL: erase in line */
        if (selector > ERASE_ALL) {
            return false;
        }
        screen_erase_line(s, (EraseMode)selector);
        return true;
    case 'P': /* DCH: delete characters */
        screen_delete_chars(s, n);
        return true;
    case '@': /* ICH: insert blank characters */
        screen_insert_chars(s, n);
        return true;
    default:
        return false;
    }
}

static void on_csi(void *ctx, const CsiSeq *seq) {
    Term *t = ctx;
    if (!csi(&t->screen, seq)) {
        t->skipped_sequences++;
    }
}

static void on_esc(void *ctx, const char *intermediates, int nintermediates, char final) {
    Term *t = ctx;
    (void)intermediates;
    (void)nintermediates;
    (void)final;
    t->skipped_sequences++;
}

static void on_osc(void *ctx, const char *data, size_t len) {
    Term *t = ctx;
    (void)data;
    (void)len;
    t->skipped_sequences++;
}

void term_init(Term *t, int cols, int rows) {
    static const ParserOps ops = {on_print, on_execute, on_csi, on_esc, on_osc};
    screen_init(&t->screen, cols, rows);
    parser_init(&t->parser, &ops, t);
    t->skipped_sequences = 0;
}

void term_free(Term *t) {
    screen_free(&t->screen);
}

void term_feed(Term *t, const uint8_t *data, size_t len) {
    parser_feed(&t->parser, data, len);
}

bool term_give_up_string(Term *t) {
    if (!parser_in_string(&t->parser)) {
        return false;
    }
    parser_give_up_string(&t->parser);
    return true;
}

void term_resize(Term *t, int cols, int rows) {
    screen_resize(&t->screen, cols, rows);
}

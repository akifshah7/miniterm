#include "term.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "util.h"

/* The VT100's special graphics set, from 0x5F to 0x7E: what the
 * underscore, the grave accent, the small letters and the four signs
 * after them stand for while that set is in use. A blank, a diamond, a
 * chequerboard, the names of four control characters (HT, FF, CR, LF), a
 * degree sign, plus-minus and two more names (NL, VT); then the pieces
 * of a frame, which are why programs use it: four corners and a crossing
 * (j to n), a horizontal line at five heights (o to s, q in the middle),
 * four tees and the vertical line (t to x); and at the end less-or-equal,
 * greater-or-equal, pi, not-equal, the pound sign and a dot. */
#define GRAPHICS_FIRST 0x5F
static const uint16_t graphics[] = {
    0x0020, 0x25C6, 0x2592, 0x2409, 0x240C, 0x240D, 0x240A, 0x00B0, /* _ ` a b c d e f */
    0x00B1, 0x2424, 0x240B, 0x2518, 0x2510, 0x250C, 0x2514, 0x253C, /* g h i j k l m n */
    0x23BA, 0x23BB, 0x2500, 0x23BC, 0x23BD, 0x251C, 0x2524, 0x2534, /* o p q r s t u v */
    0x252C, 0x2502, 0x2264, 0x2265, 0x03C0, 0x2260, 0x00A3, 0x00B7, /* w x y z { | } ~ */
};

/* The character a program means by cp, in the character set it has in
 * use. Characters outside the 32 of the graphics set are themselves in
 * either set, those that came as UTF-8 too. */
static uint32_t in_charset(const Charsets *sets, uint32_t cp) {
    if (sets->g[sets->in_use] == CHARSET_GRAPHICS && cp >= GRAPHICS_FIRST &&
        cp < GRAPHICS_FIRST + sizeof graphics / sizeof graphics[0]) {
        return graphics[cp - GRAPHICS_FIRST];
    }
    return cp;
}

static void on_print(void *ctx, uint32_t cp) {
    Term *t = ctx;
    cp = in_charset(&t->screen.charsets, cp);
    /* A character that took no cell is as if it had not come. */
    if (screen_put(&t->screen, cp) > 0) {
        t->last_printed = cp;
        t->can_repeat = true;
    }
}

static void on_execute(void *ctx, uint8_t c) {
    Term *t = ctx;
    t->can_repeat = false;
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
    case 0x0E: /* SO: read what follows in G1 */
        t->screen.charsets.in_use = 1;
        break;
    case 0x0F: /* SI: in G0 again */
        t->screen.charsets.in_use = 0;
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

/* True if parameter i is joined to the one before it by a colon. */
static bool joined(const CsiSeq *seq, int i) {
    return i < seq->nparams && (seq->subparams >> i & 1);
}

static int value(const CsiSeq *seq, int i) {
    return i < seq->nparams && seq->params[i] > 0 ? seq->params[i] : 0;
}

/* The colour that follows a 38 or 48 at parameter i, in *color if it is one
 * we know, complete, and its numbers are in range; otherwise *color is left
 * alone. Returns the number of parameters the whole thing takes, the 38 or
 * 48 included.
 *
 *   38;5;N        38;2;R;G;B           as xterm and most programs send it
 *   38:5:N        38:2:R:G:B           with colons, as the standard has it
 *                 38:2:SPACE:R:G:B     and with a colour space, not used
 */
static int extended_color(const CsiSeq *seq, int i, Color *color) {
    int kind = value(seq, i + 1); /* 5: a palette index follows; 2: red, green, blue */
    int numbers = i + 2, used;
    if (joined(seq, i + 1)) {
        used = 2;
        while (joined(seq, i + used)) {
            used++;
        }
        if (kind == 2 && used >= 6) {
            numbers++;
        }
    } else if (kind == 5) {
        used = 3;
    } else if (kind == 2) {
        used = 5;
    } else {
        return 1; /* not a colour: whatever follows is read on its own */
    }
    int needed = numbers - i + (kind == 5 ? 1 : 3);
    if (used > seq->nparams - i) {
        used = seq->nparams - i;
    }
    if (kind == 5 && needed <= used && value(seq, numbers) <= 255) {
        *color = COLOR_INDEXED(value(seq, numbers));
    } else if (kind == 2 && needed <= used && value(seq, numbers) <= 255 &&
               value(seq, numbers + 1) <= 255 && value(seq, numbers + 2) <= 255) {
        *color = COLOR_RGB(value(seq, numbers), value(seq, numbers + 1), value(seq, numbers + 2));
    }
    return used;
}

/* SGR: the colours and attributes characters are written in from now on.
 * Numbers that mean nothing here are passed over. */
static void sgr(Style *pen, const CsiSeq *seq) {
    if (seq->nparams == 0) {
        *pen = (Style){COLOR_DEFAULT, COLOR_DEFAULT, 0};
    }
    for (int i = 0; i < seq->nparams;) {
        int p = value(seq, i);
        if (p == 38 || p == 48) {
            i += extended_color(seq, i, p == 38 ? &pen->fg : &pen->bg);
            continue;
        }
        /* Other numbers with colons after them: 4:0 is underline off and
         * 4:1 to 4:5 are kinds of underline; the rest means nothing. */
        int next = i + 1;
        if (joined(seq, next)) {
            int kind = value(seq, next);
            while (joined(seq, next)) {
                next++;
            }
            if (p != 4) {
                i = next;
                continue;
            }
            p = kind == 0 ? 24 : 4;
        }
        i = next;
        if (p == 0) {
            *pen = (Style){COLOR_DEFAULT, COLOR_DEFAULT, 0};
        } else if (p == 1) {
            pen->attrs |= ATTR_BOLD;
        } else if (p == 2) {
            pen->attrs |= ATTR_DIM;
        } else if (p == 3) {
            pen->attrs |= ATTR_ITALIC;
        } else if (p == 4 || p == 21) { /* 21 is a double underline */
            pen->attrs |= ATTR_UNDERLINE;
        } else if (p == 7) {
            pen->attrs |= ATTR_REVERSE;
        } else if (p == 22) {
            pen->attrs &= (uint8_t)~(ATTR_BOLD | ATTR_DIM);
        } else if (p == 23) {
            pen->attrs &= (uint8_t)~ATTR_ITALIC;
        } else if (p == 24) {
            pen->attrs &= (uint8_t)~ATTR_UNDERLINE;
        } else if (p == 27) {
            pen->attrs &= (uint8_t)~ATTR_REVERSE;
        } else if (p >= 30 && p <= 37) {
            pen->fg = COLOR_INDEXED(p - 30);
        } else if (p == 39) {
            pen->fg = COLOR_DEFAULT;
        } else if (p >= 40 && p <= 47) {
            pen->bg = COLOR_INDEXED(p - 40);
        } else if (p == 49) {
            pen->bg = COLOR_DEFAULT;
        } else if (p >= 90 && p <= 97) {
            pen->fg = COLOR_INDEXED(p - 90 + 8);
        } else if (p >= 100 && p <= 107) {
            pen->bg = COLOR_INDEXED(p - 100 + 8);
        }
    }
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
    case 'e': /* VPR: the same */
        screen_move_by(s, 0, n);
        return true;
    case 'C': /* CUF: cursor forward */
    case 'a': /* HPR: the same */
        screen_move_by(s, n, 0);
        return true;
    case 'D': /* CUB: cursor back */
        screen_move_by(s, -n, 0);
        return true;
    case 'E': /* CNL: to the start of the line n lines down */
        screen_move_by(s, 0, n);
        screen_carriage_return(s);
        return true;
    case 'F': /* CPL: to the start of the line n lines up */
        screen_move_by(s, 0, -n);
        screen_carriage_return(s);
        return true;
    case 'G': /* CHA: cursor to column n of its line */
    case '`': /* HPA: the same */
        screen_move_to_column(s, n - 1);
        return true;
    case 'd': /* VPA: cursor to row n in its column */
        screen_move_to(s, s->cx, n - 1);
        return true;
    case 'H': /* CUP: cursor to row;column, counted from 1 */
    case 'f': /* HVP: the same */
        screen_move_to(s, count(seq, 1) - 1, n - 1);
        return true;
    case 'J': /* ED: erase in display */
        if (selector == 3) { /* erase what has scrolled off (from xterm) */
            screen_clear_scrollback(s);
            return true;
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
    case 'X': /* ECH: erase characters */
        screen_erase_chars(s, n);
        return true;
    case 'P': /* DCH: delete characters */
        screen_delete_chars(s, n);
        return true;
    case '@': /* ICH: insert blank characters */
        screen_insert_chars(s, n);
        return true;
    case 'm': /* SGR: colours and attributes */
        sgr(&s->pen, seq);
        return true;
    case 'L': /* IL: insert blank lines */
        screen_insert_lines(s, n);
        return true;
    case 'M': /* DL: delete lines */
        screen_delete_lines(s, n);
        return true;
    case 'S': /* SU: scroll up */
        screen_scroll_up(s, n);
        return true;
    case 'T': /* SD: scroll down; with more parameters it is something else */
        if (seq->nparams > 1) {
            return false;
        }
        screen_scroll_down(s, n);
        return true;
    case 'r': { /* DECSTBM: scroll region from row top to row bottom */
        int bottom = seq->nparams > 1 && seq->params[1] > 0 ? seq->params[1] : s->rows;
        screen_set_scroll_region(s, n - 1, bottom - 1);
        return true;
    }
    case 's': /* SCOSC: save cursor; with parameters it is something else */
        if (seq->nparams > 0) {
            return false;
        }
        screen_save_cursor(s);
        return true;
    case 'u': /* SCORC: restore cursor */
        if (seq->nparams > 0) {
            return false;
        }
        screen_restore_cursor(s);
        return true;
    default:
        return false;
    }
}

/* Changes to the alternate screen or back to the first. Nothing happens
 * when that is the one in use. */
static void use_screen(Term *t, bool alt) {
    if (t->alt == alt) {
        return;
    }
    Screen put_aside = t->screen;
    t->screen = t->other;
    t->other = put_aside;
    t->alt = alt;
    screen_hand_over(&t->screen, &t->other);
}

/* DECSET and DECRST: one mode on or off. Returns false for a mode that is
 * not implemented.
 *
 * Three numbers change screens, as in xterm. 1049 is the one programs
 * send, because it leaves nothing to chance: on the way in the cursor is
 * saved and the alternate screen is blank, on the way out the cursor is
 * back where it was. 47 only changes screens. 1047 does too, and blanks
 * the alternate screen on leaving it. */
static bool set_mode(Term *t, int mode, bool on) {
    switch (mode) {
    case 1: /* DECCKM */
        t->app_cursor_keys = on;
        return true;
    case 25: /* DECTCEM */
        t->screen.cursor_hidden = !on;
        return true;
    case 47:
        use_screen(t, on);
        return true;
    case 1047:
        if (!on && t->alt) {
            screen_erase_display(&t->screen, ERASE_ALL);
        }
        use_screen(t, on);
        return true;
    case 1048:
        if (on) {
            screen_save_cursor(&t->screen);
        } else {
            screen_restore_cursor(&t->screen);
        }
        return true;
    case 1049:
        if (on) {
            if (!t->alt) {
                screen_save_cursor(&t->screen);
                use_screen(t, true);
            }
            screen_erase_display(&t->screen, ERASE_ALL);
        } else if (t->alt) {
            /* Only on the way back: a program that says this without
             * having gone there must not move the shell's cursor. */
            use_screen(t, false);
            screen_restore_cursor(&t->screen);
        }
        return true;
    case 1000:
        t->mouse_mode = on ? MOUSE_CLICKS : MOUSE_OFF;
        return true;
    case 1002:
        t->mouse_mode = on ? MOUSE_DRAGS : MOUSE_OFF;
        return true;
    case 1003:
        t->mouse_mode = on ? MOUSE_MOVES : MOUSE_OFF;
        return true;
    case 1006:
        t->mouse_sgr = on;
        return true;
    case 1007:
        t->alt_scroll = on;
        return true;
    case 2004:
        t->bracketed_paste = on;
        return true;
    default:
        return false;
    }
}

/* DECSCUSR, ESC [ n SP q: what the cursor looks like. 1 and 2 are a
 * block, 3 and 4 an underline, 5 and 6 a bar; the odd ones blink. 0, or
 * no number, is the cursor as it is before any program asks: a block that
 * does not blink. Returns false for any other number. */
static bool cursor_style(Screen *s, const CsiSeq *seq) {
    int n = seq->nparams > 0 && seq->params[0] > 0 ? seq->params[0] : 0;
    if (seq->nparams > 1 || n > 6) {
        return false;
    }
    s->cursor_shape = n <= 2 ? CURSOR_BLOCK : n <= 4 ? CURSOR_UNDERLINE : CURSOR_BAR;
    s->cursor_blinks = n == 1 || n == 3 || n == 5;
    return true;
}

/* DA1 and DA2, ESC [ c and ESC [ > c: which terminal is this? Asked with
 * no number or with 0; with any other number it is not the question.
 * Returns false when it is not, or is the third of the kind (ESC [ = c),
 * which is not answered. */
static bool device_attributes(Term *t, const CsiSeq *seq) {
    bool asked = seq->nparams == 0 || (seq->nparams == 1 && seq->params[0] <= 0);
    if (!asked || (seq->prefix && seq->prefix != '>')) {
        return false;
    }
    if (t->reply) {
        const char *answer = seq->prefix == '>' ? TERM_DA2 : TERM_DA1;
        t->reply(t->reply_ctx, answer, strlen(answer));
    }
    return true;
}

/* DSR, ESC [ n n: a report on the terminal's state. 6 asks where the
 * cursor is, and the answer (CPR) is ESC [ row ; column R, both counted
 * from 1; after a character in the last column the cursor is still in
 * that column. 5 asks whether the terminal is well, and ESC [ 0 n says
 * that it is. Returns false for anything else. */
static bool status_report(Term *t, const CsiSeq *seq) {
    if (seq->prefix || seq->nparams != 1 || (seq->params[0] != 5 && seq->params[0] != 6)) {
        return false;
    }
    if (t->reply) {
        char answer[40] = "\x1b[0n";
        if (seq->params[0] == 6) {
            snprintf(answer, sizeof answer, "\x1b[%d;%dR", t->screen.cy + 1, t->screen.cx + 1);
        }
        t->reply(t->reply_ctx, answer, strlen(answer));
    }
    return true;
}

/* The title a program sent, made fit to hand to the window system, which
 * expects UTF-8 and nothing else: a byte that is not part of a well-formed
 * character becomes U+FFFD, as it does on the screen, and DEL and the
 * control characters above it are left out (those below 0x20 never get
 * this far). What does not fit is cut off at the end of a character. */
static void set_title(Term *t, const char *text, size_t len) {
    const unsigned char *in = (const unsigned char *)text;
    size_t out = 0;
    for (size_t i = 0; i < len;) {
        uint32_t cp;
        size_t n = utf8_decode(in + i, len - i, &cp);
        const char *bytes = text + i;
        i += n ? n : 1;
        if (n == 0) {
            bytes = "\xEF\xBF\xBD";
            n = 3;
        } else if (cp == 0x7F || (cp >= 0x80 && cp <= 0x9F)) {
            continue;
        }
        if (out + n >= sizeof t->title) {
            break;
        }
        memcpy(t->title + out, bytes, n);
        out += n;
    }
    t->title[out] = '\0';
}

/* OSC 0 ; text and OSC 2 ; text name the window. 0 is "the icon's name and
 * the title", and there is no icon here to name; 1, the icon's name alone,
 * is therefore not acted on. */
static bool title_string(Term *t, const char *data, size_t len) {
    if (len < 2 || (data[0] != '0' && data[0] != '2') || data[1] != ';') {
        return false;
    }
    set_title(t, data + 2, len - 2);
    return true;
}

/* ESC [ 22 ; n t puts the title away and ESC [ 23 ; n t takes back the one
 * put away last, where n is 0 (the icon's name and the title), 2 (the
 * title) or left out. vim sends a third number, which xterm takes for a
 * place in its store; it is passed over. Taking back when nothing was put
 * away changes nothing. Returns false for everything else that ends in t:
 * xterm's other window operations and n = 1, the icon's name alone. */
static bool title_stack(Term *t, const CsiSeq *seq) {
    int op = value(seq, 0), which = value(seq, 1);
    if (seq->prefix || (op != 22 && op != 23) || (which != 0 && which != 2) || seq->subparams) {
        return false;
    }
    if (op == 22) {
        if (t->saved_title_count == TERM_TITLE_SAVED) {
            memmove(t->saved_titles[0], t->saved_titles[1],
                    sizeof t->saved_titles - sizeof t->saved_titles[0]);
            t->saved_title_count--;
        }
        strcpy(t->saved_titles[t->saved_title_count++], t->title);
    } else if (t->saved_title_count > 0) {
        strcpy(t->title, t->saved_titles[--t->saved_title_count]);
    }
    return true;
}

static void on_csi(void *ctx, const CsiSeq *seq) {
    Term *t = ctx;
    if (seq->final == 'b' && !seq->prefix && seq->nintermediates == 0) {
        /* REP: the character just printed, n more times, as if it had been
         * sent that often. It can be repeated again after that. */
        for (int n = t->can_repeat ? count(seq, 0) : 0; n > 0; n--) {
            screen_put(&t->screen, t->last_printed);
        }
        return;
    }
    t->can_repeat = false;
    if (seq->prefix == '?' && seq->nintermediates == 0 && (seq->final == 'h' || seq->final == 'l')) {
        /* DECSET and DECRST: modes on and off, several at once if need be. */
        bool all_known = seq->nparams > 0;
        for (int i = 0; i < seq->nparams; i++) {
            if (!set_mode(t, seq->params[i], seq->final == 'h')) {
                all_known = false;
            }
        }
        t->skipped_sequences += all_known ? 0 : 1;
        return;
    }
    if (seq->final == 'n' && seq->nintermediates == 0) {
        t->skipped_sequences += status_report(t, seq) ? 0 : 1;
        return;
    }
    if (seq->final == 'c' && seq->nintermediates == 0) {
        t->skipped_sequences += device_attributes(t, seq) ? 0 : 1;
        return;
    }
    if (seq->final == 'q' && !seq->prefix && seq->nintermediates == 1 &&
        seq->intermediates[0] == ' ') {
        t->skipped_sequences += cursor_style(&t->screen, seq) ? 0 : 1;
        return;
    }
    if (seq->final == 't' && seq->nintermediates == 0) {
        t->skipped_sequences += title_stack(t, seq) ? 0 : 1;
        return;
    }
    if (!csi(&t->screen, seq)) {
        t->skipped_sequences++;
    }
}

/* ESC ( and ESC ) with a final character name the set that G0 and G1
 * are from now on: 0 the graphics set, B ASCII. Returns false for any
 * other set, none of which is here. Such a set is taken for ASCII all the
 * same, which the sets of other countries are but for a few signs: a
 * program that leaves the graphics set that way must not have its text
 * shown as pieces of frames. */
static bool designate(Screen *s, char which, char final) {
    s->charsets.g[which == ')'] = final == '0' ? CHARSET_GRAPHICS : CHARSET_ASCII;
    return final == '0' || final == 'B';
}

/* Returns false for a sequence that is not implemented. */
static bool esc(Screen *s, const char *intermediates, int nintermediates, char final) {
    if (nintermediates == 1 && (intermediates[0] == '(' || intermediates[0] == ')')) {
        return designate(s, intermediates[0], final);
    }
    if (nintermediates > 0) {
        return false;
    }
    switch (final) {
    case '7': /* DECSC: save cursor */
        screen_save_cursor(s);
        return true;
    case '8': /* DECRC: restore cursor */
        screen_restore_cursor(s);
        return true;
    case 'D': /* IND: down a line, scrolling at the end of the region */
        screen_linefeed(s);
        return true;
    case 'M': /* RI: up a line, scrolling at the start of the region */
        screen_reverse_linefeed(s);
        return true;
    case 'E': /* NEL: to the start of the next line */
        screen_carriage_return(s);
        screen_linefeed(s);
        return true;
    case '=': /* DECKPAM: application keypad */
    case '>': /* DECKPNM: numeric keypad */
        /* Taken, and nothing changes: see input.h for why the keypad
         * sends the same in both. */
        return true;
    default:
        return false;
    }
}

static void on_esc(void *ctx, const char *intermediates, int nintermediates, char final) {
    Term *t = ctx;
    t->can_repeat = false;
    if (nintermediates == 0 && final == 'c') {
        /* RIS: the way out when a binary file or line noise has left the
         * terminal in a state that clearing the screen does not undo, or
         * a program died on the alternate screen. */
        use_screen(t, false);
        screen_reset(&t->screen);
        screen_reset(&t->other);
        t->last_printed = 0;
        t->bracketed_paste = false;
        t->app_cursor_keys = false;
        t->mouse_mode = MOUSE_OFF;
        t->mouse_sgr = false;
        t->alt_scroll = true;
        return;
    }
    if (!esc(&t->screen, intermediates, nintermediates, final)) {
        t->skipped_sequences++;
    }
}

/* OSC 10 ; ? and OSC 11 ; ? ask for the default text and background
 * colour. The answer is the question with the colour in place of the
 * question mark, as xterm gives it: rgb: and four hex digits for each of
 * red, green and blue. Programs use it to tell a dark background from a
 * light one. */
static bool color_query(Term *t, const char *data, size_t len, bool bel) {
    uint32_t color;
    if (len == 4 && memcmp(data, "10;?", 4) == 0) {
        color = t->default_fg;
    } else if (len == 4 && memcmp(data, "11;?", 4) == 0) {
        color = t->default_bg;
    } else {
        return false;
    }
    if (t->reply) {
        char answer[40];
        unsigned r = color >> 16 & 0xff, g = color >> 8 & 0xff, b = color & 0xff;
        int n = snprintf(answer, sizeof answer, "\x1b]%.2s;rgb:%02x%02x/%02x%02x/%02x%02x%s", data,
                         r, r, g, g, b, b, bel ? "\a" : "\x1b\\");
        t->reply(t->reply_ctx, answer, (size_t)n);
    }
    return true;
}

static void on_osc(void *ctx, const char *data, size_t len, bool bel) {
    Term *t = ctx;
    t->can_repeat = false;
    if (!color_query(t, data, len, bel) && !title_string(t, data, len)) {
        t->skipped_sequences++;
    }
}

void term_init(Term *t, int cols, int rows) {
    static const ParserOps ops = {on_print, on_execute, on_csi, on_esc, on_osc};
    screen_init(&t->screen, cols, rows);
    screen_init(&t->other, cols, rows);
    screen_set_scrollback(&t->other, 0);
    t->alt = false;
    parser_init(&t->parser, &ops, t);
    t->skipped_sequences = 0;
    t->last_printed = 0;
    t->can_repeat = false;
    t->bracketed_paste = false;
    t->app_cursor_keys = false;
    t->mouse_mode = MOUSE_OFF;
    t->mouse_sgr = false;
    t->alt_scroll = true;
    t->title[0] = '\0';
    t->saved_title_count = 0;
    t->reply = NULL;
    t->reply_ctx = NULL;
    t->default_fg = 0xffffff;
    t->default_bg = 0x000000;
}

void term_free(Term *t) {
    screen_free(&t->screen);
    screen_free(&t->other);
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
    screen_resize(&t->other, cols, rows);
}

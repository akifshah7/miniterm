#include "parser.h"

#include <string.h>

#define REPLACEMENT 0xFFFD
#define PARAM_MAX 65535

void parser_init(Parser *p, const ParserOps *ops, void *ctx) {
    memset(p, 0, sizeof *p);
    p->ops = *ops;
    p->ctx = ctx;
    p->state = PS_GROUND;
}

static void print(Parser *p, uint32_t cp) {
    if (p->ops.print) {
        p->ops.print(p->ctx, cp);
    }
}

static void execute(Parser *p, uint8_t c) {
    if (p->ops.execute) {
        p->ops.execute(p->ctx, c);
    }
}

static void clear_sequence(Parser *p) {
    memset(&p->seq, 0, sizeof p->seq);
    p->have_param = false;
    p->too_many = false;
}

static void collect(Parser *p, uint8_t c) {
    if (p->seq.nintermediates < PARSER_MAX_INTERMEDIATES) {
        p->seq.intermediates[p->seq.nintermediates++] = (char)c;
    } else {
        p->too_many = true;
    }
}

static void param(Parser *p, uint8_t c) {
    CsiSeq *s = &p->seq;
    if (!p->have_param) {
        p->have_param = true;
        s->nparams = 1;
        s->params[0] = -1;
    }
    if (c == ';' || c == ':') {
        if (s->nparams == PARSER_MAX_PARAMS) {
            p->too_many = true;
            return;
        }
        if (c == ':') {
            s->subparams |= (uint32_t)1 << s->nparams;
        }
        s->params[s->nparams++] = -1;
        return;
    }
    if (p->too_many) {
        return;
    }
    int *v = &s->params[s->nparams - 1];
    *v = (*v < 0 ? 0 : *v) * 10 + (c - '0');
    if (*v > PARAM_MAX) {
        *v = PARAM_MAX;
    }
}

static void csi_dispatch(Parser *p, uint8_t c) {
    p->seq.final = (char)c;
    if (!p->too_many && p->ops.csi) {
        p->ops.csi(p->ctx, &p->seq);
    }
}

static void esc_dispatch(Parser *p, uint8_t c) {
    if (!p->too_many && p->ops.esc) {
        p->ops.esc(p->ctx, p->seq.intermediates, p->seq.nintermediates, (char)c);
    }
}

static void enter_string(Parser *p, ParserState state) {
    p->state = state;
    p->osc_len = 0;
    p->held_len = 0;
    p->held_overflow = false;
}

static void hold(Parser *p, uint8_t c) {
    if (p->held_len < PARSER_MAX_HELD) {
        p->held[p->held_len++] = c;
    } else {
        p->held_overflow = true;
    }
}

static void osc_end(Parser *p, bool bel) {
    if (p->ops.osc) {
        p->ops.osc(p->ctx, p->osc, p->osc_len, bel);
    }
    p->osc_len = 0;
}

/* Bytes of 0x80 and above while in the ground state: UTF-8.
 *
 * A character is one to four bytes, and the first byte says how many. What
 * is not UTF-8 is shown as U+FFFD, the replacement character, by the rule
 * the Unicode standard recommends (chapter 3, "U+FFFD Substitution of
 * Maximal Subparts"): as many bytes as could still be the start of a
 * character make one U+FFFD together, and the byte that cannot follow them
 * is read afresh, as whatever it is. So a character that is cut short costs
 * one U+FFFD and nothing of what comes after it, and a byte that can stand
 * nowhere costs one of its own.
 *
 * utf8_lo and utf8_hi are the values the next byte may have. For most
 * first bytes that is any continuation byte, 0x80 to 0xBF. Four first
 * bytes allow less in the second place, which is what keeps out the
 * encodings that are not allowed: a character written longer than it
 * needs to be (E0 80-9F, F0 80-8F), the surrogates U+D800 to U+DFFF
 * (ED A0-BF) and everything past U+10FFFF (F4 90-BF). C0, C1 and F5 to FF
 * can start nothing. */
static void utf8_byte(Parser *p, uint8_t c) {
    if (p->utf8_need > 0) {
        if (c >= p->utf8_lo && c <= p->utf8_hi) {
            p->utf8_cp = (p->utf8_cp << 6) | (c & 0x3F);
            p->utf8_lo = 0x80;
            p->utf8_hi = 0xBF;
            if (--p->utf8_need == 0 && p->utf8_cp >= 0xA0) {
                print(p, p->utf8_cp);
            }
            /* U+0080-U+009F are C1 controls: not printable, not used. */
            return;
        }
        p->utf8_need = 0;
        print(p, REPLACEMENT);
    }
    p->utf8_lo = 0x80;
    p->utf8_hi = 0xBF;
    if (c >= 0xC2 && c <= 0xDF) {
        p->utf8_cp = c & 0x1F;
        p->utf8_need = 1;
    } else if (c >= 0xE0 && c <= 0xEF) {
        p->utf8_cp = c & 0x0F;
        p->utf8_need = 2;
        if (c == 0xE0) {
            p->utf8_lo = 0xA0;
        } else if (c == 0xED) {
            p->utf8_hi = 0x9F;
        }
    } else if (c >= 0xF0 && c <= 0xF4) {
        p->utf8_cp = c & 0x07;
        p->utf8_need = 3;
        if (c == 0xF0) {
            p->utf8_lo = 0x90;
        } else if (c == 0xF4) {
            p->utf8_hi = 0x8F;
        }
    } else {
        print(p, REPLACEMENT);
    }
}

static void feed_byte(Parser *p, uint8_t c) {
    if (p->utf8_need > 0 && c < 0x80) {
        p->utf8_need = 0;
        print(p, REPLACEMENT);
    }

    /* These act the same in every state. */
    if (c == 0x1B) {
        if (p->state == PS_OSC_STRING) {
            osc_end(p, false); /* this ESC should be the start of ST */
        }
        clear_sequence(p);
        p->state = PS_ESCAPE;
        return;
    }
    if (c == 0x18 || c == 0x1A) {
        p->osc_len = 0;
        p->state = PS_GROUND;
        return;
    }

    switch (p->state) {
    case PS_GROUND:
        if (c < 0x20) {
            execute(p, c);
        } else if (c < 0x7F) {
            print(p, c);
        } else if (c >= 0x80) {
            utf8_byte(p, c);
        }
        return;

    case PS_OSC_STRING:
        if (c == 0x07) {
            osc_end(p, true);
            p->state = PS_GROUND;
            return;
        }
        hold(p, c);
        if (c >= 0x20 && p->osc_len < PARSER_MAX_OSC) {
            p->osc[p->osc_len++] = (char)c;
        }
        return;

    case PS_IGNORE_STRING:
        hold(p, c);
        return;

    default:
        break;
    }

    /* Inside ESC and CSI sequences control characters still take effect, and
     * DEL and 8-bit bytes are dropped. */
    if (c < 0x20) {
        execute(p, c);
        return;
    }
    if (c >= 0x7F) {
        return;
    }

    switch (p->state) {
    case PS_ESCAPE:
        if (c < 0x30) {
            collect(p, c);
            p->state = PS_ESCAPE_INTERMEDIATE;
        } else if (c == '[') {
            p->state = PS_CSI_ENTRY;
        } else if (c == ']') {
            enter_string(p, PS_OSC_STRING);
        } else if (c == 'P' || c == 'X' || c == '^' || c == '_') {
            enter_string(p, PS_IGNORE_STRING);
        } else if (c == '\\') {
            p->state = PS_GROUND; /* ST: the end of a string, already handled */
        } else {
            esc_dispatch(p, c);
            p->state = PS_GROUND;
        }
        return;

    case PS_ESCAPE_INTERMEDIATE:
        if (c < 0x30) {
            collect(p, c);
        } else {
            esc_dispatch(p, c);
            p->state = PS_GROUND;
        }
        return;

    case PS_CSI_ENTRY:
    case PS_CSI_PARAM:
        if (c < 0x30) {
            collect(p, c);
            p->state = PS_CSI_INTERMEDIATE;
        } else if (c <= ';') {
            param(p, c);
            p->state = PS_CSI_PARAM;
        } else if (c <= '?') {
            if (p->state == PS_CSI_ENTRY) {
                p->seq.prefix = (char)c;
                p->state = PS_CSI_PARAM;
            } else {
                p->state = PS_CSI_IGNORE;
            }
        } else {
            csi_dispatch(p, c);
            p->state = PS_GROUND;
        }
        return;

    case PS_CSI_INTERMEDIATE:
        if (c < 0x30) {
            collect(p, c);
        } else if (c < 0x40) {
            p->state = PS_CSI_IGNORE;
        } else {
            csi_dispatch(p, c);
            p->state = PS_GROUND;
        }
        return;

    case PS_CSI_IGNORE:
        if (c >= 0x40) {
            p->state = PS_GROUND;
        }
        return;

    default:
        return;
    }
}

bool parser_in_string(const Parser *p) {
    return p->state == PS_OSC_STRING || p->state == PS_IGNORE_STRING;
}

void parser_give_up_string(Parser *p) {
    if (!parser_in_string(p)) {
        return;
    }
    uint8_t again[PARSER_MAX_HELD];
    size_t len = p->held_overflow ? 0 : p->held_len;
    memcpy(again, p->held, len);
    p->state = PS_GROUND;
    p->osc_len = 0;
    /* The held bytes cannot start another string: ESC never gets held. */
    for (size_t i = 0; i < len; i++) {
        feed_byte(p, again[i]);
    }
}

void parser_feed(Parser *p, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; i++) {
        feed_byte(p, data[i]);
    }
}

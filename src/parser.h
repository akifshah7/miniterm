#ifndef MINITERM_PARSER_H
#define MINITERM_PARSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Splits the byte stream from the shell into printable characters, control
 * characters and complete escape sequences. It decides where each sequence
 * ends; what a sequence means is up to the callbacks. */

#define PARSER_MAX_PARAMS 32
#define PARSER_MAX_INTERMEDIATES 2
#define PARSER_MAX_OSC 2048
#define PARSER_MAX_HELD 2048

/* A control sequence: ESC [ prefix params intermediates final. */
typedef struct {
    char prefix; /* one of < = > ? when present, else 0 */
    char intermediates[PARSER_MAX_INTERMEDIATES];
    int nintermediates;
    int params[PARSER_MAX_PARAMS]; /* -1 where the value was left out */
    int nparams;
    uint32_t subparams; /* bit i set: params[i] followed a ':' instead of a ';' */
    char final;
} CsiSeq;

typedef struct {
    /* A printable character, already decoded from UTF-8. */
    void (*print)(void *ctx, uint32_t cp);
    /* A C0 control character such as CR, LF, BS or HT. */
    void (*execute)(void *ctx, uint8_t c);
    void (*csi)(void *ctx, const CsiSeq *seq);
    /* ESC intermediates final, for example ESC 7 or ESC ( B. */
    void (*esc)(void *ctx, const char *intermediates, int nintermediates, char final);
    /* The text of an operating system command (ESC ] ... BEL or ST). bel
     * says which of the two ended it: a reply should end the same way. */
    void (*osc)(void *ctx, const char *data, size_t len, bool bel);
} ParserOps;

typedef enum {
    PS_GROUND,
    PS_ESCAPE,
    PS_ESCAPE_INTERMEDIATE,
    PS_CSI_ENTRY,
    PS_CSI_PARAM,
    PS_CSI_INTERMEDIATE,
    PS_CSI_IGNORE,
    PS_OSC_STRING,
    PS_IGNORE_STRING /* DCS, SOS, PM and APC bodies, skipped up to ST */
} ParserState;

typedef struct {
    ParserOps ops;
    void *ctx;
    ParserState state;

    CsiSeq seq;
    bool have_param;      /* a parameter digit or separator has been seen */
    bool too_many;        /* more parameters or intermediates than we keep */

    char osc[PARSER_MAX_OSC];
    size_t osc_len;

    /* Every byte of the string being read (OSC, DCS, SOS, PM or APC), kept
     * in case the string never ends; see parser_give_up_string. */
    uint8_t held[PARSER_MAX_HELD];
    size_t held_len;
    bool held_overflow;   /* the string is longer than what is kept */

    uint32_t utf8_cp;     /* code point being assembled */
    uint32_t utf8_min;    /* smallest code point this length may encode */
    int utf8_need;        /* continuation bytes still expected */
} Parser;

void parser_init(Parser *p, const ParserOps *ops, void *ctx);
void parser_feed(Parser *p, const uint8_t *data, size_t len);

/* True while in the middle of a string that has not been terminated yet.
 * Everything that arrives in this state is swallowed. */
bool parser_in_string(const Parser *p);

/* Stops waiting for the end of an unterminated string. What it swallowed is
 * not a string after all: it is parsed again as ordinary output, so that
 * nothing the user was meant to see stays lost. A string too long to have
 * been kept is dropped instead. */
void parser_give_up_string(Parser *p);

#endif

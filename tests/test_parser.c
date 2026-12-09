#include "parser.h"
#include "test.h"
#include "util.h"

/* The callbacks write what they are given into a log, in a readable form:
 * printed characters as themselves, the rest in brackets. */
static char out[1024];
static size_t out_len;

static void add(const char *s) {
    size_t n = strlen(s);
    if (out_len + n < sizeof out) {
        memcpy(out + out_len, s, n + 1);
        out_len += n;
    }
}

static void on_print(void *ctx, uint32_t cp) {
    (void)ctx;
    char buf[16];
    if (cp < 0x80) {
        buf[0] = (char)cp;
        buf[1] = '\0';
    } else {
        snprintf(buf, sizeof buf, "{U+%04X}", (unsigned)cp);
    }
    add(buf);
}

static void on_execute(void *ctx, uint8_t c) {
    (void)ctx;
    char buf[8];
    snprintf(buf, sizeof buf, "<%02X>", c);
    add(buf);
}

static void on_csi(void *ctx, const CsiSeq *seq) {
    (void)ctx;
    char buf[16];
    add("[CSI");
    if (seq->prefix) {
        snprintf(buf, sizeof buf, " %c", seq->prefix);
        add(buf);
    }
    for (int i = 0; i < seq->nparams; i++) {
        const char *sep = i == 0 ? " " : (seq->subparams & (1u << i)) ? ":" : ";";
        if (seq->params[i] < 0) {
            snprintf(buf, sizeof buf, "%s_", sep);
        } else {
            snprintf(buf, sizeof buf, "%s%d", sep, seq->params[i]);
        }
        add(buf);
    }
    for (int i = 0; i < seq->nintermediates; i++) {
        snprintf(buf, sizeof buf, " '%c'", seq->intermediates[i]);
        add(buf);
    }
    snprintf(buf, sizeof buf, " %c]", seq->final);
    add(buf);
}

static void on_esc(void *ctx, const char *intermediates, int n, char final) {
    (void)ctx;
    char buf[16];
    add("[ESC");
    for (int i = 0; i < n; i++) {
        snprintf(buf, sizeof buf, " '%c'", intermediates[i]);
        add(buf);
    }
    snprintf(buf, sizeof buf, " %c]", final);
    add(buf);
}

static bool osc_ended_by_bel;

static void on_osc(void *ctx, const char *data, size_t len, bool bel) {
    (void)ctx;
    osc_ended_by_bel = bel;
    char buf[64];
    snprintf(buf, sizeof buf, "[OSC %.*s]", (int)len, data);
    add(buf);
}

static const ParserOps ops = {on_print, on_execute, on_csi, on_esc, on_osc};

/* Parses the input in one piece, then again one byte at a time: where the
 * shell's output happens to be cut must make no difference. */
static const char *parse_n(const char *input, size_t len) {
    static char whole[sizeof out];
    Parser p;

    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    parser_feed(&p, (const uint8_t *)input, len);
    memcpy(whole, out, sizeof whole);

    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    for (size_t i = 0; i < len; i++) {
        parser_feed(&p, (const uint8_t *)input + i, 1);
    }
    if (strcmp(whole, out) != 0) {
        return "(result depends on how the input is split)";
    }
    return out;
}

static const char *parse(const char *input) {
    return parse_n(input, strlen(input));
}

static void feed_text(Parser *p, const char *text) {
    parser_feed(p, (const uint8_t *)text, strlen(text));
}

/* A string that never ends swallows what follows, until it is given up. */
static void test_give_up_string(void) {
    Parser p;

    /* A title without its terminator, then a shell prompt. */
    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    feed_text(&p, "a\x1b]2;no end\r\n$ ");
    CHECK_STR(out, "a");
    CHECK(parser_in_string(&p));
    parser_give_up_string(&p);
    CHECK(!parser_in_string(&p));
    CHECK_STR(out, "a2;no end<0D><0A>$ ");
    feed_text(&p, "ls\x1b[m");
    CHECK_STR(out, "a2;no end<0D><0A>$ ls[CSI m]");

    /* The same for the strings whose contents are thrown away. */
    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    feed_text(&p, "\x1bPq#0\x07$ ");
    CHECK(parser_in_string(&p));
    CHECK_STR(out, "");
    parser_give_up_string(&p);
    CHECK_STR(out, "q#0<07>$ ");

    /* Nothing happens outside a string, or to one that ended properly. */
    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    feed_text(&p, "\x1b]0;t\x07x\x1b[3");
    CHECK(!parser_in_string(&p));
    parser_give_up_string(&p);
    feed_text(&p, "1m");
    CHECK_STR(out, "[OSC 0;t]x[CSI 31 m]");

    /* A new string after one was given up starts clean. */
    feed_text(&p, "\x1b_one");
    parser_give_up_string(&p);
    feed_text(&p, "\x1b]two");
    parser_give_up_string(&p);
    CHECK_STR(out, "[OSC 0;t]x[CSI 31 m]onetwo");

    /* A string too long to have been kept is dropped, not shown in part. */
    parser_init(&p, &ops, NULL);
    out_len = 0;
    out[0] = '\0';
    feed_text(&p, "\x1b]52;c;");
    for (int i = 0; i < PARSER_MAX_HELD; i++) {
        feed_text(&p, "A");
    }
    CHECK(parser_in_string(&p));
    parser_give_up_string(&p);
    CHECK(!parser_in_string(&p));
    CHECK_STR(out, "");
    feed_text(&p, "ok");
    CHECK_STR(out, "ok");
}

void test_parser(void) {
    test_give_up_string();

    /* Text and control characters. */
    CHECK_STR(parse("hi\r\n"), "hi<0D><0A>");
    CHECK_STR(parse("a\x7f" "b"), "ab");
    CHECK_STR(parse("a\bb\tc\a"), "a<08>b<09>c<07>");

    /* Control sequences. */
    CHECK_STR(parse("\x1b[m"), "[CSI m]");
    CHECK_STR(parse("\x1b[31m"), "[CSI 31 m]");
    CHECK_STR(parse("\x1b[1;2H"), "[CSI 1;2 H]");
    CHECK_STR(parse("\x1b[;5H"), "[CSI _;5 H]");
    CHECK_STR(parse("\x1b[5;H"), "[CSI 5;_ H]");
    CHECK_STR(parse("\x1b[?25h"), "[CSI ? 25 h]");
    CHECK_STR(parse("\x1b[>0c"), "[CSI > 0 c]");
    CHECK_STR(parse("\x1b[2 q"), "[CSI 2 ' ' q]");
    CHECK_STR(parse("\x1b[38:2::255:0:10m"), "[CSI 38:2:_:255:0:10 m]");
    CHECK_STR(parse("\x1b[99999999A"), "[CSI 65535 A]");
    CHECK_STR(parse("a\x1b[1mb\x1b[0mc"), "a[CSI 1 m]b[CSI 0 m]c");

    /* Control characters inside a sequence act at once; the sequence goes on. */
    CHECK_STR(parse("\x1b[3\n1m"), "<0A>[CSI 31 m]");
    /* CAN and SUB abandon a sequence, ESC starts a new one. */
    CHECK_STR(parse("\x1b[31\x18m"), "m");
    CHECK_STR(parse("\x1b[31\x1am"), "m");
    CHECK_STR(parse("\x1b[31\x1b[1mx"), "[CSI 1 m]x");
    /* Malformed sequences are skipped whole. */
    CHECK_STR(parse("\x1b[1?2hx"), "x");
    CHECK_STR(parse("\x1b[1 2hx"), "x");
    CHECK_STR(parse("\x1b[1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17;18;19;20;21;22;23;24;25;26;"
                    "27;28;29;30;31;32;33;34mx"),
              "x");

    /* Escape sequences. */
    CHECK_STR(parse("\x1b" "7\x1b" "8"), "[ESC 7][ESC 8]");
    CHECK_STR(parse("\x1b(B"), "[ESC '(' B]");
    CHECK_STR(parse("\x1b#8"), "[ESC '#' 8]");

    /* Strings: OSC ends at BEL or ST and is delivered; the others are dropped. */
    CHECK_STR(parse("\x1b]0;my title\x07x"), "[OSC 0;my title]x");
    CHECK(osc_ended_by_bel);
    CHECK_STR(parse("\x1b]2;t\x1b\\x"), "[OSC 2;t]x");
    CHECK(!osc_ended_by_bel);
    CHECK_STR(parse("\x1b]0;caf\xc3\xa9\x07"), "[OSC 0;caf\xc3\xa9]");
    CHECK_STR(parse("\x1bP1$r0m\x1b\\x"), "x");
    CHECK_STR(parse("\x1b_hidden\x07 still\x1b\\x"), "x");
    CHECK_STR(parse("\x1b]0;lost\x18x"), "x");

    /* UTF-8. */
    CHECK_STR(parse("\xc3\xa9"), "{U+00E9}");
    CHECK_STR(parse("\xe2\x82\xac"), "{U+20AC}");
    CHECK_STR(parse("\xf0\x9f\x98\x80"), "{U+1F600}");
    CHECK_STR(parse("a\xff" "b"), "a{U+FFFD}b");
    CHECK_STR(parse("\xc3" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xc3\xc3\xa9"), "{U+FFFD}{U+00E9}");
    CHECK_STR(parse("\xe2\x82\x1b[m"), "{U+FFFD}[CSI m]");
    CHECK_STR(parse("\xc0\x80"), "{U+FFFD}{U+FFFD}");         /* overlong */
    CHECK_STR(parse("\xe0\x80\x80"), "{U+FFFD}");             /* overlong */
    CHECK_STR(parse("\xed\xa0\x80"), "{U+FFFD}");             /* surrogate */
    CHECK_STR(parse("\xc2\x9b" "31m"), "31m");                /* C1 is not CSI */

    /* NUL is a control character like any other. */
    CHECK_STR(parse_n("a\0b", 3), "a<00>b");
}

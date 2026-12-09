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

/* UTF-8 again, for whole classes of input: only the printed characters
 * are kept, as numbers. */
static uint32_t printed[16];
static int nprinted;

static void keep_print(void *ctx, uint32_t cp) {
    (void)ctx;
    if (nprinted < (int)(sizeof printed / sizeof printed[0])) {
        printed[nprinted] = cp;
    }
    nprinted++;
}

static const ParserOps keep_ops = {.print = keep_print};

static void keep(const uint8_t *bytes, size_t len) {
    Parser p;
    parser_init(&p, &keep_ops, NULL);
    nprinted = 0;
    parser_feed(&p, bytes, len);
}

/* A second decoder to compare with, which works in another way: it has all
 * the bytes in front of it and goes by the numbers the bytes stand for, not
 * by which bytes may follow which. A character of n bytes is a first byte
 * that announces n and n - 1 continuation bytes, and its number must need
 * that many bytes, be no surrogate and be no more than U+10FFFF. What is
 * not a character is U+FFFD once for the longest run of bytes that some
 * character starts with, or for one byte if none does. */
static bool starts_a_character(const uint8_t *b, size_t have, size_t n) {
    static const uint32_t least[5] = {0, 0, 0x80, 0x800, 0x10000};
    static const uint32_t most[5] = {0, 0, 0x7FF, 0xFFFF, 0x10FFFF};
    /* The smallest and the largest number a character starting like this
     * could have: the missing bytes all 0x80, or all 0xBF. */
    uint32_t lo = b[0] & (0xFFu >> (n + 1)), hi = lo;
    for (size_t i = 1; i < n; i++) {
        if (i < have && (b[i] & 0xC0) != 0x80) {
            return false;
        }
        lo = lo << 6 | (i < have ? b[i] & 0x3Fu : 0x00);
        hi = hi << 6 | (i < have ? b[i] & 0x3Fu : 0x3F);
    }
    if (lo < least[n]) {
        lo = least[n];
    }
    if (hi > most[n]) {
        hi = most[n];
    }
    /* Is there a number from lo to hi that is not a surrogate? */
    return lo <= hi && !(lo >= 0xD800 && hi <= 0xDFFF);
}

static int reference_decode(const uint8_t *b, size_t len, uint32_t *cps) {
    int count = 0;
    for (size_t i = 0; i < len;) {
        if (b[i] < 0x80) {
            cps[count++] = b[i++];
            continue;
        }
        size_t n = b[i] >= 0xF0 ? 4 : b[i] >= 0xE0 ? 3 : b[i] >= 0xC0 ? 2 : 0;
        if (b[i] >= 0xF8) {
            n = 0;
        }
        size_t rest = len - i, good = 0;
        for (size_t have = 1; n > 0 && have <= n && have <= rest; have++) {
            if (!starts_a_character(b + i, have, n)) {
                break;
            }
            good = have;
        }
        if (n > 0 && good == n) {
            uint32_t cp = b[i] & (0xFFu >> (n + 1));
            for (size_t k = 1; k < n; k++) {
                cp = cp << 6 | (b[i + k] & 0x3Fu);
            }
            if (cp >= 0xA0) { /* the parser leaves out the C1 controls */
                cps[count++] = cp;
            }
            i += n;
        } else {
            cps[count++] = 0xFFFD;
            i += good > 0 ? good : 1;
        }
    }
    return count;
}

static void test_utf8(void) {
    /* One, two, three and four bytes, and the first and last character of
     * each length. */
    CHECK_STR(parse("\xc3\xa9"), "{U+00E9}");
    CHECK_STR(parse("\xe2\x82\xac"), "{U+20AC}");
    CHECK_STR(parse("\xf0\x9f\x98\x80"), "{U+1F600}");
    CHECK_STR(parse("\xc2\xa0\xdf\xbf"), "{U+00A0}{U+07FF}");
    CHECK_STR(parse("\xe0\xa0\x80\xef\xbf\xbf"), "{U+0800}{U+FFFF}");
    CHECK_STR(parse("\xf0\x90\x80\x80\xf4\x8f\xbf\xbf"), "{U+10000}{U+10FFFF}");
    /* On both sides of the surrogates. */
    CHECK_STR(parse("\xed\x9f\xbf\xee\x80\x80"), "{U+D7FF}{U+E000}");
    /* U+FFFD itself, written properly, is a character like any other. */
    CHECK_STR(parse("\xef\xbf\xbd"), "{U+FFFD}");
    CHECK_STR(parse("na\xc3\xafve \xe2\x82\xac" "5"), "na{U+00EF}ve {U+20AC}5");

    /* Cut short: one U+FFFD for what there was of the character, however
     * much that was, and what comes next is whole. */
    CHECK_STR(parse("\xc3" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xe2" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xe2\x82" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xf0" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xf0\x9f" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xf0\x9f\x98" "A"), "{U+FFFD}A");
    /* Next is another character, */
    CHECK_STR(parse("\xc3\xc3\xa9"), "{U+FFFD}{U+00E9}");
    CHECK_STR(parse("\xe2\x82\xe2\x82\xac"), "{U+FFFD}{U+20AC}");
    CHECK_STR(parse("\xf0\x9f\x98\xf0\x9f\x98\x80"), "{U+FFFD}{U+1F600}");
    CHECK_STR(parse("\xf0\x9f\x98\xc3\xa9" "A"), "{U+FFFD}{U+00E9}A");
    /* or one that is cut short too, */
    CHECK_STR(parse("\xe2\x82\xf0\x9f\xc3" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}A");
    /* or a control character, an escape sequence, a string, */
    CHECK_STR(parse("\xe2\x82\r\n"), "{U+FFFD}<0D><0A>");
    CHECK_STR(parse("\xe2\x82\x08"), "{U+FFFD}<08>");
    CHECK_STR(parse("a\xf0\x9f\x98\x1b[31mb"), "a{U+FFFD}[CSI 31 m]b");
    CHECK_STR(parse("\xc3\x1b" "7x"), "{U+FFFD}[ESC 7]x");
    CHECK_STR(parse("\xe2\x82\x1b]0;t\x07x"), "{U+FFFD}[OSC 0;t]x");
    /* CAN and DEL, which show nothing themselves. */
    CHECK_STR(parse("\xe2\x82\x18x"), "{U+FFFD}x");
    CHECK_STR(parse("\xe2\x82\x7fx"), "{U+FFFD}x");
    /* A character that follows a sequence is not part of what was cut
     * short before it. */
    CHECK_STR(parse("\xe2\x82\x1b[m\xac"), "{U+FFFD}[CSI m]{U+FFFD}");
    /* At the very end nothing is shown yet: the rest may still come. */
    CHECK_STR(parse("ab\xe2\x82"), "ab");

    /* Bytes that can stand nowhere: one U+FFFD each. */
    CHECK_STR(parse("a\xff" "b"), "a{U+FFFD}b");
    CHECK_STR(parse("a\xfe\xff" "b"), "a{U+FFFD}{U+FFFD}b");
    CHECK_STR(parse("\xc0" "A\xc1" "B\xf5" "C\xf8" "D\xfc" "E"),
              "{U+FFFD}A{U+FFFD}B{U+FFFD}C{U+FFFD}D{U+FFFD}E");
    /* Continuation bytes with nothing to continue: one each. */
    CHECK_STR(parse("\x80"), "{U+FFFD}");
    CHECK_STR(parse("a\x80\xbf\xa9" "b"), "a{U+FFFD}{U+FFFD}{U+FFFD}b");
    /* One too many after a whole character. */
    CHECK_STR(parse("\xc3\xa9\xa9" "A"), "{U+00E9}{U+FFFD}A");
    CHECK_STR(parse("\xf0\x9f\x98\x80\x80" "A"), "{U+1F600}{U+FFFD}A");

    /* Encodings that are not allowed. No byte of these starts a character
     * together with the one before it, so there is one U+FFFD per byte, and
     * the letter after them is there. */
    CHECK_STR(parse("\xc0\x80" "A"), "{U+FFFD}{U+FFFD}A");             /* NUL in two bytes */
    CHECK_STR(parse("\xc1\xbf" "A"), "{U+FFFD}{U+FFFD}A");             /* DEL in two */
    CHECK_STR(parse("\xe0\x80\x80" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}A"); /* NUL in three */
    CHECK_STR(parse("\xe0\x9f\xbf" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}A"); /* U+07FF in three */
    CHECK_STR(parse("\xf0\x80\x80\x80" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}{U+FFFD}A");
    CHECK_STR(parse("\xf0\x8f\xbf\xbf" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}{U+FFFD}A"); /* U+FFFF in four */
    CHECK_STR(parse("\xed\xa0\x80" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}A"); /* U+D800 */
    CHECK_STR(parse("\xed\xbf\xbf" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}A"); /* U+DFFF */
    CHECK_STR(parse("\xf4\x90\x80\x80" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}{U+FFFD}A"); /* U+110000 */
    CHECK_STR(parse("\xf7\xbf\xbf\xbf" "A"), "{U+FFFD}{U+FFFD}{U+FFFD}{U+FFFD}A");
    /* A start that is allowed, cut short before a byte that is not: the
     * allowed part is one U+FFFD. */
    CHECK_STR(parse("\xe0\xa0\xc3\xa9"), "{U+FFFD}{U+00E9}");
    CHECK_STR(parse("\xf4\x8f\xbf" "A"), "{U+FFFD}A");
    CHECK_STR(parse("\xf0\x90\x80\xff" "A"), "{U+FFFD}{U+FFFD}A");

    /* Every character there is, encoded and read back: one character, the
     * same one. */
    int wrong = 0;
    for (uint32_t cp = 0xA0; cp <= 0x10FFFF; cp++) {
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            continue;
        }
        char bytes[4];
        int n = utf8_encode(cp, bytes);
        keep((const uint8_t *)bytes, (size_t)n);
        if ((nprinted != 1 || printed[0] != cp) && wrong++ == 0) {
            fprintf(stderr, "U+%04X is read back as %d characters, the first U+%04X\n",
                    (unsigned)cp, nprinted, (unsigned)printed[0]);
        }
    }
    CHECK(wrong == 0);

    /* Every string of up to four bytes from the list below, with a letter
     * after it: the same characters as the second decoder finds, and so in
     * particular the letter, always. The list has the bytes on both sides
     * of every place where the rules change. */
    static const uint8_t list[] = {'A',  0x80, 0x8F, 0x90, 0x9F, 0xA0, 0xBF, 0xC0, 0xC1, 0xC2,
                                   0xDF, 0xE0, 0xE1, 0xEC, 0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0xF3,
                                   0xF4, 0xF5, 0xF7, 0xF8, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF};
    const size_t nlist = sizeof list;
    long tried = 0, differ = 0, letter_lost = 0;
    for (size_t len = 1; len <= 4; len++) {
        size_t combos = 1;
        for (size_t i = 0; i < len; i++) {
            combos *= nlist;
        }
        for (size_t combo = 0; combo < combos; combo++) {
            uint8_t bytes[5] = {0};
            size_t rest = combo;
            for (size_t i = 0; i < len; i++) {
                bytes[i] = list[rest % nlist];
                rest /= nlist;
            }
            bytes[len] = 'Z';
            uint32_t expected[8];
            int count = reference_decode(bytes, len + 1, expected);
            keep(bytes, len + 1);
            tried++;
            if (nprinted < 1 || printed[nprinted - 1] != 'Z') {
                letter_lost++;
            }
            if ((nprinted != count || memcmp(printed, expected, sizeof printed[0] * (size_t)count) != 0) &&
                differ++ == 0) {
                fprintf(stderr, "bytes %02X %02X %02X %02X %02X (the first %zu): %d characters, expected %d\n",
                        bytes[0], bytes[1], bytes[2], bytes[3], bytes[4], len + 1, nprinted, count);
            }
        }
    }
    CHECK(tried == 29 + 29 * 29 + 29 * 29 * 29 + 29 * 29 * 29 * 29);
    CHECK(differ == 0);
    CHECK(letter_lost == 0);
    /* All pairs of bytes there are, too. */
    for (int a = 0x80; a <= 0xFF; a++) {
        for (int b = 0x80; b <= 0xFF; b++) {
            uint8_t bytes[3] = {(uint8_t)a, (uint8_t)b, 'Z'};
            uint32_t expected[4];
            int count = reference_decode(bytes, 3, expected);
            keep(bytes, 3);
            if (nprinted != count || memcmp(printed, expected, sizeof printed[0] * (size_t)count) != 0) {
                differ++;
            }
        }
    }
    CHECK(differ == 0);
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
    test_utf8();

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

    /* UTF-8 that is cut short: the escape sequence after it is whole. The
     * rest is in test_utf8. */
    CHECK_STR(parse("\xe2\x82\x1b[m"), "{U+FFFD}[CSI m]");
    CHECK_STR(parse("\xc2\x9b" "31m"), "31m");                /* C1 is not CSI */

    /* NUL is a control character like any other. */
    CHECK_STR(parse_n("a\0b", 3), "a<00>b");
}

#include <stdbool.h>

#include "font.h"
#include "test.h"

static int lit_pixels(const uint8_t *glyph) {
    int n = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            n += (glyph[y] >> x) & 1;
        }
    }
    return n;
}

void test_font(void) {
    CHECK(font_init());

    CHECK(lit_pixels(font_glyph(' ')) == 0);
    int blank = 0, touching = 0, same = 0;
    for (uint32_t a = '!'; a <= '~'; a++) {
        const uint8_t *ga = font_glyph(a);
        if (lit_pixels(ga) == 0) {
            blank++;
            fprintf(stderr, "glyph '%c' is blank\n", (int)a);
        }
        /* Lines of text must not touch each other. */
        if (ga[0] != 0 || ga[FONT_H - 1] != 0) {
            touching++;
            fprintf(stderr, "glyph '%c' uses the top or bottom row\n", (int)a);
        }
        for (uint32_t b = a + 1; b <= '~'; b++) {
            if (memcmp(ga, font_glyph(b), FONT_H) == 0) {
                same++;
                fprintf(stderr, "glyphs '%c' and '%c' look the same\n", (int)a, (int)b);
            }
        }
    }
    CHECK(blank == 0);
    CHECK(touching == 0);
    CHECK(same == 0);

    /* Spot checks that the picture is read the right way round. */
    CHECK(font_glyph('L')[2] == 0x40 && font_glyph('L')[11] == 0x7E);
    CHECK(font_glyph('_')[13] == 0xFF);

    /* Characters outside the font share a visible stand-in. */
    CHECK(!font_has_glyph(0x20AC) && !font_has_glyph(0x7F) && !font_has_glyph(0x1F));
    CHECK(!font_has_glyph(0x80) && !font_has_glyph(0x9F) && !font_has_glyph(0x100));
    CHECK(!font_has_glyph(0xFFFC) && !font_has_glyph(0xFFFE) && !font_has_glyph(0x1F600));
    const uint8_t *box = font_glyph(0x20AC);
    CHECK(box == font_glyph(0x4E2D) && box == font_glyph(0x7F) && box == font_glyph(0x9F));
    CHECK(box == font_glyph(0x100) && box == font_glyph(0x2603) && box == font_glyph(0x10FFFF));
    CHECK(lit_pixels(box) > 0);
    for (uint32_t a = ' '; a <= '~'; a++) {
        CHECK(font_has_glyph(a) && font_glyph(a) != box);
    }

    /* The replacement character has a picture of its own, which is neither
     * the box nor the question mark. */
    const uint8_t *bad = font_glyph(0xFFFD);
    CHECK(font_has_glyph(0xFFFD) && bad != box);
    CHECK(memcmp(bad, box, FONT_H) != 0 && memcmp(bad, font_glyph('?'), FONT_H) != 0);
    CHECK(lit_pixels(bad) > lit_pixels(font_glyph('?')));
    CHECK(bad[0] == 0 && bad[FONT_H - 1] == 0);

    /* Latin-1, U+00A0 to U+00FF. The no-break space is blank and the soft
     * hyphen is a hyphen; every other one is a picture that no other
     * character has, in ASCII or here. */
    CHECK(font_has_glyph(0xA0) && lit_pixels(font_glyph(0xA0)) == 0);
    CHECK(font_has_glyph(0xAD) && memcmp(font_glyph(0xAD), font_glyph('-'), FONT_H) == 0);
    blank = touching = same = 0;
    int missing = 0, top_row = 0;
    for (uint32_t a = 0xA1; a <= 0xFF; a++) {
        const uint8_t *ga = font_glyph(a);
        if (!font_has_glyph(a) || ga == box) {
            missing++;
            fprintf(stderr, "U+%04X has no glyph\n", (unsigned)a);
        }
        if (lit_pixels(ga) == 0) {
            blank++;
            fprintf(stderr, "glyph U+%04X is blank\n", (unsigned)a);
        }
        /* The last row is empty, so lines of text do not touch. The first
         * is used by the accents of capital letters and by nothing else:
         * U+00C0 to U+00DD without the letters that have none above them,
         * and without the two dots, which are one row lower. */
        bool accent_above = a >= 0xC0 && a <= 0xDD && a != 0xC4 && a != 0xC6 && a != 0xC7 &&
                            a != 0xCB && a != 0xCF && a != 0xD0 && a != 0xD6 && a != 0xD7 &&
                            a != 0xD8 && a != 0xDC;
        if (ga[FONT_H - 1] != 0 || (ga[0] != 0 && !accent_above)) {
            touching++;
            fprintf(stderr, "glyph U+%04X uses the top or bottom row\n", (unsigned)a);
        }
        if (accent_above && ga[0] != 0) {
            top_row++;
        }
        if (a == 0xAD) {
            continue;
        }
        for (uint32_t b = '!'; b <= 0xFF; b++) {
            if (b != a && font_has_glyph(b) && memcmp(ga, font_glyph(b), FONT_H) == 0) {
                same++;
                fprintf(stderr, "glyphs U+%04X and U+%04X look the same\n", (unsigned)a,
                        (unsigned)b);
            }
        }
    }
    CHECK(missing == 0);
    CHECK(blank == 0);
    CHECK(touching == 0);
    CHECK(same == 0);
    CHECK(top_row == 20);

    /* An accented letter is its letter with something added above or
     * below: a lowercase one keeps the letter's rows from the body down,
     * and all of them have more lit pixels above the body than the letter
     * alone, or below it for the cedilla. */
    static const struct {
        uint32_t first, last;
        char base;
    } lower[] = {{0xE0, 0xE5, 'a'}, {0xE8, 0xEB, 'e'}, {0xEC, 0xEF, 'i'}, {0xF1, 0xF1, 'n'},
                 {0xF2, 0xF6, 'o'}, {0xF9, 0xFC, 'u'}, {0xFD, 0xFD, 'y'}, {0xFF, 0xFF, 'y'}};
    for (size_t i = 0; i < sizeof lower / sizeof lower[0]; i++) {
        const uint8_t *base = font_glyph((uint32_t)lower[i].base);
        for (uint32_t a = lower[i].first; a <= lower[i].last; a++) {
            const uint8_t *ga = font_glyph(a);
            CHECK(memcmp(ga + 5, base + 5, FONT_H - 5) == 0);
            CHECK((ga[1] | ga[2] | ga[3]) != 0 && ga[4] == 0);
        }
    }
    CHECK(memcmp(font_glyph(0xE7), font_glyph('c'), 12) == 0 && font_glyph(0xE7)[13] != 0);
    CHECK(memcmp(font_glyph(0xC7), font_glyph('C'), 12) == 0 && font_glyph(0xC7)[13] != 0);
    /* Spot checks: the acute accent leans the other way than the grave. */
    CHECK(font_glyph(0xE9)[2] == 0x08 && font_glyph(0xE9)[3] == 0x10);
    CHECK(font_glyph(0xE8)[2] == 0x20 && font_glyph(0xE8)[3] == 0x10);

    /* The fifteen characters of the VT100's graphics set that are neither
     * box drawing, a block nor in Latin-1: a diamond, the names of six
     * control characters, a line across the cell at four heights, and
     * four signs. Each is a picture no other character has, with the
     * first and the last row empty, and their neighbours in Unicode are
     * still the stand-in. */
    static const uint32_t special[] = {0x25C6, 0x2409, 0x240C, 0x240D, 0x240A,
                                       0x2424, 0x240B, 0x23BA, 0x23BB, 0x23BC,
                                       0x23BD, 0x2264, 0x2265, 0x03C0, 0x2260};
    blank = touching = same = missing = 0;
    for (size_t i = 0; i < sizeof special / sizeof special[0]; i++) {
        const uint8_t *ga = font_glyph(special[i]);
        missing += !font_has_glyph(special[i]) || ga == box;
        blank += lit_pixels(ga) == 0;
        touching += ga[0] != 0 || ga[FONT_H - 1] != 0;
        for (uint32_t b = '!'; b <= 0x259F; b++) {
            /* The lowest of the four lines is on the row of the
             * underscore, which is as wide: one picture for the two. */
            bool low_lines = special[i] == 0x23BD && b == '_';
            if (b != special[i] && font_has_glyph(b) && memcmp(ga, font_glyph(b), FONT_H) == 0 &&
                !low_lines) {
                same++;
                fprintf(stderr, "glyphs U+%04X and U+%04X look the same\n",
                        (unsigned)special[i], (unsigned)b);
            }
        }
    }
    CHECK(missing == 0);
    CHECK(blank == 0);
    CHECK(touching == 0);
    CHECK(same == 0);
    CHECK(!font_has_glyph(0x25C5) && !font_has_glyph(0x25C7) && !font_has_glyph(0x2408));
    CHECK(!font_has_glyph(0x240E) && !font_has_glyph(0x2423) && !font_has_glyph(0x2425));
    CHECK(!font_has_glyph(0x23B9) && !font_has_glyph(0x23BE) && !font_has_glyph(0x2263));
    CHECK(!font_has_glyph(0x2266) && !font_has_glyph(0x03BF) && !font_has_glyph(0x03C1));
    CHECK(!font_has_glyph(0x225F) && !font_has_glyph(0x2261));
    /* The four lines are the box drawing line, which is on row 7, three
     * and six rows higher and lower. They run from edge to edge, so that
     * they go on in the next cell, and are drawn as they are in bold and
     * italic like the box drawing characters; the other eleven are text. */
    static const int line_row[] = {1, 4, 10, 13};
    for (int i = 0; i < 4; i++) {
        const uint8_t *line = font_glyph(0x23BA + (uint32_t)i);
        CHECK(lit_pixels(line) == FONT_W && line[line_row[i]] == 0xFF);
        CHECK(font_fills_cell(0x23BA + (uint32_t)i));
    }
    CHECK(font_glyph(0x2500)[7] == 0xFF && lit_pixels(font_glyph(0x2500)) == FONT_W);
    CHECK(memcmp(font_glyph(0x23BD), font_glyph('_'), FONT_H) == 0);
    CHECK(!font_fills_cell(0x23B9) && !font_fills_cell(0x23BE) && !font_fills_cell(0x25C6));
    CHECK(!font_fills_cell(0x2409) && !font_fills_cell(0x2264) && !font_fills_cell(0x03C0));
    /* Spot checks: the diamond is widest in the row of that line and as
     * wide as it is tall, and the two signs point opposite ways. */
    CHECK(font_glyph(0x25C6)[7] == 0xFE && font_glyph(0x25C6)[4] == 0x10);
    CHECK(font_glyph(0x25C6)[3] == 0 && font_glyph(0x25C6)[10] == 0x10);
    CHECK(font_glyph(0x2264)[6] == 0x20 && font_glyph(0x2265)[6] == 0x04);
    CHECK(font_glyph(0x2264)[11] == font_glyph(0x2265)[11] && font_glyph(0x2264)[11] == 0x7C);
}

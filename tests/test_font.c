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
    CHECK(!font_has_glyph(0xE9) && !font_has_glyph(0x7F) && !font_has_glyph(0x1F));
    CHECK(font_glyph(0xE9) == font_glyph(0x4E2D));
    CHECK(lit_pixels(font_glyph(0xE9)) > 0);
    for (uint32_t a = ' '; a <= '~'; a++) {
        CHECK(font_has_glyph(a) && font_glyph(a) != font_glyph(0xE9));
    }
}

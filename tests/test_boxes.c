#include <stdbool.h>
#include <stdlib.h>

#include "font.h"
#include "test.h"

/*
 * Box drawing and block elements. What matters about them is where they
 * touch the edges of their cell: two cells side by side join when what one
 * has in its last column is what the other has in its first.
 */

/* What each of U+2500 to U+257F has towards the top, the right, the bottom
 * and the left, taken from the names of the characters in the Unicode
 * tables ("BOX DRAWINGS DOWN LIGHT AND RIGHT HEAVY" is "-hl-"): - nothing,
 * l a light line, h a heavy one, d a double one. */
static const char names_say[128][5] = {
    /* U+2500 */ "-l-l", "-h-h", "l-l-", "h-h-", "-l-l", "-h-h", "l-l-", "h-h-",
    /* U+2508 */ "-l-l", "-h-h", "l-l-", "h-h-", "-ll-", "-hl-", "-lh-", "-hh-",
    /* U+2510 */ "--ll", "--lh", "--hl", "--hh", "ll--", "lh--", "hl--", "hh--",
    /* U+2518 */ "l--l", "l--h", "h--l", "h--h", "lll-", "lhl-", "hll-", "llh-",
    /* U+2520 */ "hlh-", "hhl-", "lhh-", "hhh-", "l-ll", "l-lh", "h-ll", "l-hl",
    /* U+2528 */ "h-hl", "h-lh", "l-hh", "h-hh", "-lll", "-llh", "-hll", "-hlh",
    /* U+2530 */ "-lhl", "-lhh", "-hhl", "-hhh", "ll-l", "ll-h", "lh-l", "lh-h",
    /* U+2538 */ "hl-l", "hl-h", "hh-l", "hh-h", "llll", "lllh", "lhll", "lhlh",
    /* U+2540 */ "hlll", "llhl", "hlhl", "hllh", "hhll", "llhh", "lhhl", "hhlh",
    /* U+2548 */ "lhhh", "hlhh", "hhhl", "hhhh", "-l-l", "-h-h", "l-l-", "h-h-",
    /* U+2550 */ "-d-d", "d-d-", "-dl-", "-ld-", "-dd-", "--ld", "--dl", "--dd",
    /* U+2558 */ "ld--", "dl--", "dd--", "l--d", "d--l", "d--d", "ldl-", "dld-",
    /* U+2560 */ "ddd-", "l-ld", "d-dl", "d-dd", "-dld", "-ldl", "-ddd", "ld-d",
    /* U+2568 */ "dl-l", "dd-d", "ldld", "dldl", "dddd", "-ll-", "--ll", "l--l",
    /* U+2570 */ "ll--", "----", "----", "----", "---l", "l---", "-l--", "--l-",
    /* U+2578 */ "---h", "h---", "-h--", "--h-", "-h-l", "l-h-", "-l-h", "h-l-",
};

static bool lit(const uint8_t *g, int x, int y) {
    return (g[y] >> (FONT_W - 1 - x)) & 1;
}

static int count(const uint8_t *g) {
    int n = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            n += lit(g, x, y);
        }
    }
    return n;
}

/* One edge of the cell as a row of '#' and '.': the top and bottom from
 * left to right, the sides from the top down. */
static const char *edge(const uint8_t *g, char side) {
    static char out[FONT_H + 1];
    int n = side == 'U' || side == 'D' ? FONT_W : FONT_H;
    for (int i = 0; i < n; i++) {
        bool on = side == 'U'   ? lit(g, i, 0)
                  : side == 'D' ? lit(g, i, FONT_H - 1)
                  : side == 'L' ? lit(g, 0, i)
                                : lit(g, FONT_W - 1, i);
        out[i] = on ? '#' : '.';
    }
    out[n] = '\0';
    return out;
}

/* What a line of each weight has at the top or bottom edge, and at a side:
 * a light line is column 3 or row 7, a heavy one three pixels around
 * that, a double one the outer two of the three. */
static const char *across(char weight) {
    return weight == 'l' ? "...#...." : weight == 'h' ? "..###..." : weight == 'd' ? "..#.#..." : "........";
}

static const char *down(char weight) {
    return weight == 'l'   ? ".......#........"
           : weight == 'h' ? "......###......."
           : weight == 'd' ? "......#.#......."
                           : "................";
}

/* The glyph as sixteen rows, to compare with a picture given as "how many
 * rows: the row", from the top. */
static bool looks_like(uint32_t cp, const char *picture) {
    const uint8_t *g = font_glyph(cp);
    int y = 0;
    bool same = true;
    while (*picture && same) {
        int rows = (int)strtol(picture, (char **)&picture, 10);
        picture++; /* the colon */
        for (int i = 0; i < rows && same; i++, y++) {
            for (int x = 0; x < FONT_W; x++) {
                same = same && y < FONT_H && lit(g, x, y) == (picture[x] == '#');
            }
        }
        picture += FONT_W;
        while (*picture == ' ') {
            picture++;
        }
    }
    if (!same || y != FONT_H) {
        fprintf(stderr, "U+%04X is drawn like this:\n", (unsigned)cp);
        for (y = 0; y < FONT_H; y++) {
            for (int x = 0; x < FONT_W; x++) {
                fputc(lit(g, x, y) ? '#' : '.', stderr);
            }
            fputc('\n', stderr);
        }
        return false;
    }
    return true;
}

static bool dashed(uint32_t cp) {
    return (cp >= 0x2504 && cp <= 0x250B) || (cp >= 0x254C && cp <= 0x254F);
}

/* How many dashes a dashed line has to the cell: the runs of lit pixels
 * along its middle, in a cell with the same one after it. */
static int dashes(uint32_t cp) {
    const uint8_t *g = font_glyph(cp);
    bool vertical = names_say[cp - 0x2500][0] != '-';
    int n = vertical ? FONT_H : FONT_W, runs = 0;
    for (int i = 0; i < n; i++) {
        bool here = vertical ? lit(g, 3, i) : lit(g, i, 7);
        int before = (i + n - 1) % n;
        bool there = vertical ? lit(g, 3, before) : lit(g, before, 7);
        runs += here && !there;
    }
    return runs;
}

void test_boxes(void) {
    CHECK(font_init());
    const uint8_t *box = font_glyph(0x20AC); /* the stand-in for what the font lacks */

    /* All 160 are there, each is something, no two are alike, and the
     * characters on either side of the range are not among them. */
    int missing = 0, blank = 0, same = 0;
    for (uint32_t a = 0x2500; a <= 0x259F; a++) {
        const uint8_t *ga = font_glyph(a);
        missing += !font_has_glyph(a) || !font_fills_cell(a) || ga == box;
        blank += count(ga) == 0;
        for (uint32_t b = a + 1; b <= 0x259F; b++) {
            if (memcmp(ga, font_glyph(b), FONT_H) == 0) {
                same++;
                fprintf(stderr, "glyphs U+%04X and U+%04X look the same\n", (unsigned)a, (unsigned)b);
            }
        }
    }
    CHECK(missing == 0);
    CHECK(blank == 0);
    CHECK(same == 0);
    CHECK(!font_fills_cell(0x24FF) && !font_fills_cell(0x25A0) && !font_fills_cell('|'));
    CHECK(font_glyph(0x24FF) == box && font_glyph(0x25A0) == box);

    /* Lines join. Every character reaches each edge of its cell with what
     * its name says it has there, at the same pixels as every other
     * character with the same there, and reaches no edge it has nothing
     * towards. So of two cells side by side or one above the other, each
     * goes on where the other stops, whichever two characters they hold.
     * The diagonals have rules of their own, further down; a dashed line
     * ends in a gap, towards the right or the bottom. */
    int wrong = 0, tried = 0;
    for (uint32_t cp = 0x2500; cp <= 0x257F; cp++) {
        if (cp >= 0x2571 && cp <= 0x2573) {
            continue;
        }
        const uint8_t *g = font_glyph(cp);
        const char *say = names_say[cp - 0x2500];
        const char *expected[4] = {across(say[0]), down(say[1]), across(say[2]), down(say[3])};
        if (dashed(cp)) {
            expected[say[0] != '-' ? 2 : 1] = say[0] != '-' ? across('-') : down('-');
        }
        for (int side = 0; side < 4; side++) {
            tried++;
            if (strcmp(edge(g, "URDL"[side]), expected[side]) != 0 && wrong++ < 5) {
                fprintf(stderr, "U+%04X (%s) has %s at edge %c, not %s\n", (unsigned)cp, say,
                        edge(g, "URDL"[side]), "URDL"[side], expected[side]);
            }
        }
    }
    CHECK(tried == 125 * 4);
    CHECK(wrong == 0);

    /* The straight lines are straight from edge to edge. */
    CHECK(looks_like(0x2500, "7:........ 1:######## 8:........"));
    CHECK(looks_like(0x2501, "6:........ 3:######## 7:........"));
    CHECK(looks_like(0x2502, "16:...#...."));
    CHECK(looks_like(0x2503, "16:..###..."));
    CHECK(looks_like(0x2550, "6:........ 1:######## 1:........ 1:######## 7:........"));
    CHECK(looks_like(0x2551, "16:..#.#..."));
    /* Corners, tees and crossings: no pixel missing where the lines meet
     * and none sticking out. */
    CHECK(looks_like(0x250C, "7:........ 1:...##### 8:...#...."));
    CHECK(looks_like(0x2518, "7:...#.... 1:####.... 8:........"));
    CHECK(looks_like(0x251C, "7:...#.... 1:...##### 8:...#...."));
    CHECK(looks_like(0x253C, "7:...#.... 1:######## 8:...#...."));
    CHECK(looks_like(0x250F, "6:........ 3:..###### 7:..###..."));
    CHECK(looks_like(0x254B, "6:..###... 3:######## 7:..###..."));
    /* Light meets heavy: the heavy line is as long as the light one is
     * thick, and the other way round. */
    CHECK(looks_like(0x250D, "6:........ 3:...##### 7:...#...."));
    CHECK(looks_like(0x250E, "7:........ 1:..###### 8:..###..."));
    CHECK(looks_like(0x253F, "6:...#.... 3:######## 7:...#...."));
    CHECK(looks_like(0x2542, "7:..###... 1:######## 8:..###..."));
    CHECK(looks_like(0x257C, "6:........ 1:...##### 1:######## 1:...##### 7:........"));
    /* Double lines: a corner has an outer and an inner line, a crossing
     * four corners, and the gap between the two lines stays open. */
    CHECK(looks_like(0x2554, "6:........ 1:..###### 1:..#..... 1:..#.#### 7:..#.#..."));
    CHECK(looks_like(0x255D, "6:..#.#... 1:###.#... 1:....#... 1:#####... 7:........"));
    CHECK(looks_like(0x2560, "6:..#.#... 1:..#.#### 1:..#..... 1:..#.#### 7:..#.#..."));
    CHECK(looks_like(0x2566, "6:........ 1:######## 1:........ 1:###.#### 7:..#.#..."));
    CHECK(looks_like(0x256C, "6:..#.#... 1:###.#### 1:........ 1:###.#### 7:..#.#..."));
    /* A single line that meets double ones stops at the first of them;
     * one that goes on at the other side crosses both. A double line
     * that ends at a single one is closed by it. */
    CHECK(looks_like(0x255F, "7:..#.#... 1:..#.#### 8:..#.#..."));
    CHECK(looks_like(0x2562, "7:..#.#... 1:###.#... 8:..#.#..."));
    CHECK(looks_like(0x256B, "7:..#.#... 1:######## 8:..#.#..."));
    CHECK(looks_like(0x2564, "6:........ 1:######## 1:........ 1:######## 7:...#...."));
    CHECK(looks_like(0x256A, "6:...#.... 1:######## 1:...#.... 1:######## 7:...#...."));
    CHECK(looks_like(0x2552, "6:........ 1:...##### 1:...#.... 1:...##### 7:...#...."));
    CHECK(looks_like(0x2553, "7:........ 1:..###### 8:..#.#..."));
    CHECK(looks_like(0x255E, "6:...#.... 1:...##### 1:...#.... 1:...##### 7:...#...."));
    CHECK(looks_like(0x2568, "7:..#.#... 1:######## 8:........"));
    /* Half lines stop in the middle. */
    CHECK(looks_like(0x2574, "7:........ 1:####.... 8:........"));
    CHECK(looks_like(0x2577, "7:........ 9:...#...."));
    /* A rounded corner turns one pixel early. */
    CHECK(looks_like(0x256D, "7:........ 1:.....### 1:....#... 7:...#...."));
    CHECK(looks_like(0x256F, "6:...#.... 1:..#..... 1:##...... 8:........"));

    /* Dashed lines: three, four and two dashes to the cell, also where
     * one cell follows another, and the heavy ones three times as thick. */
    CHECK(dashes(0x2504) == 3 && dashes(0x2505) == 3 && dashes(0x2506) == 3 && dashes(0x2507) == 3);
    CHECK(dashes(0x2508) == 4 && dashes(0x2509) == 4 && dashes(0x250A) == 4 && dashes(0x250B) == 4);
    CHECK(dashes(0x254C) == 2 && dashes(0x254D) == 2 && dashes(0x254E) == 2 && dashes(0x254F) == 2);
    for (uint32_t cp = 0x2504; cp <= 0x254F; cp += cp == 0x250A ? 0x42 : 2) {
        CHECK(count(font_glyph(cp + 1)) == 3 * count(font_glyph(cp)));
    }

    /* The diagonals run from corner to corner, so they go on in the cell
     * that touches that corner; one pixel in every row, two in the cross. */
    const uint8_t *rising = font_glyph(0x2571), *falling = font_glyph(0x2572);
    CHECK(lit(rising, FONT_W - 1, 0) && lit(rising, 0, FONT_H - 1) && count(rising) == FONT_H);
    CHECK(lit(falling, 0, 0) && lit(falling, FONT_W - 1, FONT_H - 1) && count(falling) == FONT_H);
    for (int y = 0; y < FONT_H; y++) {
        CHECK(font_glyph(0x2573)[y] == (rising[y] | falling[y]) && rising[y] != falling[y]);
    }

    /* Blocks: eighths of the cell from the bottom and from the left, up
     * to the full block, which leaves no pixel out. */
    for (int n = 1; n <= 8; n++) {
        const uint8_t *up = font_glyph(0x2580 + (uint32_t)n);
        const uint8_t *right = font_glyph(0x2590 - (uint32_t)n);
        for (int y = 0; y < FONT_H; y++) {
            CHECK(up[y] == (y >= FONT_H - 2 * n ? 0xFF : 0x00));
            CHECK(right[y] == (uint8_t)(0xFF << (FONT_W - n)));
        }
    }
    CHECK(looks_like(0x2580, "8:######## 8:........")); /* upper half */
    CHECK(looks_like(0x2590, "16:....####"));           /* right half */
    CHECK(looks_like(0x2594, "2:######## 14:........")); /* upper eighth */
    CHECK(looks_like(0x2595, "16:.......#"));           /* right eighth */
    /* The halves make a whole, and so do the quadrants. */
    for (int y = 0; y < FONT_H; y++) {
        CHECK((font_glyph(0x2580)[y] ^ font_glyph(0x2584)[y]) == 0xFF);
        CHECK((font_glyph(0x258C)[y] ^ font_glyph(0x2590)[y]) == 0xFF);
        CHECK((font_glyph(0x2596)[y] ^ font_glyph(0x2597)[y] ^ font_glyph(0x2598)[y] ^
               font_glyph(0x259D)[y]) == 0xFF);
        CHECK((font_glyph(0x2599)[y] ^ font_glyph(0x259D)[y]) == 0xFF);
        CHECK((font_glyph(0x259A)[y] ^ font_glyph(0x259E)[y]) == 0xFF);
        CHECK((font_glyph(0x259B)[y] ^ font_glyph(0x2597)[y]) == 0xFF);
        CHECK((font_glyph(0x259C)[y] ^ font_glyph(0x2596)[y]) == 0xFF);
        CHECK((font_glyph(0x259F)[y] ^ font_glyph(0x2598)[y]) == 0xFF);
    }
    CHECK(looks_like(0x2596, "8:........ 8:####....")); /* lower left */
    CHECK(looks_like(0x259D, "8:....#### 8:........")); /* upper right */
    CHECK(looks_like(0x259A, "8:####.... 8:....####")); /* upper left and lower right */

    /* Shades: a quarter, a half and three quarters of the pixels, in a
     * pattern that goes on in the next cell: each row is the one two
     * above it, each column the one four to its left. */
    CHECK(count(font_glyph(0x2591)) == FONT_W * FONT_H / 4);
    CHECK(count(font_glyph(0x2592)) == FONT_W * FONT_H / 2);
    CHECK(count(font_glyph(0x2593)) == FONT_W * FONT_H * 3 / 4);
    for (uint32_t cp = 0x2591; cp <= 0x2593; cp++) {
        const uint8_t *g = font_glyph(cp);
        int breaks = 0;
        for (int y = 0; y < FONT_H; y++) {
            breaks += g[y] != g[(y + 2) % FONT_H];
            breaks += (g[y] >> 4) != (g[y] & 0x0F);
        }
        CHECK(breaks == 0);
    }
}

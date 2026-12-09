#include "boxes.h"

#include <stdbool.h>
#include <string.h>

/*
 * Where the lines are. A light line is one pixel: column 3, where the
 * font has the stem of its | and its l, and row 7, where it has its
 * hyphen. A heavy line is three pixels, the same one and its neighbour on
 * either side; a double line is those two neighbours without the middle.
 * Every line that reaches an edge of the cell reaches it at these pixels,
 * whatever it does inside, and that is all it takes for lines to join.
 */
#define LINE_X 3
#define LINE_Y 7

enum { NONE = '-', LIGHT = 'l', HEAVY = 'h', DOUBLE = 'd' };

/*
 * What each character of U+2500 to U+257F has towards the top, the right,
 * the bottom and the left, in that order, as its name in the Unicode
 * tables says it. The dashed lines, the arcs and the diagonals are drawn
 * by their own rules below; what they have here is where they reach the
 * edges.
 */
static const char arms[128][5] = {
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

static void fill(uint8_t *g, int x0, int y0, int x1, int y1) {
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < FONT_H; y++) {
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < FONT_W; x++) {
            g[y] |= (uint8_t)(0x80 >> x);
        }
    }
}

/* How far a line of this weight reaches to either side of its middle. */
static int reach(int weight) {
    return weight == HEAVY || weight == DOUBLE ? 1 : 0;
}

static bool solid(int weight) {
    return weight == LIGHT || weight == HEAVY;
}

/*
 * Lines from the middle of the cell to its edges.
 *
 * Where they meet there is a box, as wide as the widest of the vertical
 * lines and as tall as the tallest of the horizontal ones. A light or
 * heavy line runs from its edge through that box to the far side of it,
 * so that two of them make a square corner.
 *
 * A double line is the outline of the band a heavy line would fill. The
 * bands of all the double lines of a character are laid over each other,
 * going on past the edges of the cell, and what is drawn is every pixel of
 * them that has a neighbour outside: that gives the corners their inner and
 * outer line, the crossing its four corners, and a double line that ends
 * in the box its closing stroke. A single line that meets double ones
 * stops at the first of them, unless it goes on at the other side: then
 * it crosses the gap between them.
 */
static void draw_lines(uint8_t *g, int up, int right, int down, int left) {
    int across = reach(up) > reach(down) ? reach(up) : reach(down);
    int along = reach(left) > reach(right) ? reach(left) : reach(right);
    int x0 = LINE_X - across, x1 = LINE_X + across;
    int y0 = LINE_Y - along, y1 = LINE_Y + along;
    bool vertical_double = up == DOUBLE || down == DOUBLE;
    bool horizontal_double = left == DOUBLE || right == DOUBLE;

    if (solid(up)) {
        fill(g, LINE_X - reach(up), 0, LINE_X + reach(up), horizontal_double ? y0 : y1);
    }
    if (solid(down)) {
        fill(g, LINE_X - reach(down), horizontal_double ? y1 : y0, LINE_X + reach(down), FONT_H - 1);
    }
    if (solid(up) && solid(down)) {
        fill(g, LINE_X - reach(up), y0, LINE_X + reach(up), y1);
    }
    if (solid(left)) {
        fill(g, 0, LINE_Y - reach(left), vertical_double ? x0 : x1, LINE_Y + reach(left));
    }
    if (solid(right)) {
        fill(g, vertical_double ? x1 : x0, LINE_Y - reach(right), FONT_W - 1, LINE_Y + reach(right));
    }
    if (solid(left) && solid(right)) {
        fill(g, x0, LINE_Y - reach(left), x1, LINE_Y + reach(left));
    }

    if (!vertical_double && !horizontal_double) {
        return;
    }
    /* The bands, with a pixel more on every side for where they go on. */
    bool band[FONT_H + 2][FONT_W + 2];
    memset(band, 0, sizeof band);
    for (int y = -1; y <= FONT_H; y++) {
        for (int x = -1; x <= FONT_W; x++) {
            bool in_column = x >= LINE_X - 1 && x <= LINE_X + 1;
            bool in_row = y >= LINE_Y - 1 && y <= LINE_Y + 1;
            band[y + 1][x + 1] = (up == DOUBLE && in_column && y <= y1) ||
                                 (down == DOUBLE && in_column && y >= y0) ||
                                 (left == DOUBLE && in_row && x <= x1) ||
                                 (right == DOUBLE && in_row && x >= x0);
        }
    }
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            bool inside = true;
            for (int dy = 0; dy <= 2; dy++) {
                for (int dx = 0; dx <= 2; dx++) {
                    inside = inside && band[y + dy][x + dx];
                }
            }
            if (band[y + 1][x + 1] && !inside) {
                fill(g, x, y, x, y);
            }
        }
    }
}

/* A line of dashes: the pattern is lit where it has a '#', and is as long
 * as the cell is wide or tall. It starts with a dash and ends with a gap,
 * so that the dashes go on evenly from cell to cell. */
static void draw_dashes(uint8_t *g, bool vertical, int weight, const char *pattern) {
    for (int i = 0; pattern[i] != '\0'; i++) {
        if (pattern[i] != '#') {
            continue;
        }
        if (vertical) {
            fill(g, LINE_X - reach(weight), i, LINE_X + reach(weight), i);
        } else {
            fill(g, i, LINE_Y - reach(weight), i, LINE_Y + reach(weight));
        }
    }
}

/* A corner that is rounded: the two lines stop a pixel short of where they
 * would meet, and one pixel between them makes the turn. */
static void draw_arc(uint8_t *g, bool up, bool right) {
    int dx = right ? 1 : -1, dy = up ? -1 : 1;
    fill(g, LINE_X, up ? 0 : LINE_Y + 2, LINE_X, up ? LINE_Y - 2 : FONT_H - 1);
    fill(g, right ? LINE_X + 2 : 0, LINE_Y, right ? FONT_W - 1 : LINE_X - 2, LINE_Y);
    fill(g, LINE_X + dx, LINE_Y + dy, LINE_X + dx, LINE_Y + dy);
}

/* From corner to corner of the cell, which is twice as tall as wide: two
 * rows to a column. Rising means from the lower left to the upper right. */
static void draw_diagonal(uint8_t *g, bool rising) {
    for (int y = 0; y < FONT_H; y++) {
        int x = y * FONT_W / FONT_H;
        if (rising) {
            x = FONT_W - 1 - x;
        }
        fill(g, x, y, x, y);
    }
}

/* The cell in eighths: 2 rows or 1 column each. */
#define EIGHTH_H (FONT_H / 8)
#define EIGHTH_W (FONT_W / 8)

static void draw_quadrants(uint8_t *g, bool upper_left, bool upper_right, bool lower_left,
                           bool lower_right) {
    int w = FONT_W / 2, h = FONT_H / 2;
    if (upper_left) {
        fill(g, 0, 0, w - 1, h - 1);
    }
    if (upper_right) {
        fill(g, w, 0, FONT_W - 1, h - 1);
    }
    if (lower_left) {
        fill(g, 0, h, w - 1, FONT_H - 1);
    }
    if (lower_right) {
        fill(g, w, h, FONT_W - 1, FONT_H - 1);
    }
}

/* Three shades of grey, as patterns that go on from cell to cell: one
 * pixel in four, in two, and three in four. */
static void draw_shade(uint8_t *g, int quarters) {
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            bool sparse = (x + 2 * y) % 4 == 0;
            bool lit = quarters == 1 ? sparse : quarters == 2 ? (x + y) % 2 == 0 : !sparse;
            if (lit) {
                fill(g, x, y, x, y);
            }
        }
    }
}

static void draw_block(uint8_t *g, uint32_t cp) {
    if (cp == 0x2580) { /* upper half */
        fill(g, 0, 0, FONT_W - 1, FONT_H / 2 - 1);
    } else if (cp >= 0x2581 && cp <= 0x2588) { /* lower one eighth to the full block */
        fill(g, 0, FONT_H - (int)(cp - 0x2580) * EIGHTH_H, FONT_W - 1, FONT_H - 1);
    } else if (cp >= 0x2589 && cp <= 0x258F) { /* left seven eighths to one eighth */
        fill(g, 0, 0, (int)(0x2590 - cp) * EIGHTH_W - 1, FONT_H - 1);
    } else if (cp == 0x2590) { /* right half */
        fill(g, FONT_W / 2, 0, FONT_W - 1, FONT_H - 1);
    } else if (cp >= 0x2591 && cp <= 0x2593) {
        draw_shade(g, (int)(cp - 0x2590));
    } else if (cp == 0x2594) { /* upper one eighth */
        fill(g, 0, 0, FONT_W - 1, EIGHTH_H - 1);
    } else if (cp == 0x2595) { /* right one eighth */
        fill(g, FONT_W - EIGHTH_W, 0, FONT_W - 1, FONT_H - 1);
    } else {
        /* The quadrants, U+2596 to U+259F: upper left, upper right, lower
         * left, lower right, a bit each. */
        static const uint8_t quadrants[10] = {0x2, 0x1, 0x8, 0xB, 0x9, 0xE, 0xD, 0x4, 0x6, 0x7};
        uint8_t q = quadrants[cp - 0x2596];
        draw_quadrants(g, q & 0x8, q & 0x4, q & 0x2, q & 0x1);
    }
}

void boxes_draw(uint32_t cp, uint8_t rows[FONT_H]) {
    memset(rows, 0, FONT_H);
    if (cp >= 0x2580) {
        draw_block(rows, cp);
        return;
    }
    const char *a = arms[cp - BOXES_FIRST];
    int weight = a[0] != NONE ? a[0] : a[1]; /* of a dashed line, which has one */
    bool vertical = a[0] != NONE;
    switch (cp) {
    case 0x2504: /* three dashes to the cell */
    case 0x2505:
        draw_dashes(rows, vertical, weight, "##.#.##.");
        break;
    case 0x2506:
    case 0x2507:
        draw_dashes(rows, vertical, weight, "###..###...###..");
        break;
    case 0x2508: /* four */
    case 0x2509:
        draw_dashes(rows, vertical, weight, "#.#.#.#.");
        break;
    case 0x250A:
    case 0x250B:
        draw_dashes(rows, vertical, weight, "##..##..##..##..");
        break;
    case 0x254C: /* two */
    case 0x254D:
        draw_dashes(rows, vertical, weight, "###.###.");
        break;
    case 0x254E:
    case 0x254F:
        draw_dashes(rows, vertical, weight, "######..######..");
        break;
    case 0x256D:
    case 0x256E:
    case 0x256F:
    case 0x2570:
        draw_arc(rows, a[0] != NONE, a[1] != NONE);
        break;
    case 0x2571:
        draw_diagonal(rows, true);
        break;
    case 0x2572:
        draw_diagonal(rows, false);
        break;
    case 0x2573:
        draw_diagonal(rows, true);
        draw_diagonal(rows, false);
        break;
    default:
        draw_lines(rows, a[0], a[1], a[2], a[3]);
        break;
    }
}

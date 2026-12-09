#include <stdlib.h>

#include "term.h"
#include "test.h"

static char row_buf[512];

static const char *row(const Term *t, int y) {
    screen_row_text(&t->screen, y, row_buf);
    return row_buf;
}

static void feed(Term *t, const char *bytes) {
    term_feed(t, (const uint8_t *)bytes, strlen(bytes));
}

/* The whole screen as one string, rows separated by '|'. */
static const char *rows(const Term *t) {
    static char all[2048];
    size_t len = 0;
    for (int y = 0; y < t->screen.rows; y++) {
        if (y > 0) {
            all[len++] = '|';
        }
        len += screen_row_text(&t->screen, y, all + len);
    }
    all[len] = '\0';
    return all;
}

/* A 6x5 screen with a different letter on every row, cursor at the top. */
static void init_filled(Term *t) {
    term_init(t, 6, 5);
    feed(t, "aaaaaa\r\nbbbbbb\r\ncccccc\r\ndddddd\r\neeeeee\x1b[H");
}

static void test_cursor_codes(void) {
    Term t;
    term_init(&t, 20, 8);

    /* CHA and HPA: to a column of the same row. */
    feed(&t, "\x1b[3;1H\x1b[8Ga\x1b[5`b\x1b[99Gc\x1b[Gd");
    CHECK_STR(row(&t, 2), "d   b  a           c");
    CHECK(t.screen.cy == 2 && t.screen.cx == 1);
    feed(&t, "\x1b[9G\x1b[`");
    CHECK(t.screen.cy == 2 && t.screen.cx == 0);
    feed(&t, "\x1b[9`\x1b[0G");
    CHECK(t.screen.cy == 2 && t.screen.cx == 0);

    /* VPA: to a row in the same column. */
    feed(&t, "\x1b[3G\x1b[5d1\x1b[d2\x1b[99d3\x1b[0d4");
    CHECK_STR(row(&t, 4), "  1");
    CHECK_STR(row(&t, 0), "   2 4");
    CHECK_STR(row(&t, 7), "    3");
    term_free(&t);

    /* CNL and CPL: to the start of a row below or above. */
    term_init(&t, 20, 8);
    feed(&t, "\x1b[2;7H\x1b[Ea\x1b[2Eb\x1b[99Ec\x1b[Fd\x1b[3Fe\x1b[99Ff\x1b[0Eg");
    CHECK_STR(rows(&t), "f|g|a|e|b||d|c");
    CHECK(t.screen.cy == 1 && t.screen.cx == 1);

    /* HPR and VPR: forward and down, like CUF and CUD. */
    feed(&t, "\x1b[3aA\x1b[2eB\x1b[aC\x1b[eD\x1b[99aE\x1b[99eF");
    CHECK_STR(rows(&t), "f|g   A|a|e    B C|b       D          E||d|c                  F");
    term_free(&t);

    /* All of them cancel a wrap that was owed. */
    static const char *const moves[] = {"\x1b[6G", "\x1b[6`", "\x1b[1d", "\x1b[E", "\x1b[F",
                                        "\x1b[a",  "\x1b[e",  "\x1b[A",  "\x1b[6C", "\x1b[1;6H"};
    for (size_t i = 0; i < sizeof moves / sizeof moves[0]; i++) {
        term_init(&t, 6, 3);
        feed(&t, "abcdef");
        CHECK(t.screen.wrap_pending);
        feed(&t, moves[i]);
        CHECK(!t.screen.wrap_pending);
        term_free(&t);
    }
}

static void test_erase_codes(void) {
    Term t;

    /* ECH: blanks from the cursor on, without moving anything. */
    init_filled(&t);
    feed(&t, "\x1b[2;2H\x1b[X\x1b[3;2H\x1b[3X\x1b[4;5H\x1b[99X\x1b[5;3H\x1b[0X");
    CHECK_STR(rows(&t), "aaaaaa|b bbbb|c   cc|dddd|ee eee");
    CHECK(t.screen.cy == 4 && t.screen.cx == 2);
    term_free(&t);
}

static void test_line_codes(void) {
    Term t;

    /* IL and DL. */
    init_filled(&t);
    feed(&t, "\x1b[2;4H\x1b[L");
    CHECK_STR(rows(&t), "aaaaaa||bbbbbb|cccccc|dddddd");
    CHECK(t.screen.cy == 1 && t.screen.cx == 0);
    feed(&t, "\x1b[2L");
    CHECK_STR(rows(&t), "aaaaaa||||bbbbbb");
    feed(&t, "\x1b[3M");
    CHECK_STR(rows(&t), "aaaaaa|bbbbbb|||");
    feed(&t, "\x1b[1;3H\x1b[M");
    CHECK_STR(rows(&t), "bbbbbb||||");
    CHECK(t.screen.cy == 0 && t.screen.cx == 0);
    feed(&t, "\x1b[0L");
    CHECK_STR(rows(&t), "|bbbbbb|||");
    feed(&t, "\x1b[99M");
    CHECK_STR(rows(&t), "||||");
    term_free(&t);

    /* What vim sends to open a line above the second row of three and type
     * into it, on a screen whose last row is its status line. */
    term_init(&t, 10, 4);
    feed(&t, "one\r\ntwo\r\nthree\r\n-- status");
    feed(&t, "\x1b[1;3r\x1b[2;1H\x1b[L\x1b[1;4r\x1b[2;1Hnew");
    CHECK_STR(rows(&t), "one|new|two|-- status");
    term_free(&t);
}

static void test_scroll_codes(void) {
    Term t;

    /* SU and SD move the whole screen when no region is set. */
    init_filled(&t);
    feed(&t, "\x1b[3;3H\x1b[S");
    CHECK_STR(rows(&t), "bbbbbb|cccccc|dddddd|eeeeee|");
    feed(&t, "\x1b[2T");
    CHECK_STR(rows(&t), "||bbbbbb|cccccc|dddddd");
    feed(&t, "\x1b[0S\x1b[0T");
    CHECK_STR(rows(&t), "||bbbbbb|cccccc|dddddd");
    CHECK(t.screen.cy == 2 && t.screen.cx == 2); /* the cursor stays */
    /* With more than one parameter the letter T means something else. */
    unsigned long skipped = t.skipped_sequences;
    feed(&t, "\x1b[1;1;1;1;1T");
    CHECK(t.skipped_sequences == skipped + 1);
    CHECK_STR(rows(&t), "||bbbbbb|cccccc|dddddd");
    term_free(&t);

    /* DECSTBM: rows 2 to 4 scroll, rows 1 and 5 stay. */
    init_filled(&t);
    feed(&t, "\x1b[3;3H\x1b[2;4r");
    CHECK(t.screen.cy == 0 && t.screen.cx == 0); /* the cursor goes home */
    feed(&t, "\x1b[S");
    CHECK_STR(rows(&t), "aaaaaa|cccccc|dddddd||eeeeee");
    feed(&t, "\x1b[T");
    CHECK_STR(rows(&t), "aaaaaa||cccccc|dddddd|eeeeee");
    /* Output that runs past the region's last row scrolls inside it. */
    feed(&t, "\x1b[4;1H1\r\n2\r\n3");
    CHECK_STR(rows(&t), "aaaaaa|1ddddd|2|3|eeeeee");
    /* CUU and CUD stop at the region's edges; CUP does not. */
    feed(&t, "\x1b[99A");
    CHECK(t.screen.cy == 1);
    feed(&t, "\x1b[99B");
    CHECK(t.screen.cy == 3);
    feed(&t, "\x1b[5;1H");
    CHECK(t.screen.cy == 4);
    feed(&t, "\x1b[99A");
    CHECK(t.screen.cy == 1);
    feed(&t, "\x1b[1;1H\x1b[99B");
    CHECK(t.screen.cy == 3);

    /* Left-out numbers mean the first and the last row. */
    feed(&t, "\x1b[3r");
    CHECK(t.screen.top == 2 && t.screen.bottom == 4);
    feed(&t, "\x1b[;2r");
    CHECK(t.screen.top == 0 && t.screen.bottom == 1);
    feed(&t, "\x1b[2;99r");
    CHECK(t.screen.top == 1 && t.screen.bottom == 4);
    /* A region that is no region is ignored, and the cursor stays. */
    feed(&t, "\x1b[3;3H\x1b[4;4r\x1b[4;2r\x1b[9;12r");
    CHECK(t.screen.top == 1 && t.screen.bottom == 4);
    CHECK(t.screen.cy == 2 && t.screen.cx == 2);
    feed(&t, "\x1b[r");
    CHECK(t.screen.top == 0 && t.screen.bottom == 4);
    CHECK(t.screen.cy == 0 && t.screen.cx == 0);
    /* The private sequence with the same letter is another thing. */
    feed(&t, "\x1b[2;3r\x1b[?1r");
    CHECK(t.screen.top == 1 && t.screen.bottom == 2);
    term_free(&t);

    /* IND, RI and NEL. */
    init_filled(&t);
    feed(&t, "\x1b[2;4r\x1b[2;3H\x1bM");
    CHECK_STR(rows(&t), "aaaaaa||bbbbbb|cccccc|eeeeee");
    CHECK(t.screen.cy == 1 && t.screen.cx == 2);
    feed(&t, "\x1b" "D\x1b" "D1");
    CHECK(t.screen.cy == 3 && t.screen.cx == 3);
    feed(&t, "\x1b" "D2");
    CHECK_STR(rows(&t), "aaaaaa|bbbbbb|cc1ccc|   2|eeeeee");
    feed(&t, "\x1b" "E3");
    CHECK_STR(rows(&t), "aaaaaa|cc1ccc|   2|3|eeeeee");
    feed(&t, "\x1bM\x1bM\x1bM4");
    CHECK_STR(rows(&t), "aaaaaa| 4|cc1ccc|   2|eeeeee");
    term_free(&t);

    /* What less sends to go back one line: to the top, reverse index, the
     * line that comes into view, and its prompt again on the last row. */
    term_init(&t, 8, 4);
    feed(&t, "line 2\r\nline 3\r\nline 4\r\n:");
    feed(&t, "\r\x1b[K\x1b[H\x1bMline 1\x1b[4;1H\x1b[K:");
    CHECK_STR(rows(&t), "line 1|line 2|line 3|:");
    term_free(&t);
}

static void test_saved_cursor_codes(void) {
    Term t;

    /* DECSC and DECRC. */
    term_init(&t, 10, 4);
    feed(&t, "\x1b[2;4H\x1b" "7\x1b[4;1Hstatus\x1b" "8x");
    CHECK_STR(rows(&t), "|   x||status");
    CHECK(t.screen.cy == 1 && t.screen.cx == 4);
    /* The other pair of codes shares the saved place. */
    feed(&t, "\x1b[s\x1b[H\x1b" "8y\x1b" "7\x1b[H\x1b[uz");
    CHECK_STR(rows(&t), "|   xyz||status");
    feed(&t, "\x1b[3;9H\x1b" "7\x1b[H\x1b[u!");
    CHECK_STR(rows(&t), "|   xyz|        !|status");
    /* With numbers these letters are other sequences, not implemented. */
    unsigned long skipped = t.skipped_sequences;
    feed(&t, "\x1b[H\x1b[1;5s\x1b[1u");
    CHECK(t.skipped_sequences == skipped + 2);
    CHECK(t.screen.cy == 0 && t.screen.cx == 0);
    /* So is DECALN, which ends in the same character as DECRC. */
    feed(&t, "\x1b#8");
    CHECK(t.skipped_sequences == skipped + 3);
    CHECK(t.screen.cy == 0 && t.screen.cx == 0);
    term_free(&t);

    /* Restoring when nothing was saved goes to the top left corner. */
    term_init(&t, 10, 4);
    feed(&t, "\x1b[3;3H\x1b" "8x");
    CHECK_STR(rows(&t), "x|||");
    term_free(&t);
}

/* The colours and attributes of every cell, as screen_write_cells puts
 * them, with '|' between the lines. */
static const char *cells(const Term *t) {
    static char all[4096];
    char *buf = NULL;
    size_t len = 0;
    FILE *out = open_memstream(&buf, &len);
    screen_write_cells(&t->screen, out);
    fclose(out);
    snprintf(all, sizeof all, "%s", buf);
    free(buf);
    for (char *c = all; *c; c++) {
        if (*c == '\n') {
            *c = '|';
        }
    }
    return all;
}

/* What the text "x" looks like after the SGR sequence with these numbers,
 * starting from the default style: "fg bg attributes". */
static const char *after_sgr(const char *numbers) {
    static char result[128];
    Term t;
    char fg[16], bg[16], attrs[64];
    term_init(&t, 10, 2);
    feed(&t, "\x1b[");
    feed(&t, numbers);
    feed(&t, "mx");
    sscanf(cells(&t), "1:1-1 fg=%15s bg=%15s %63s", fg, bg, attrs);
    snprintf(result, sizeof result, "%s %s %s", fg, bg, attrs);
    term_free(&t);
    return result;
}

static void test_sgr(void) {
    Term t;

    /* The style in force goes into each cell that is written. */
    term_init(&t, 10, 2);
    feed(&t, "a\x1b[31mb\x1b[44mc\x1b[1md\x1b[me");
    CHECK_STR(cells(&t), "1:1-1    fg=default bg=default - \"a\"|"
                         "1:2-2    fg=1       bg=default - \"b\"|"
                         "1:3-3    fg=1       bg=4       - \"c\"|"
                         "1:4-4    fg=1       bg=4       bold \"d\"|"
                         "1:5-5    fg=default bg=default - \"e\"|");
    CHECK_STR(row(&t, 0), "abcde");
    term_free(&t);

    /* The sixteen colours, text and background. */
    CHECK_STR(after_sgr("30"), "0 default -");
    CHECK_STR(after_sgr("37"), "7 default -");
    CHECK_STR(after_sgr("90"), "8 default -");
    CHECK_STR(after_sgr("97"), "15 default -");
    CHECK_STR(after_sgr("40"), "default 0 -");
    CHECK_STR(after_sgr("47"), "default 7 -");
    CHECK_STR(after_sgr("100"), "default 8 -");
    CHECK_STR(after_sgr("107"), "default 15 -");
    CHECK_STR(after_sgr("35;46"), "5 6 -");
    /* 39 and 49 go back to the default of each, 0 and nothing to both. */
    CHECK_STR(after_sgr("35;46;39"), "default 6 -");
    CHECK_STR(after_sgr("35;46;49"), "5 default -");
    CHECK_STR(after_sgr("35;46;1;0"), "default default -");
    CHECK_STR(after_sgr("35;46;1;"), "default default -");
    CHECK_STR(after_sgr(";35"), "5 default -");
    CHECK_STR(after_sgr(""), "default default -");

    /* The palette of 256. */
    CHECK_STR(after_sgr("38;5;0"), "0 default -");
    CHECK_STR(after_sgr("38;5;196"), "196 default -");
    CHECK_STR(after_sgr("48;5;255"), "default 255 -");
    CHECK_STR(after_sgr("38;5;208;48;5;17"), "208 17 -");
    CHECK_STR(after_sgr("38:5:208"), "208 default -");
    CHECK_STR(after_sgr("48:5:17"), "default 17 -");
    /* Red, green and blue. */
    CHECK_STR(after_sgr("38;2;255;128;0"), "#ff8000 default -");
    CHECK_STR(after_sgr("48;2;1;2;3"), "default #010203 -");
    CHECK_STR(after_sgr("38;2;0;0;0"), "#000000 default -");
    CHECK_STR(after_sgr("38:2:255:128:0"), "#ff8000 default -");
    CHECK_STR(after_sgr("38:2::255:128:0"), "#ff8000 default -");
    CHECK_STR(after_sgr("38:2:9:255:128:0"), "#ff8000 default -");
    CHECK_STR(after_sgr("48:2::1:2:3"), "default #010203 -");
    /* A colour takes exactly its own numbers; what follows is read on. */
    CHECK_STR(after_sgr("38;5;1;4"), "1 default underline");
    CHECK_STR(after_sgr("1;38;2;1;2;3;4;48;5;9;7"), "#010203 9 bold,underline,reverse");
    CHECK_STR(after_sgr("38:5:1;4"), "1 default underline");
    CHECK_STR(after_sgr("38:2::1:2:3;4"), "#010203 default underline");
    CHECK_STR(after_sgr("38;5;1;48;5;2;38;5;3"), "3 2 -");
    /* A colour that is cut short, out of range or of no known kind sets
     * nothing, and takes nothing more than is its own. */
    CHECK_STR(after_sgr("31;38;5"), "1 default -");
    CHECK_STR(after_sgr("31;38;2;1;2"), "1 default -");
    CHECK_STR(after_sgr("31;38;5;256"), "1 default -");
    CHECK_STR(after_sgr("31;38;5;256;4"), "1 default underline");
    CHECK_STR(after_sgr("31;38;2;256;0;0"), "1 default -");
    CHECK_STR(after_sgr("31;38;2;0;0;999;4"), "1 default underline");
    CHECK_STR(after_sgr("31;38:5"), "1 default -");
    CHECK_STR(after_sgr("31;38:5;4"), "1 default underline");
    CHECK_STR(after_sgr("31;38:2:1:2;4"), "1 default underline");
    CHECK_STR(after_sgr("31;38:9:1:2:3;4"), "1 default underline");
    CHECK_STR(after_sgr("31;38"), "1 default -");
    CHECK_STR(after_sgr("31;38;4"), "1 default underline");
    CHECK_STR(after_sgr("38;5;;4"), "0 default underline"); /* left out means 0 */

    /* Attributes, and the codes that end them. */
    CHECK_STR(after_sgr("1"), "default default bold");
    CHECK_STR(after_sgr("2"), "default default dim");
    CHECK_STR(after_sgr("3"), "default default italic");
    CHECK_STR(after_sgr("4"), "default default underline");
    CHECK_STR(after_sgr("7"), "default default reverse");
    CHECK_STR(after_sgr("1;2;3;4;7"), "default default bold,dim,italic,underline,reverse");
    CHECK_STR(after_sgr("1;2;3;4;7;22"), "default default italic,underline,reverse");
    CHECK_STR(after_sgr("1;2;3;4;7;23"), "default default bold,dim,underline,reverse");
    CHECK_STR(after_sgr("1;2;3;4;7;24"), "default default bold,dim,italic,reverse");
    CHECK_STR(after_sgr("1;2;3;4;7;27"), "default default bold,dim,italic,underline");
    CHECK_STR(after_sgr("1;2;3;4;7;22;23;24;27"), "default default -");
    CHECK_STR(after_sgr("31;1;39"), "default default bold"); /* colours and attributes apart */
    CHECK_STR(after_sgr("1;31;22"), "1 default -");
    /* Underline with a colon: 4:0 is off, any other kind is on. 21 is the
     * double underline. */
    CHECK_STR(after_sgr("4:3"), "default default underline");
    CHECK_STR(after_sgr("4:1;1"), "default default bold,underline");
    CHECK_STR(after_sgr("4;4:0"), "default default -");
    CHECK_STR(after_sgr("21"), "default default underline");
    CHECK_STR(after_sgr("21;24"), "default default -");
    /* Numbers that mean nothing here are passed over, the rest still
     * counts: blink, hidden, struck out, overlined, a font. */
    CHECK_STR(after_sgr("5;1;8;9;53;11;31"), "1 default bold");
    CHECK_STR(after_sgr("1:2:3;31"), "1 default -");
    CHECK_STR(after_sgr("58:2::1:2:3;31"), "1 default -");
    CHECK_STR(after_sgr("999;31"), "1 default -");

    /* With a marker in front the letter m means something else. */
    term_init(&t, 10, 2);
    feed(&t, "\x1b[31m\x1b[>4;2m\x1b[?4m\x1b[1 mx");
    CHECK_STR(cells(&t), "1:1-1    fg=1       bg=default - \"x\"|");
    CHECK(t.skipped_sequences == 3);
    term_free(&t);

    /* The style stays in force across lines, wrapping and cursor movement. */
    term_init(&t, 4, 3);
    feed(&t, "\x1b[1;32mabcdef\x1b[3;2Hg");
    CHECK_STR(cells(&t), "1:1-4    fg=2       bg=default bold \"abcd\"|"
                         "2:1-2    fg=2       bg=default bold \"ef\"|"
                         "3:1-1    fg=default bg=default - \" \"|"
                         "3:2-2    fg=2       bg=default bold \"g\"|");
    term_free(&t);

    /* It is saved and restored with the cursor, by both pairs of codes. */
    term_init(&t, 10, 2);
    feed(&t, "\x1b[3;34m\x1b" "7\x1b[0;41m\x1b[1;3Ha\x1b" "8b");
    feed(&t, "\x1b[m\x1b[4G\x1b[s\x1b[7m\x1b[1;6Hc\x1b[ud");
    CHECK_STR(cells(&t), "1:1-1    fg=4       bg=default italic \"b\"|"
                         "1:2-2    fg=default bg=default - \" \"|"
                         "1:3-3    fg=default bg=1       - \"a\"|"
                         "1:4-5    fg=default bg=default - \"d \"|"
                         "1:6-6    fg=default bg=default reverse \"c\"|");
    term_free(&t);
}

/* Erased cells, and blank cells that come in, take the background colour
 * in force and none of the rest. */
static void test_background_erase(void) {
    Term t;

    term_init(&t, 6, 4);
    feed(&t, "abcdef\r\nabcdef\r\nabcdef\r\nabcdef");
    feed(&t, "\x1b[1;4;7;33;44m");
    feed(&t, "\x1b[1;3H\x1b[K");      /* EL */
    feed(&t, "\x1b[2;3H\x1b[2X");     /* ECH */
    feed(&t, "\x1b[3;3H\x1b[2P");     /* DCH */
    feed(&t, "\x1b[4;3H\x1b[2@");     /* ICH */
    CHECK_STR(cells(&t), "1:1-2    fg=default bg=default - \"ab\"|"
                         "1:3-6    fg=default bg=4       - \"    \"|"
                         "2:1-2    fg=default bg=default - \"ab\"|"
                         "2:3-4    fg=default bg=4       - \"  \"|"
                         "2:5-6    fg=default bg=default - \"ef\"|"
                         "3:1-4    fg=default bg=default - \"abef\"|"
                         "3:5-6    fg=default bg=4       - \"  \"|"
                         "4:1-2    fg=default bg=default - \"ab\"|"
                         "4:3-4    fg=default bg=4       - \"  \"|"
                         "4:5-6    fg=default bg=default - \"cd\"|");
    feed(&t, "\x1b[41m\x1b[2;2H\x1b[1K"); /* EL to the left */
    feed(&t, "\x1b[42m\x1b[3;2H\x1b[J");  /* ED to the end */
    CHECK_STR(cells(&t), "1:1-2    fg=default bg=default - \"ab\"|"
                         "1:3-6    fg=default bg=4       - \"    \"|"
                         "2:1-2    fg=default bg=1       - \"  \"|"
                         "2:3-4    fg=default bg=4       - \"  \"|"
                         "2:5-6    fg=default bg=default - \"ef\"|"
                         "3:1-1    fg=default bg=default - \"a\"|"
                         "3:2-6    fg=default bg=2       - \"     \"|"
                         "4:1-6    fg=default bg=2       - \"      \"|");
    feed(&t, "\x1b[45m\x1b[2J");
    CHECK_STR(cells(&t), "1:1-6    fg=default bg=5       - \"      \"|"
                         "2:1-6    fg=default bg=5       - \"      \"|"
                         "3:1-6    fg=default bg=5       - \"      \"|"
                         "4:1-6    fg=default bg=5       - \"      \"|");
    /* With the default background again, erasing leaves nothing behind. */
    feed(&t, "\x1b[49m\x1b[2J");
    CHECK_STR(cells(&t), "");
    term_free(&t);

    /* Lines: IL, DL, SU, SD, RI, and the line a line feed scrolls in. */
    term_init(&t, 2, 6);
    feed(&t, "a\r\nb\r\nc\r\nd\r\ne\r\nf");
    feed(&t, "\x1b[41m\x1b[2;1H\x1b[L"); /* a - b c d e */
    feed(&t, "\x1b[42m\x1b[4;1H\x1b[M"); /* a - b d e - */
    feed(&t, "\x1b[43m\x1b[S");          /* - b d e - - */
    feed(&t, "\x1b[44m\x1b[T");          /* - - b d e - */
    feed(&t, "\x1b[45m\x1b[H\x1bM");     /* - - - b d e */
    feed(&t, "\x1b[46m\x1b[6;1H\n");     /* - - b d e - */
    CHECK_STR(cells(&t), "1:1-2    fg=default bg=4       - \"  \"|"
                         "2:1-2    fg=default bg=1       - \"  \"|"
                         "3:1-1    fg=default bg=default - \"b\"|"
                         "4:1-1    fg=default bg=default - \"d\"|"
                         "5:1-1    fg=default bg=default - \"e\"|"
                         "6:1-2    fg=default bg=6       - \"  \"|");
    term_free(&t);

    /* Cells a larger window adds are in the default colours. */
    term_init(&t, 2, 1);
    feed(&t, "\x1b[41m\x1b[2J");
    term_resize(&t, 4, 2);
    CHECK_STR(cells(&t), "1:1-2    fg=default bg=1       - \"  \"|");
    term_free(&t);
}

/* REP: the character just printed, again. */
static void test_rep(void) {
    Term t;

    term_init(&t, 12, 3);
    feed(&t, "a\x1b[3b");
    CHECK_STR(row(&t, 0), "aaaa");
    CHECK(t.screen.cx == 4);
    /* No number or 0 is once; and it can be repeated again. */
    feed(&t, "x\x1b[b\x1b[0b\x1b[2b");
    CHECK_STR(row(&t, 0), "aaaaxxxxx");
    /* Any character, not only ASCII. */
    feed(&t, "\r\n\xc3\xa9\x1b[2b\xe2\x82\xac\x1b[b");
    CHECK_STR(row(&t, 1), "\xc3\xa9\xc3\xa9\xc3\xa9\xe2\x82\xac\xe2\x82\xac");
    term_free(&t);

    /* The copies are written like typed characters: in the style in force,
     * wrapping at the right edge, scrolling at the bottom. */
    term_init(&t, 4, 2);
    feed(&t, "\x1b[1;31mab\x1b[4b");
    CHECK_STR(rows(&t), "abbb|bb");
    CHECK(t.screen.lines[0].wrapped);
    CHECK_STR(cells(&t), "1:1-4    fg=1       bg=default bold \"abbb\"|"
                         "2:1-2    fg=1       bg=default bold \"bb\"|");
    feed(&t, "\x1b[4b");
    CHECK_STR(rows(&t), "bbbb|bb");
    /* A count far larger than the screen is carried out, up to the 65535
     * that is the largest number a sequence can carry: 6 are there, and
     * 65541 characters end one past a full row. */
    feed(&t, "\x1b[99999b");
    CHECK_STR(rows(&t), "bbbb|b");
    CHECK(t.screen.cy == 1 && t.screen.cx == 1);
    term_free(&t);

    /* Only what was printed last can be repeated: after a control character
     * or any other sequence there is nothing to repeat. */
    static const char *const between[] = {
        "\r", "\n", "\b", "\t", "\a", "\x1b[C", "\x1b[1;5H", "\x1b[m", "\x1b[31m", "\x1b[K",
        "\x1b" "7", "\x1b" "M", "\x1b(B", "\x1b]0;title\x07", "\x1b[?25l", "\x1b[5z",
    };
    for (size_t i = 0; i < sizeof between / sizeof between[0]; i++) {
        term_init(&t, 12, 3);
        feed(&t, "\x1b[2;3Hq");
        feed(&t, between[i]);
        feed(&t, "\x1b[6b");
        if (strcmp(rows(&t), "|  q|") != 0) {
            fprintf(stderr, "REP repeated after sequence %zu\n", i);
        }
        CHECK_STR(rows(&t), "|  q|");
        term_free(&t);
    }
    /* Nor is there at the very start. */
    term_init(&t, 12, 3);
    feed(&t, "\x1b[6b");
    CHECK_STR(rows(&t), "||");
    CHECK(t.screen.cx == 0 && t.skipped_sequences == 0);
    /* With a marker or an intermediate character the letter b is something
     * else, and nothing is repeated after it either. */
    feed(&t, "q\x1b[?3b\x1b[3b");
    CHECK_STR(rows(&t), "q||");
    feed(&t, "r\x1b[3 b\x1b[3b");
    CHECK_STR(rows(&t), "qr||");
    CHECK(t.skipped_sequences == 2);
    term_free(&t);
}

static char replies[256];

static void on_reply(void *ctx, const char *data, size_t len) {
    (void)ctx;
    size_t used = strlen(replies);
    if (used + len < sizeof replies) {
        memcpy(replies + used, data, len);
        replies[used + len] = '\0';
    }
}

/* Questions the program asks the terminal, and what goes back to it. */
static void test_replies(void) {
    Term t;
    term_init(&t, 12, 3);
    t.reply = on_reply;
    t.default_fg = 0xd8d8d8;
    t.default_bg = 0x161616;
    feed(&t, "one\r\ntw");

    /* The background colour, asked with BEL and with ST at the end: the
     * answer ends the same way. */
    replies[0] = '\0';
    feed(&t, "\x1b]11;?\x07");
    CHECK_STR(replies, "\x1b]11;rgb:1616/1616/1616\x07");
    replies[0] = '\0';
    feed(&t, "\x1b]11;?\x1b\\");
    CHECK_STR(replies, "\x1b]11;rgb:1616/1616/1616\x1b\\");
    /* The text colour. */
    replies[0] = '\0';
    feed(&t, "\x1b]10;?\x07");
    CHECK_STR(replies, "\x1b]10;rgb:d8d8/d8d8/d8d8\x07");
    /* Each of red, green and blue is its two digits twice. */
    t.default_bg = 0x0080ff;
    replies[0] = '\0';
    feed(&t, "\x1b]11;?\x1b\\");
    CHECK_STR(replies, "\x1b]11;rgb:0000/8080/ffff\x1b\\");
    /* A question is not counted as skipped, and leaves the screen alone. */
    CHECK(t.skipped_sequences == 0);
    feed(&t, "o");
    CHECK_STR(rows(&t), "one|two|");

    /* One answer however the question is cut into reads. */
    replies[0] = '\0';
    feed(&t, "\x1b");
    feed(&t, "]");
    feed(&t, "1");
    feed(&t, "1;");
    feed(&t, "?");
    CHECK_STR(replies, "");
    feed(&t, "\x07");
    CHECK_STR(replies, "\x1b]11;rgb:0000/8080/ffff\x07");

    /* What is not exactly one of the two questions gets no answer:
     * setting a colour, other colours, two questions in one. */
    replies[0] = '\0';
    feed(&t, "\x1b]11;#000000\x07\x1b]11;rgb:00/00/00\x07\x1b]12;?\x07\x1b]4;1;?\x07");
    feed(&t, "\x1b]11\x07\x1b]11;\x07\x1b]11;?;?\x07\x1b]10;?;?\x07\x1b]110\x07\x1b]111;?\x07");
    feed(&t, "\x1b]0;11;?\x07\x1b];?\x07");
    CHECK_STR(replies, "");
    CHECK(t.skipped_sequences == 12);
    CHECK_STR(rows(&t), "one|two|");

    /* A question that never ends is not answered when it is given up. */
    feed(&t, "\x1b]11;?");
    CHECK(term_give_up_string(&t));
    CHECK_STR(replies, "");
    CHECK_STR(rows(&t), "one|two11;?|");
    term_free(&t);

    /* With nowhere to send it, the answer is dropped. */
    term_init(&t, 12, 3);
    feed(&t, "\x1b]11;?\x07ok");
    CHECK_STR(rows(&t), "ok||");
    CHECK(t.skipped_sequences == 0);
    term_free(&t);
}

/* One stream that uses every sequence acted on, mixed with ones that are
 * not, with text, control characters and UTF-8, on a screen of 12x8. Each
 * line is one step; MIXED_SCREEN is what must be on the screen at the end. */
static const char mixed[] =
    "junk\x1b[2J\x1b[3J\x1b[H"
    "one\r\ntwo\r\nthree\r\nfour\r\nfive\r\nsix\r\nseven\r\neight"
    "\x1b[1;31m\x1b]0;a title\x07\x1b]2;another\x1b\\\x1bP1$r\x1b\\\x1b[?1049h\x1b(B\x1b=\x1b[>c"
    "\x1b[2 q\x1b[38:2::1:2:3m"
    "\x1b[2;7r"                             /* rows 2 to 7 scroll */
    "\x1b[3;2H\x1b[2L"                      /* six and seven drop out */
    "\x1b[4;1H\x1b[M"
    "\x1b[S"                                /* two goes */
    "\x1b[2T"
    "\x1b[2;1H\xc3\xa9\xe2\x82\xac"
    "\x1b[3Babc"                            /* three -> thabc */
    "\x1b[2A\x1b[4C+"
    "\x1b[2D\x1b[@"
    "\x1b[3Gin"
    "\x1b[6;1f\x1b[2P"                      /* four -> ur */
    "\x1b[7;2H\x1b[1K\x1b[4`\x1b[X"         /* five -> "  v" */
    "\x1b[6dZ"
    "\x1b[2E2"                              /* stops at row 7, the region's last */
    "\x1b[Fp"
    "\x1b[3an"
    "\x1b[er"
    "\x1b" "7"
    "\x1b[7;1H\r\nx\x1b" "Dy\x1b" "Ez"      /* the region scrolls three times */
    "\x1b[2;1H\x1bMri"                      /* and back once: z drops out */
    "\x1b[6;3H\x1b[2Kk"
    "\x1b" "8S"
    "\x1b[s\x1b[8;3H\x1b[K\x1b[u!"
    "\x1b[1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17;18;19;20;21;22;23;24;25;26;27;28;29;30;31;"
    "32;33;34m\x1b[?25l"
    "\x1b[1;2H\x1b[1J"
    "\x1b[8;2H\x1b[J"
    "\x1b[r\x1b[99;99H\x1b[2Dend";
#define MIXED_SCREEN "  e|ri|thabc|pr Zn|2 v  r|  k| y    S!|e        end"

/* The screen, the cursor and the scroll region, to compare two terminals. */
static const char *state(const Term *t) {
    static char buf[4096];
    const Screen *s = &t->screen;
    int len = snprintf(buf, sizeof buf, "%d,%d %d %d-%d %lu ", s->cx, s->cy, s->wrap_pending,
                       s->top, s->bottom, t->skipped_sequences);
    snprintf(buf + len, sizeof buf - (size_t)len, "%s", rows(t));
    return buf;
}

/* Where the shell's output is cut into separate reads must make no
 * difference: a sequence can arrive in any number of pieces. */
static void test_split_reads(void) {
    static char whole[4096];
    size_t len = sizeof mixed - 1;
    const uint8_t *bytes = (const uint8_t *)mixed;
    Term t;

    term_init(&t, 12, 8);
    term_feed(&t, bytes, len);
    snprintf(whole, sizeof whole, "%s", state(&t));
    CHECK_STR(rows(&t), MIXED_SCREEN);
    CHECK(t.screen.cx == 11 && t.screen.cy == 7 && t.screen.wrap_pending);
    CHECK(t.screen.top == 0 && t.screen.bottom == 7);
    term_free(&t);

    /* One byte at a time. */
    term_init(&t, 12, 8);
    for (size_t i = 0; i < len; i++) {
        term_feed(&t, bytes + i, 1);
    }
    CHECK_STR(state(&t), whole);
    term_free(&t);

    /* Cut in two at every place, and into pieces of every length. */
    int differ = 0;
    for (size_t cut = 1; cut < len; cut++) {
        term_init(&t, 12, 8);
        term_feed(&t, bytes, cut);
        term_feed(&t, bytes + cut, len - cut);
        differ += strcmp(state(&t), whole) != 0;
        term_free(&t);

        term_init(&t, 12, 8);
        for (size_t at = 0; at < len; at += cut) {
            term_feed(&t, bytes + at, len - at < cut ? len - at : cut);
        }
        differ += strcmp(state(&t), whole) != 0;
        term_free(&t);
    }
    CHECK(differ == 0);

    /* Half a sequence changes nothing until the rest arrives. */
    term_init(&t, 10, 3);
    feed(&t, "ab\x1b");
    CHECK_STR(rows(&t), "ab||");
    feed(&t, "[");
    feed(&t, "2");
    feed(&t, ";");
    CHECK_STR(rows(&t), "ab||");
    CHECK(t.screen.cy == 0 && t.screen.cx == 2);
    feed(&t, "5");
    feed(&t, "Hc");
    CHECK_STR(rows(&t), "ab|    c|");
    term_free(&t);
}

/* Sequences that are not acted on leave the screen and the cursor alone,
 * whatever they look like, and what follows them is read normally. */
static void test_unknown_ignored(void) {
    static const char *const unknown[] = {
        "\x1b[?1049h", "\x1b[?25l", "\x1b[?1;2c", "\x1b[>0;276;0c", "\x1b[=1c", "\x1b[<0;1;1M",
        "\x1b[?12h", "\x1b[>4;2m", "\x1b[?1004h", "\x1b[4h", "\x1b[20l",
        "\x1b[6n", "\x1b[c", "\x1b[!p", "\x1b[2 q", "\x1b[?2004h", "\x1b[3g", "\x1b[5I",
        "\x1b[2Z", "\x1b[?5h", "\x1b[1;2;3;4;5T", "\x1b[1;5s", "\x1b[?1r", "\x1b[?1s",
        "\x1b[1$}", "\x1b[1;2'z", "\x1b[99999;99999;99999x", "\x1b[;;;;;;;;y", "\x1b[z",
        "\x1b[1?2A", "\x1b[1 2A", "\x1b[1;2;3;4;5;6;7;8;9;10;11;12;13;14;15;16;17;18;19;20;"
        "21;22;23;24;25;26;27;28;29;30;31;32;33;34H",
        "\x1b" "c", "\x1b=", "\x1b>", "\x1b" "H", "\x1b" "N", "\x1b" "O", "\x1b" "Z", "\x1b#8",
        "\x1b(0", "\x1b)B", "\x1b*A", "\x1b+B", "\x1b%G", "\x1b 7", "\x1b#7", "\x1b(8",
        "\x1b]0;title\x07", "\x1b]2;title\x1b\\", "\x1b]52;c;aGk=\x07", "\x1b]\x07",
        "\x1b]4;1;rgb:ff/00/00\x1b\\", "\x1bP+q544e\x1b\\", "\x1bP1$r0m\x1b\\",
        "\x1b_application\x1b\\", "\x1b^private\x1b\\", "\x1bXstring\x1b\\",
    };
    for (size_t i = 0; i < sizeof unknown / sizeof unknown[0]; i++) {
        Term t;
        term_init(&t, 12, 3);
        feed(&t, "one\r\ntwo\r\n\x1b[2;2H");
        feed(&t, unknown[i]);
        feed(&t, "X");
        /* Strings other than OSC, and sequences that break the rules, are
         * not even counted. */
        if (strcmp(rows(&t), "one|tXo|") != 0 || t.screen.cx != 2 || t.screen.cy != 1 ||
            t.skipped_sequences > 1) {
            fprintf(stderr, "sequence %zu of the unknown ones changed something\n", i);
            CHECK_STR(rows(&t), "one|tXo|");
            CHECK(t.screen.cx == 2 && t.screen.cy == 1);
            CHECK(t.skipped_sequences <= 1);
        } else {
            CHECK(true);
        }
        term_free(&t);
    }
}

void test_term(void) {
    Term t;

    test_cursor_codes();
    test_erase_codes();
    test_line_codes();
    test_scroll_codes();
    test_saved_cursor_codes();
    test_sgr();
    test_background_erase();
    test_rep();
    test_replies();
    test_split_reads();
    test_unknown_ignored();

    term_init(&t, 20, 3);
    feed(&t, "hello\r\nworld");
    CHECK_STR(row(&t, 0), "hello");
    CHECK_STR(row(&t, 1), "world");
    CHECK(t.screen.cx == 5 && t.screen.cy == 1);

    /* A bare line feed goes straight down. */
    feed(&t, "\n!");
    CHECK_STR(row(&t, 2), "     !");
    term_free(&t);

    /* What a shell sends to rub out a character: back, blank, back. */
    term_init(&t, 20, 3);
    feed(&t, "$ lz\b \bs");
    CHECK_STR(row(&t, 0), "$ ls");
    feed(&t, "\ta\tb");
    CHECK_STR(row(&t, 0), "$ ls    a       b");
    term_free(&t);

    /* Output past the last row pushes the top row off. */
    term_init(&t, 20, 3);
    feed(&t, "1\r\n2\r\n3\r\n4\r\n");
    CHECK_STR(row(&t, 0), "3");
    CHECK_STR(row(&t, 1), "4");
    CHECK_STR(row(&t, 2), "");
    CHECK(t.screen.cy == 2 && t.screen.cx == 0);
    term_free(&t);

    /* Escape sequences that are not acted on yet must not show up as text
     * or swallow the text around them. */
    term_init(&t, 20, 3);
    feed(&t, "\x1b[?12hred\x1b[?12l \x1b]0;title\x07ok\x1b(B\x1b[?2004h\a!");
    CHECK_STR(row(&t, 0), "red ok!");
    CHECK(t.skipped_sequences == 5);
    /* Nor may a private or decorated sequence be taken for a plain one. */
    feed(&t, "\x1b[?1K\x1b[>2J\x1b[1 @\x1b[5J\x1b[7K");
    CHECK_STR(row(&t, 0), "red ok!");
    CHECK(t.skipped_sequences == 10);
    term_free(&t);

    /* Cursor movement: up, down, forward, back, and to a row and column. */
    term_init(&t, 20, 5);
    feed(&t, "\x1b[3;5Hx");
    CHECK(t.screen.cy == 2 && t.screen.cx == 5);
    feed(&t, "\x1b[A\x1b[2Cy\x1b[2B\x1b[4Dz\x1b[0Aw");
    CHECK_STR(row(&t, 1), "       y");
    CHECK_STR(row(&t, 3), "    z");
    CHECK_STR(row(&t, 2), "    xw");
    CHECK(t.screen.cy == 2 && t.screen.cx == 6); /* a count of 0 means 1 */
    feed(&t, "\x1b[H1\x1b[;4H4\x1b[2f2\x1b[99;99H9\x1b[99A\x1b[99D0");
    CHECK_STR(row(&t, 0), "0  4");
    CHECK_STR(row(&t, 1), "2      y");
    CHECK_STR(row(&t, 4), "                   9");
    term_free(&t);

    /* Erasing in the line and in the display. */
    term_init(&t, 10, 3);
    feed(&t, "0123456789\r\nabcdefghij\r\nABCDEFGHIJ");
    feed(&t, "\x1b[2;4H\x1b[K");
    CHECK_STR(row(&t, 1), "abc");
    feed(&t, "\x1b[3;4H\x1b[1K");
    CHECK_STR(row(&t, 2), "    EFGHIJ");
    feed(&t, "\x1b[1;4H\x1b[2K");
    CHECK_STR(row(&t, 0), "");
    feed(&t, "\x1b[2;2H\x1b[J");
    CHECK_STR(row(&t, 1), "a");
    CHECK_STR(row(&t, 2), "");
    feed(&t, "xyz\x1b[3;1Hlast\x1b[2;3H\x1b[1J");
    CHECK_STR(row(&t, 1), "   z");
    CHECK_STR(row(&t, 2), "last");
    feed(&t, "\x1b[3J");
    CHECK_STR(row(&t, 2), "last"); /* only what has scrolled off, which is nothing yet */
    feed(&t, "\x1b[2J");
    CHECK_STR(row(&t, 1), "");
    CHECK_STR(row(&t, 2), "");
    CHECK(t.screen.cy == 1 && t.screen.cx == 2);
    term_free(&t);

    /* Inserting and deleting characters. */
    term_init(&t, 10, 2);
    feed(&t, "abcdef\x1b[1;3H\x1b[2P");
    CHECK_STR(row(&t, 0), "abef");
    feed(&t, "\x1b[@C");
    CHECK_STR(row(&t, 0), "abCef");
    feed(&t, "\x1b[3@");
    CHECK_STR(row(&t, 0), "abC   ef");
    feed(&t, "\x1b[P");
    CHECK_STR(row(&t, 0), "abC  ef");
    term_free(&t);

    /* What bash sends when a character is deleted from the middle of a line
     * that wraps: redraw the rest, clear what is left over, go back up. */
    term_init(&t, 10, 3);
    feed(&t, "$ abcdefghijkl");
    CHECK_STR(row(&t, 0), "$ abcdefgh");
    CHECK_STR(row(&t, 1), "ijkl");
    feed(&t, "\x1b[A\r\x1b[C\x1b[C\x1b[Pbcdefghi\r\njkl\x1b[K\x1b[A\r\x1b[C\x1b[C");
    CHECK_STR(row(&t, 0), "$ bcdefghi");
    CHECK_STR(row(&t, 1), "jkl");
    CHECK(t.screen.cy == 0 && t.screen.cx == 2);
    term_free(&t);

    /* What the kernel sends when a typed character is rubbed out, across a
     * wrap and at an exactly full row. */
    term_init(&t, 10, 3);
    feed(&t, "$ 12345678ab\b \b\b \b\b \b\b \b");
    CHECK_STR(row(&t, 0), "$ 123456");
    CHECK_STR(row(&t, 1), "");
    CHECK(t.screen.cy == 0 && t.screen.cx == 8);
    feed(&t, "78\b \b");
    CHECK_STR(row(&t, 0), "$ 1234567");
    CHECK(t.screen.cy == 0 && t.screen.cx == 9);
    term_free(&t);

    /* An unterminated string hides the prompt after it until it is given up. */
    term_init(&t, 20, 3);
    CHECK(!term_give_up_string(&t));
    feed(&t, "$ cat x\r\n\x1b]0;oops$ ");
    CHECK_STR(row(&t, 1), "");
    CHECK(term_give_up_string(&t));
    CHECK_STR(row(&t, 1), "0;oops$");
    CHECK(t.screen.cy == 1 && t.screen.cx == 8);
    CHECK(!term_give_up_string(&t));
    term_free(&t);

    /* One character per cell, whatever its length in bytes. */
    term_init(&t, 20, 3);
    feed(&t, "na\xc3\xafve \xe2\x82\xac" "5");
    CHECK_STR(row(&t, 0), "na\xc3\xafve \xe2\x82\xac" "5");
    CHECK(t.screen.cx == 8);

    term_resize(&t, 4, 2);
    CHECK(t.screen.cols == 4 && t.screen.rows == 2);
    CHECK_STR(row(&t, 0), "na\xc3\xafv");
    term_free(&t);
}

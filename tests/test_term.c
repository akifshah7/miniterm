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

void test_term(void) {
    Term t;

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
    feed(&t, "\x1b[1;31mred\x1b[0m \x1b]0;title\x07ok\x1b(B\x1b[?2004h\a!");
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

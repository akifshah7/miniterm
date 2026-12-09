#include <stdlib.h>

#include "screen.h"
#include "test.h"

static char row_buf[512];

static const char *row(const Screen *s, int y) {
    screen_row_text(s, y, row_buf);
    return row_buf;
}

static void put_text(Screen *s, const char *text) {
    for (; *text; text++) {
        screen_put(s, (unsigned char)*text);
    }
}

static void test_wrap(void) {
    Screen s;
    screen_init(&s, 5, 3);

    /* Filling the last column leaves the cursor on it, with the wrap owed. */
    put_text(&s, "abcde");
    CHECK_STR(row(&s, 0), "abcde");
    CHECK(s.cx == 4 && s.cy == 0 && s.wrap_pending);
    CHECK(!s.lines[0].wrapped);

    /* The next character pays it. */
    put_text(&s, "f");
    CHECK_STR(row(&s, 1), "f");
    CHECK(s.cx == 1 && s.cy == 1 && !s.wrap_pending);
    CHECK(s.lines[0].wrapped && !s.lines[1].wrapped);

    /* A carriage return instead cancels it. */
    screen_carriage_return(&s);
    put_text(&s, "12345");
    screen_carriage_return(&s);
    put_text(&s, "X");
    CHECK_STR(row(&s, 1), "X2345");
    CHECK(s.cy == 1);

    /* So does a backspace: the cursor was still showing on the last column,
     * and that is where it now is for real. */
    screen_carriage_return(&s);
    put_text(&s, "12345");
    screen_backspace(&s);
    CHECK(s.cx == 4 && s.cy == 1 && !s.wrap_pending);
    screen_backspace(&s);
    CHECK(s.cx == 3);
    screen_free(&s);
}

/* What the kernel sends to rub out one typed character. */
static void rub_out(Screen *s, int times) {
    while (times-- > 0) {
        screen_backspace(s);
        screen_put(s, ' ');
        screen_backspace(s);
    }
}

static void test_erase_across_wrap(void) {
    Screen s;
    screen_init(&s, 5, 4);

    /* Twelve characters on three rows. */
    put_text(&s, "abcdefghijkl");
    CHECK_STR(row(&s, 0), "abcde");
    CHECK_STR(row(&s, 1), "fghij");
    CHECK_STR(row(&s, 2), "kl");
    CHECK(s.lines[0].wrapped && s.lines[1].wrapped && !s.lines[2].wrapped);

    /* Rubbing out the two on the last row ends at its left edge. */
    rub_out(&s, 2);
    CHECK_STR(row(&s, 2), "");
    CHECK(s.cx == 0 && s.cy == 2);

    /* The next one is on the row above: the cursor goes back up for it and
     * ends on the cell it emptied. */
    rub_out(&s, 1);
    CHECK_STR(row(&s, 1), "fghi");
    CHECK(s.cx == 4 && s.cy == 1 && !s.wrap_pending);
    CHECK(!s.lines[1].wrapped && s.lines[0].wrapped);

    /* On through that row and over the next wrap. */
    rub_out(&s, 6);
    CHECK_STR(row(&s, 0), "abc");
    CHECK_STR(row(&s, 1), "");
    CHECK(s.cx == 3 && s.cy == 0);
    CHECK(!s.lines[0].wrapped);

    /* Typing again wraps again, on the same rows as before. */
    put_text(&s, "DEFGH");
    CHECK_STR(row(&s, 0), "abcDE");
    CHECK_STR(row(&s, 1), "FGH");
    CHECK(s.lines[0].wrapped && s.cx == 3 && s.cy == 1);

    /* Back to the left edge of the second row; the first is untouched. */
    rub_out(&s, 3);
    CHECK_STR(row(&s, 0), "abcDE");
    CHECK(s.cx == 0 && s.cy == 1 && s.lines[0].wrapped);
    rub_out(&s, 1);
    CHECK_STR(row(&s, 0), "abcD");
    CHECK(s.cx == 4 && s.cy == 0);

    /* A row that is exactly full, with nothing wrapped yet: the character in
     * the last column is the one that goes. */
    put_text(&s, "E");
    CHECK(s.wrap_pending && !s.lines[0].wrapped);
    rub_out(&s, 1);
    CHECK_STR(row(&s, 0), "abcD");
    CHECK(s.cx == 4 && s.cy == 0 && !s.wrap_pending);
    screen_free(&s);

    /* No going up onto a line that ended with a newline, nor off the top. */
    screen_init(&s, 5, 3);
    screen_backspace(&s);
    CHECK(s.cx == 0 && s.cy == 0);
    put_text(&s, "abcde");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    screen_backspace(&s);
    CHECK(s.cx == 0 && s.cy == 1);
    CHECK_STR(row(&s, 0), "abcde");

    /* A wrapped line that scrolled up is still gone back to. */
    put_text(&s, "12345678");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "vwxyz!");
    CHECK_STR(row(&s, 0), "678");
    CHECK_STR(row(&s, 1), "vwxyz");
    CHECK_STR(row(&s, 2), "!");
    rub_out(&s, 3);
    CHECK_STR(row(&s, 1), "vwx");
    CHECK(s.cx == 3 && s.cy == 1);
    screen_free(&s);
}

static void test_move(void) {
    Screen s;
    screen_init(&s, 10, 4);
    screen_move_to(&s, 3, 2);
    CHECK(s.cx == 3 && s.cy == 2);
    screen_move_by(&s, 2, -1);
    CHECK(s.cx == 5 && s.cy == 1);

    /* Movement stops at the edges and never scrolls. */
    put_text(&s, "keep");
    screen_move_by(&s, 0, -99);
    CHECK(s.cy == 0);
    screen_move_by(&s, 0, 99);
    CHECK(s.cy == 3);
    screen_move_by(&s, 99, 0);
    CHECK(s.cx == 9);
    screen_move_by(&s, -99, 0);
    CHECK(s.cx == 0);
    screen_move_to(&s, -5, 70000);
    CHECK(s.cx == 0 && s.cy == 3);
    CHECK_STR(row(&s, 1), "     keep");

    /* Moving away cancels a wrap that was owed; moving left from the last
     * column counts from that column. */
    screen_move_to(&s, 0, 0);
    put_text(&s, "0123456789");
    CHECK(s.wrap_pending);
    screen_move_by(&s, -1, 0);
    CHECK(s.cx == 8 && !s.wrap_pending);
    put_text(&s, "X");
    CHECK_STR(row(&s, 0), "01234567X9");
    screen_free(&s);
}

static void fill(Screen *s) {
    for (int y = 0; y < s->rows; y++) {
        screen_move_to(s, 0, y);
        for (int x = 0; x < s->cols; x++) {
            screen_put(s, (uint32_t)('a' + y));
        }
    }
}

static void test_erase(void) {
    Screen s;
    screen_init(&s, 6, 4);

    fill(&s);
    screen_move_to(&s, 2, 1);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK_STR(row(&s, 1), "bb");
    CHECK(s.cx == 2 && s.cy == 1);
    screen_move_to(&s, 2, 2);
    screen_erase_line(&s, ERASE_BEFORE);
    CHECK_STR(row(&s, 2), "   ccc");
    screen_move_to(&s, 2, 3);
    screen_erase_line(&s, ERASE_ALL);
    CHECK_STR(row(&s, 3), "");
    CHECK_STR(row(&s, 0), "aaaaaa");

    fill(&s);
    screen_move_to(&s, 2, 1);
    screen_erase_display(&s, ERASE_AFTER);
    CHECK_STR(row(&s, 0), "aaaaaa");
    CHECK_STR(row(&s, 1), "bb");
    CHECK_STR(row(&s, 2), "");
    CHECK_STR(row(&s, 3), "");

    fill(&s);
    screen_move_to(&s, 2, 2);
    screen_erase_display(&s, ERASE_BEFORE);
    CHECK_STR(row(&s, 0), "");
    CHECK_STR(row(&s, 1), "");
    CHECK_STR(row(&s, 2), "   ccc");
    CHECK_STR(row(&s, 3), "dddddd");

    fill(&s);
    screen_move_to(&s, 2, 2);
    screen_erase_display(&s, ERASE_ALL);
    for (int y = 0; y < 4; y++) {
        CHECK_STR(row(&s, y), "");
    }
    CHECK(s.cx == 2 && s.cy == 2); /* erasing does not move the cursor */

    /* Erasing the end of a line that had wrapped: it no longer runs on, and
     * a wrap that was owed is dropped. The cursor's own cell goes too. */
    screen_move_to(&s, 0, 0);
    put_text(&s, "abcdefgh");
    CHECK(s.lines[0].wrapped);
    screen_move_to(&s, 3, 0);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK(!s.lines[0].wrapped);
    CHECK_STR(row(&s, 0), "abc");
    put_text(&s, "def");
    CHECK(s.wrap_pending);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK_STR(row(&s, 0), "abcde");
    CHECK(!s.wrap_pending && s.cx == 5);
    screen_free(&s);
}

static void test_insert_delete(void) {
    Screen s;
    screen_init(&s, 8, 2);
    put_text(&s, "abcdefgh");
    put_text(&s, "ij"); /* wraps */

    screen_move_to(&s, 2, 0);
    screen_delete_chars(&s, 3);
    CHECK_STR(row(&s, 0), "abfgh");
    CHECK(!s.lines[0].wrapped);
    CHECK_STR(row(&s, 1), "ij"); /* nothing is pulled up from the next row */

    screen_insert_chars(&s, 2);
    CHECK_STR(row(&s, 0), "ab  fgh");
    CHECK(s.cx == 2 && s.cy == 0);
    put_text(&s, "XY");
    CHECK_STR(row(&s, 0), "abXYfgh");

    /* What is pushed past the right edge is lost. */
    screen_move_to(&s, 1, 0);
    screen_insert_chars(&s, 4);
    CHECK_STR(row(&s, 0), "a    bXY");
    screen_insert_chars(&s, 99);
    CHECK_STR(row(&s, 0), "a");
    put_text(&s, "bcdefgh");
    screen_move_to(&s, 6, 0);
    screen_delete_chars(&s, 99);
    CHECK_STR(row(&s, 0), "abcdef");
    screen_delete_chars(&s, 0);
    screen_insert_chars(&s, 0);
    CHECK_STR(row(&s, 0), "abcdef");
    screen_free(&s);
}

static void test_scroll(void) {
    Screen s;
    screen_init(&s, 4, 3);
    const char *lines[] = {"one", "two", "3", "four", "five"};
    for (int i = 0; i < 5; i++) {
        if (i > 0) {
            screen_carriage_return(&s);
            screen_linefeed(&s);
        }
        put_text(&s, lines[i]);
    }
    /* Five lines through three rows: the first two have scrolled away. */
    CHECK_STR(row(&s, 0), "3");
    CHECK_STR(row(&s, 1), "four");
    CHECK_STR(row(&s, 2), "five");
    CHECK(s.cy == 2 && s.cx == 3 && s.wrap_pending);

    /* A line feed keeps the column. */
    screen_carriage_return(&s);
    put_text(&s, "ab");
    screen_linefeed(&s);
    CHECK(s.cx == 2 && s.cy == 2);
    screen_linefeed(&s);
    CHECK(s.cx == 2 && s.cy == 2);
    CHECK_STR(row(&s, 0), "abve");
    CHECK_STR(row(&s, 1), "");

    screen_scroll_up(&s, 99);
    CHECK_STR(row(&s, 0), "");
    screen_free(&s);
}

static void test_backspace_and_tab(void) {
    Screen s;
    screen_init(&s, 20, 2);
    screen_backspace(&s);
    CHECK(s.cx == 0);

    put_text(&s, "abc");
    screen_backspace(&s);
    screen_backspace(&s);
    put_text(&s, "X");
    CHECK_STR(row(&s, 0), "aXc"); /* backspace moves, it does not erase */

    screen_tab(&s);
    CHECK(s.cx == 8);
    screen_tab(&s);
    CHECK(s.cx == 16);
    screen_tab(&s);
    CHECK(s.cx == 19 && s.cy == 0); /* stops at the right edge */
    put_text(&s, "Z");
    CHECK(s.lines[0].cells[19].ch == 'Z');
    CHECK(screen_row_text(&s, 0, row_buf) == 20);
    screen_free(&s);
}

static void test_resize(void) {
    Screen s;
    screen_init(&s, 6, 4);
    const char *lines[] = {"first", "second", "third"};
    for (int i = 0; i < 3; i++) {
        put_text(&s, lines[i]);
        screen_carriage_return(&s);
        screen_linefeed(&s);
    }
    put_text(&s, "$ ");
    CHECK(s.cy == 3 && s.cx == 2);

    /* Fewer rows: the cursor's line stays, the top goes. */
    screen_resize(&s, 6, 2);
    CHECK(s.rows == 2 && s.cy == 1 && s.cx == 2);
    CHECK_STR(row(&s, 0), "third");
    CHECK_STR(row(&s, 1), "$");

    /* More rows: blank lines at the bottom. */
    screen_resize(&s, 6, 4);
    CHECK_STR(row(&s, 0), "third");
    CHECK_STR(row(&s, 3), "");
    CHECK(s.cy == 1);

    /* Fewer columns cut lines short; more columns add blanks. */
    screen_resize(&s, 3, 4);
    CHECK_STR(row(&s, 0), "thi");
    screen_resize(&s, 8, 4);
    CHECK_STR(row(&s, 0), "thi");
    put_text(&s, "123456");
    CHECK_STR(row(&s, 1), "$ 123456");

    /* Fewer rows while the cursor is near the top: the bottom goes. */
    screen_resize(&s, 8, 3);
    CHECK(s.cy == 1);
    CHECK_STR(row(&s, 0), "thi");

    /* A single row: the cursor's line is what is left. */
    screen_resize(&s, 8, 1);
    CHECK(s.cy == 0);
    CHECK_STR(row(&s, 0), "$ 123456");

    screen_resize(&s, 0, 0);
    CHECK(s.cols == 1 && s.rows == 1 && s.cx == 0);
    screen_free(&s);
}

static void test_text(void) {
    Screen s;
    screen_init(&s, 10, 2);
    put_text(&s, " a  b ");
    screen_put(&s, 0xE9);
    CHECK_STR(row(&s, 0), " a  b \xc3\xa9");
    CHECK(screen_find(&s, "a  b", false));
    CHECK(!screen_find(&s, "a  b", true));
    CHECK(screen_find(&s, " a  b \xc3\xa9", true));
    CHECK(screen_find(&s, "", true)); /* the empty second row */
    CHECK(!screen_find(&s, "c", false));
    screen_free(&s);
}

/* The whole screen as one string, rows separated by '|'. */
static const char *rows(const Screen *s) {
    static char all[512];
    size_t len = 0;
    for (int y = 0; y < s->rows; y++) {
        if (y > 0) {
            all[len++] = '|';
        }
        len += screen_row_text(s, y, all + len);
    }
    all[len] = '\0';
    return all;
}

static void test_erase_chars(void) {
    Screen s;
    screen_init(&s, 8, 2);
    put_text(&s, "abcdefgh");
    put_text(&s, "ij"); /* wraps */
    screen_move_to(&s, 2, 0);
    screen_erase_chars(&s, 3);
    CHECK_STR(row(&s, 0), "ab   fgh");
    CHECK(s.cx == 2 && s.cy == 0);
    CHECK(s.lines[0].wrapped); /* its end is still there */
    screen_erase_chars(&s, 0);
    CHECK_STR(row(&s, 0), "ab   fgh");
    screen_move_to(&s, 6, 0);
    screen_erase_chars(&s, 99);
    CHECK_STR(row(&s, 0), "ab   f");
    CHECK(!s.lines[0].wrapped);
    CHECK_STR(row(&s, 1), "ij");

    /* A wrap that was owed is cancelled. */
    screen_move_to(&s, 6, 0);
    put_text(&s, "gh");
    CHECK(s.wrap_pending);
    screen_erase_chars(&s, 1);
    CHECK(!s.wrap_pending && s.cx == 7);
    CHECK_STR(row(&s, 0), "ab   fg");
    screen_free(&s);
}

static void test_scroll_region(void) {
    Screen s;
    screen_init(&s, 4, 6);
    CHECK(s.top == 0 && s.bottom == 5);
    fill(&s);
    CHECK_STR(rows(&s), "aaaa|bbbb|cccc|dddd|eeee|ffff");

    /* Setting the region sends the cursor to the top left corner. */
    CHECK(screen_set_scroll_region(&s, 1, 3));
    CHECK(s.top == 1 && s.bottom == 3);
    CHECK(s.cx == 0 && s.cy == 0 && !s.wrap_pending);

    /* Only the rows of the region move. */
    screen_scroll_up(&s, 1);
    CHECK_STR(rows(&s), "aaaa|cccc|dddd||eeee|ffff");
    screen_scroll_down(&s, 2);
    CHECK_STR(rows(&s), "aaaa|||cccc|eeee|ffff");
    screen_scroll_down(&s, 99);
    CHECK_STR(rows(&s), "aaaa||||eeee|ffff");
    screen_scroll_up(&s, 0);
    screen_scroll_down(&s, 0);
    screen_scroll_up(&s, -1);
    CHECK_STR(rows(&s), "aaaa||||eeee|ffff");
    CHECK(s.cx == 0 && s.cy == 0);

    /* A line feed on the last row of the region scrolls the region; above
     * it the cursor just moves down. */
    screen_move_to(&s, 0, 1);
    put_text(&s, "1");
    screen_linefeed(&s);
    put_text(&s, "2");
    screen_linefeed(&s);
    put_text(&s, "3");
    CHECK_STR(rows(&s), "aaaa|1| 2|  3|eeee|ffff");
    screen_linefeed(&s);
    CHECK(s.cy == 3 && s.cx == 3);
    CHECK_STR(rows(&s), "aaaa| 2|  3||eeee|ffff");

    /* Text that wraps on the last row of the region scrolls it as well. */
    put_text(&s, "4567");
    CHECK_STR(rows(&s), "aaaa|  3|   4|567|eeee|ffff");
    CHECK(s.lines[2].wrapped);
    CHECK(s.cy == 3 && s.cx == 3);

    /* Below the region a line feed moves down to the last row of the screen
     * and stops there. Nothing scrolls. */
    screen_move_to(&s, 1, 4);
    screen_linefeed(&s);
    CHECK(s.cy == 5 && s.cx == 1);
    screen_linefeed(&s);
    CHECK(s.cy == 5);
    CHECK_STR(rows(&s), "aaaa|  3|   4|567|eeee|ffff");

    /* A reverse line feed on the first row of the region scrolls it down;
     * elsewhere the cursor moves up; on the first row of the screen, above
     * the region, nothing happens. */
    screen_move_to(&s, 2, 2);
    screen_reverse_linefeed(&s);
    CHECK(s.cy == 1 && s.cx == 2);
    screen_reverse_linefeed(&s);
    CHECK(s.cy == 1 && s.cx == 2);
    CHECK_STR(rows(&s), "aaaa||  3|   4|eeee|ffff");
    CHECK(!s.lines[3].wrapped); /* what it ran on into is gone */
    screen_move_to(&s, 0, 0);
    screen_reverse_linefeed(&s);
    CHECK(s.cy == 0);
    CHECK_STR(rows(&s), "aaaa||  3|   4|eeee|ffff");
    screen_move_to(&s, 0, 5);
    screen_reverse_linefeed(&s);
    CHECK(s.cy == 4);

    /* Moving by rows stops at the region's edges from inside, and at the
     * screen's edges from outside. Moving to a row goes anywhere. */
    screen_move_to(&s, 0, 2);
    screen_move_by(&s, 0, -99);
    CHECK(s.cy == 1);
    screen_move_by(&s, 0, 99);
    CHECK(s.cy == 3);
    screen_move_to(&s, 0, 0);
    screen_move_by(&s, 0, 99);
    CHECK(s.cy == 3);
    screen_move_to(&s, 0, 5);
    screen_move_by(&s, 0, -99);
    CHECK(s.cy == 1);
    screen_move_to(&s, 0, 4);
    screen_move_by(&s, 0, 99);
    CHECK(s.cy == 5);
    screen_move_to(&s, 0, 0);
    screen_move_by(&s, 2, 0);
    CHECK(s.cy == 0 && s.cx == 2);

    /* A region needs two rows; a bad one changes nothing. The last row is
     * the limit for one that reaches too far. */
    screen_move_to(&s, 2, 2);
    CHECK(!screen_set_scroll_region(&s, 3, 3));
    CHECK(!screen_set_scroll_region(&s, 4, 2));
    CHECK(!screen_set_scroll_region(&s, 9, 12));
    CHECK(s.top == 1 && s.bottom == 3 && s.cx == 2 && s.cy == 2);
    CHECK(screen_set_scroll_region(&s, 4, 99));
    CHECK(s.top == 4 && s.bottom == 5);
    CHECK(screen_set_scroll_region(&s, 0, 5));

    /* The whole screen again: the old behaviour. */
    screen_move_to(&s, 0, 5);
    screen_linefeed(&s);
    CHECK_STR(rows(&s), "|  3|   4|eeee|ffff|");

    /* A new size means a new region: the whole screen. */
    CHECK(screen_set_scroll_region(&s, 1, 2));
    screen_resize(&s, 4, 4);
    CHECK(s.top == 0 && s.bottom == 3);
    CHECK(screen_set_scroll_region(&s, 1, 2));
    screen_resize(&s, 4, 8);
    CHECK(s.top == 0 && s.bottom == 7);
    screen_free(&s);
}

static void test_insert_delete_lines(void) {
    Screen s;
    screen_init(&s, 4, 6);
    fill(&s);

    /* The cursor's line and those below move down; the cursor goes to the
     * left edge of the new blank line. */
    screen_move_to(&s, 2, 1);
    screen_insert_lines(&s, 2);
    CHECK_STR(rows(&s), "aaaa|||bbbb|cccc|dddd");
    CHECK(s.cx == 0 && s.cy == 1);
    screen_delete_lines(&s, 1);
    CHECK_STR(rows(&s), "aaaa||bbbb|cccc|dddd|");
    screen_insert_lines(&s, 0);
    screen_delete_lines(&s, 0);
    CHECK_STR(rows(&s), "aaaa||bbbb|cccc|dddd|");
    screen_move_to(&s, 3, 3);
    screen_delete_lines(&s, 99);
    CHECK_STR(rows(&s), "aaaa||bbbb|||");
    CHECK(s.cx == 0 && s.cy == 3);
    screen_move_to(&s, 0, 0);
    screen_insert_lines(&s, 99);
    CHECK_STR(rows(&s), "|||||");

    /* Inside a region, what is below the region stays where it is. */
    fill(&s);
    screen_set_scroll_region(&s, 1, 3);
    screen_move_to(&s, 2, 2);
    screen_insert_lines(&s, 1);
    CHECK_STR(rows(&s), "aaaa|bbbb||cccc|eeee|ffff");
    screen_delete_lines(&s, 1);
    CHECK_STR(rows(&s), "aaaa|bbbb|cccc||eeee|ffff");
    screen_move_to(&s, 2, 1);
    screen_delete_lines(&s, 99);
    CHECK_STR(rows(&s), "aaaa||||eeee|ffff");

    /* Outside the region nothing happens, and the cursor stays. */
    screen_move_to(&s, 2, 0);
    screen_insert_lines(&s, 1);
    screen_delete_lines(&s, 1);
    CHECK(s.cx == 2 && s.cy == 0);
    screen_move_to(&s, 2, 4);
    screen_insert_lines(&s, 1);
    screen_delete_lines(&s, 1);
    CHECK(s.cx == 2 && s.cy == 4);
    CHECK_STR(rows(&s), "aaaa||||eeee|ffff");
    screen_free(&s);

    /* A line that wrapped onto the next one no longer does when lines are
     * opened or removed between them, or when a wrap was still owed. */
    screen_init(&s, 4, 3);
    put_text(&s, "abcdef");
    CHECK(s.lines[0].wrapped);
    screen_insert_lines(&s, 1);
    CHECK_STR(rows(&s), "abcd||ef");
    CHECK(!s.lines[0].wrapped);
    screen_move_to(&s, 0, 2);
    put_text(&s, "ghij");
    CHECK(s.wrap_pending);
    screen_delete_lines(&s, 1);
    CHECK(!s.wrap_pending && s.cx == 0 && s.cy == 2);
    screen_free(&s);
}

static void test_saved_cursor(void) {
    Screen s;
    screen_init(&s, 6, 4);

    /* Nothing saved yet: back to the top left corner. */
    screen_move_to(&s, 3, 2);
    screen_restore_cursor(&s);
    CHECK(s.cx == 0 && s.cy == 0);

    screen_move_to(&s, 4, 1);
    screen_save_cursor(&s);
    screen_move_to(&s, 0, 3);
    put_text(&s, "far");
    screen_restore_cursor(&s);
    CHECK(s.cx == 4 && s.cy == 1);
    /* It can be restored more than once. */
    screen_move_to(&s, 0, 0);
    screen_restore_cursor(&s);
    CHECK(s.cx == 4 && s.cy == 1);

    /* A wrap that was owed is owed again. */
    put_text(&s, "xy");
    CHECK(s.wrap_pending);
    screen_save_cursor(&s);
    screen_move_to(&s, 0, 0);
    screen_restore_cursor(&s);
    CHECK(s.cx == 5 && s.cy == 1 && s.wrap_pending);
    put_text(&s, "z");
    CHECK_STR(rows(&s), "|    xy|z|far");

    /* The saved place is not tied to the scroll region. */
    screen_set_scroll_region(&s, 1, 2);
    screen_restore_cursor(&s);
    CHECK(s.cx == 5 && s.cy == 1);

    /* On a smaller screen it is the nearest place that still exists. */
    screen_move_to(&s, 5, 3);
    screen_save_cursor(&s);
    screen_resize(&s, 3, 2);
    screen_restore_cursor(&s);
    CHECK(s.cx == 2 && s.cy == 1 && !s.wrap_pending);
    screen_free(&s);
}

static void test_styles(void) {
    Screen s;
    char *dump = NULL;
    size_t len = 0;
    screen_init(&s, 6, 3);

    /* Characters are written in the pen's style; blanks made by erasing
     * keep only its background. */
    put_text(&s, "ab");
    s.pen = (Style){COLOR_INDEXED(1), COLOR_RGB(0, 128, 255), ATTR_BOLD | ATTR_UNDERLINE};
    put_text(&s, "cd");
    CHECK(s.lines[0].cells[1].style.fg == COLOR_DEFAULT && s.lines[0].cells[1].style.attrs == 0);
    CHECK(s.lines[0].cells[2].style.fg == COLOR_INDEXED(1));
    CHECK(s.lines[0].cells[2].style.bg == COLOR_RGB(0, 128, 255));
    CHECK(s.lines[0].cells[2].style.attrs == (ATTR_BOLD | ATTR_UNDERLINE));
    screen_erase_line(&s, ERASE_AFTER);
    CHECK(s.lines[0].cells[5].ch == ' ' && s.lines[0].cells[5].style.fg == COLOR_DEFAULT);
    CHECK(s.lines[0].cells[5].style.bg == COLOR_RGB(0, 128, 255));
    CHECK(s.lines[0].cells[5].style.attrs == 0);

    /* The dump: one line for each stretch of cells that look alike. Blanks
     * in the default style at the end of a row are left out, coloured ones
     * are not, and a row with nothing else is left out whole. */
    screen_move_to(&s, 1, 2);
    s.pen = (Style){COLOR_DEFAULT, COLOR_INDEXED(255), ATTR_DIM | ATTR_ITALIC | ATTR_REVERSE};
    screen_put(&s, 0xe9);
    FILE *out = open_memstream(&dump, &len);
    screen_write_cells(&s, out);
    fclose(out);
    CHECK_STR(dump, "1:1-2    fg=default bg=default - \"ab\"\n"
                    "1:3-4    fg=1       bg=#0080ff bold,underline \"cd\"\n"
                    "1:5-6    fg=default bg=#0080ff - \"  \"\n"
                    "3:1-1    fg=default bg=default - \" \"\n"
                    "3:2-2    fg=default bg=255     dim,italic,reverse \"\xc3\xa9\"\n");
    free(dump);

    /* The text of the screen is the same whatever the colours. */
    CHECK_STR(rows(&s), "abcd|| \xc3\xa9");
    screen_free(&s);
}

void test_screen(void) {
    test_wrap();
    test_erase_across_wrap();
    test_move();
    test_erase();
    test_insert_delete();
    test_scroll();
    test_erase_chars();
    test_scroll_region();
    test_insert_delete_lines();
    test_saved_cursor();
    test_styles();
    test_backspace_and_tab();
    test_resize();
    test_text();
}

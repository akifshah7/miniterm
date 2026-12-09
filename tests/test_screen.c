#include <limits.h>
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

/* A line that ran over the right edge of a screen 8 wide, with the cursor
 * after it in the second row; whatever was there before is gone. */
static void wrapped_line(Screen *s) {
    screen_move_to(s, 0, 0);
    screen_erase_display(s, ERASE_ALL);
    put_text(s, "AAAAAAAABB");
}

/* When the row a line ran on into stops being the rest of that line: a
 * program paints over it. And when it does not: a line editor going on
 * with its line, which does the same things to the row without ever
 * naming it. */
static void test_painted_over(void) {
    Screen s;
    screen_init(&s, 8, 4);
    wrapped_line(&s);
    CHECK(s.lines[0].wrapped && s.cx == 2 && s.cy == 1 && !s.addressed);

    /* The cursor is put on the lower row by its number and the start of
     * the row is written: two lines. */
    screen_move_to(&s, 0, 1);
    CHECK(s.addressed && s.lines[0].wrapped);
    put_text(&s, "Z");
    CHECK(!s.lines[0].wrapped);
    CHECK_STR(row(&s, 0), "AAAAAAAA");
    CHECK_STR(row(&s, 1), "ZB");
    /* Written further in, the start of the row is still what ran on. */
    wrapped_line(&s);
    screen_move_to(&s, 1, 1);
    put_text(&s, "Z");
    CHECK(s.lines[0].wrapped);
    /* Named, and then to the first column of the same row. */
    screen_move_to_column(&s, 0);
    CHECK(s.addressed);
    put_text(&s, "Z");
    CHECK(!s.lines[0].wrapped);

    /* Back to the first column without the row being named, as a line
     * editor goes: the line is still one line, whatever is written. */
    wrapped_line(&s);
    screen_carriage_return(&s);
    put_text(&s, "Z");
    CHECK(s.lines[0].wrapped);
    screen_move_to_column(&s, 0);
    put_text(&s, "ZZ");
    screen_move_by(&s, -2, 0);
    put_text(&s, "Y");
    CHECK(s.lines[0].wrapped && !s.addressed);

    /* A row that was named is no longer named once the cursor has left
     * it by a line feed, by a number of rows, or by wrapping. */
    wrapped_line(&s);
    screen_move_to(&s, 0, 0);
    screen_linefeed(&s);
    CHECK(!s.addressed && s.cy == 1);
    put_text(&s, "Z");
    CHECK(s.lines[0].wrapped);
    screen_move_to(&s, 0, 2);
    screen_move_by(&s, 0, -1);
    CHECK(!s.addressed && s.cx == 0 && s.cy == 1);
    put_text(&s, "Z");
    CHECK(s.lines[0].wrapped);
    screen_move_to(&s, 0, 2);
    screen_reverse_linefeed(&s);
    put_text(&s, "Z");
    CHECK(s.lines[0].wrapped);
    /* Writing the line again from a named place sets the mark again: the
     * character that wraps is not painting the lower row. */
    screen_move_to(&s, 0, 1);
    put_text(&s, "Z");
    CHECK(!s.lines[0].wrapped);
    screen_move_to(&s, 0, 0);
    put_text(&s, "AAAAAAAAB");
    CHECK(s.lines[0].wrapped && !s.addressed);

    /* A saved cursor that is restored names its row. */
    screen_move_to(&s, 0, 1);
    screen_save_cursor(&s);
    wrapped_line(&s);
    screen_restore_cursor(&s);
    CHECK(s.addressed);
    put_text(&s, "Z");
    CHECK(!s.lines[0].wrapped);

    /* Erasing the lower row whole, or from its start to the cursor, is
     * painting, wherever the cursor came from. */
    wrapped_line(&s);
    screen_erase_line(&s, ERASE_ALL);
    CHECK(!s.lines[0].wrapped);
    wrapped_line(&s);
    screen_erase_line(&s, ERASE_BEFORE);
    CHECK(!s.lines[0].wrapped);
    wrapped_line(&s);
    screen_erase_display(&s, ERASE_BEFORE);
    CHECK(!s.lines[0].wrapped);

    /* Erasing from the cursor on is also how a line editor rubs out the
     * end of its line: at the start of the lower row that is painting
     * only when the row was named. */
    wrapped_line(&s);
    screen_carriage_return(&s);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK(s.lines[0].wrapped);
    CHECK_STR(row(&s, 1), "");
    put_text(&s, "C");
    CHECK(s.lines[0].wrapped);
    screen_carriage_return(&s);
    screen_erase_display(&s, ERASE_AFTER);
    CHECK(s.lines[0].wrapped);
    screen_erase_chars(&s, 3);
    CHECK(s.lines[0].wrapped);
    wrapped_line(&s);
    screen_move_to(&s, 0, 1);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK(!s.lines[0].wrapped);
    wrapped_line(&s);
    screen_move_to(&s, 0, 1);
    screen_erase_display(&s, ERASE_AFTER);
    CHECK(!s.lines[0].wrapped);
    wrapped_line(&s);
    screen_move_to(&s, 0, 1);
    screen_erase_chars(&s, 1);
    CHECK(!s.lines[0].wrapped);
    /* From the second column on, the start of the row stays. */
    wrapped_line(&s);
    screen_move_to(&s, 1, 1);
    screen_erase_line(&s, ERASE_AFTER);
    screen_erase_chars(&s, 1);
    CHECK(s.lines[0].wrapped);

    /* The first row has no row above it. */
    screen_move_to(&s, 0, 0);
    put_text(&s, "Z");
    screen_erase_line(&s, ERASE_ALL);
    CHECK(!s.lines[0].wrapped);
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

    /* Text that wraps is found across the right edge, in the grid and in
     * the scrollback; two lines that only stand under each other are not
     * one text. A row is still a row to whole_row. */
    screen_init(&s, 10, 3);
    screen_set_scrollback(&s, 100);
    put_text(&s, "first");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "0123456789");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "abc count=600 xyz");
    CHECK_STR(row(&s, 0), "0123456789");
    CHECK_STR(row(&s, 1), "abc count=");
    CHECK_STR(row(&s, 2), "600 xyz");
    CHECK(screen_find(&s, "count=600", false));
    CHECK(screen_find(&s, "abc count=600 xyz", false));
    CHECK(screen_find(&s, "600 x", false));
    CHECK(!screen_find(&s, "89abc", false));
    CHECK(!screen_find(&s, "abc count=600 xyz", true));
    CHECK(screen_find(&s, "abc count=", true));
    CHECK(screen_find(&s, "600 xyz", true));
    /* Two more lines: the wrapped one is half kept, half in the grid, and
     * with the view one line back both halves are shown. */
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "one");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "two");
    CHECK_STR(row(&s, 0), "600 xyz");
    CHECK(!screen_find(&s, "count=600", false));
    screen_scroll_view(&s, 1);
    CHECK_STR(row(&s, 0), "abc count=");
    CHECK(screen_find(&s, "count=600", false));
    /* The row at the bottom of the view wraps on to one that is not shown. */
    screen_scroll_view(&s, 2);
    CHECK_STR(row(&s, 2), "abc count=");
    CHECK(!screen_find(&s, "count=600", false));
    CHECK(screen_find(&s, "c count=", false));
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

    /* A blank line that a line feed scrolls in has the pen's background:
     * the program asked for the scroll. One that a wrap at the right
     * edge scrolls in has not, or a line of coloured text that wraps on
     * the last row would colour the rest of the next row. */
    Screen w;
    const Color red = COLOR_INDEXED(1);
    screen_init(&w, 6, 3);
    screen_move_to(&w, 0, 2);
    w.pen.bg = red;
    put_text(&w, "abcdefgh");
    CHECK_STR(row(&w, 1), "abcdef");
    CHECK_STR(row(&w, 2), "gh");
    CHECK(w.scrollback_count == 1 && w.cy == 2 && w.cx == 2 && w.lines[1].wrapped);
    CHECK(w.lines[1].cells[0].style.bg == red && w.lines[1].cells[5].style.bg == red);
    CHECK(w.lines[2].cells[0].style.bg == red && w.lines[2].cells[1].style.bg == red);
    for (int x = 2; x < 6; x++) {
        CHECK(w.lines[2].cells[x].ch == ' ' && w.lines[2].cells[x].style.bg == COLOR_DEFAULT);
    }
    /* The pen is as it was: what is written next is red, and what is
     * erased. */
    CHECK(w.pen.bg == red);
    screen_erase_line(&w, ERASE_AFTER);
    CHECK(w.lines[2].cells[2].style.bg == red && w.lines[2].cells[5].style.bg == red);
    /* The line feed. */
    screen_carriage_return(&w);
    screen_linefeed(&w);
    for (int x = 0; x < 6; x++) {
        CHECK(w.lines[2].cells[x].ch == ' ' && w.lines[2].cells[x].style.bg == red);
    }
    /* The same on the last row of a scroll region, where the row below
     * stands still. */
    w.pen.bg = COLOR_DEFAULT;
    screen_erase_display(&w, ERASE_ALL);
    CHECK(screen_set_scroll_region(&w, 0, 1));
    screen_move_to(&w, 0, 1);
    w.pen.bg = red;
    put_text(&w, "abcdefgh");
    CHECK_STR(row(&w, 0), "abcdef");
    CHECK_STR(row(&w, 1), "gh");
    CHECK(w.lines[1].cells[1].style.bg == red && w.lines[1].cells[2].style.bg == COLOR_DEFAULT);
    CHECK(w.lines[1].cells[5].style.bg == COLOR_DEFAULT);
    CHECK(w.lines[2].cells[0].style.bg == COLOR_DEFAULT);
    screen_linefeed(&w);
    CHECK(w.lines[1].cells[0].style.bg == red && w.lines[1].cells[5].style.bg == red);
    /* A wide character that goes to the next row whole: the same. */
    screen_carriage_return(&w);
    put_text(&w, "abcde");
    screen_put(&w, 0x65E5);
    CHECK(w.lines[1].cells[0].ch == 0x65E5 && w.lines[1].cells[1].style.bg == red);
    CHECK(w.lines[1].cells[2].style.bg == COLOR_DEFAULT);
    CHECK(w.lines[1].cells[5].style.bg == COLOR_DEFAULT);
    screen_free(&w);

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

/* Prints a line and moves to the start of the next, scrolling if need be. */
static void put_line(Screen *s, const char *text) {
    put_text(s, text);
    screen_carriage_return(s);
    screen_linefeed(s);
}

/* The text of kept line i, 0 being the oldest. */
static const char *kept(const Screen *s, int i) {
    static char buf[64];
    const SavedLine *l = screen_kept_line(s, i);
    int n = 0;
    for (; n < l->len && n < (int)sizeof buf - 1; n++) {
        buf[n] = (char)l->cells[n].ch;
    }
    buf[n] = '\0';
    return buf;
}

static void test_scrollback(void) {
    Screen s;
    screen_init(&s, 4, 3);
    CHECK(s.scrollback_max == SCREEN_SCROLLBACK_LINES && s.scrollback_count == 0);
    CHECK(!screen_scroll_view(&s, 1) && s.view_up == 0); /* nothing to scroll back to */
    screen_set_scrollback(&s, 5);

    /* Seven lines and the cursor's empty one through three rows: five have
     * left the top, and all five are kept, oldest first. */
    const char *names[] = {"l1", "l2", "l3", "l4", "l5", "l6", "l7", "l8", "l9"};
    for (int i = 0; i < 7; i++) {
        put_line(&s, names[i]);
    }
    CHECK_STR(rows(&s), "l6|l7|");
    CHECK(s.scrollback_count == 5);
    CHECK_STR(kept(&s, 0), "l1");
    CHECK_STR(kept(&s, 4), "l5");
    CHECK(screen_kept_line(&s, 0)->len == 2); /* without the blanks at its end */

    /* The view moves back by lines and stops at the oldest. The cursor is
     * in it while its line is. */
    int x, y;
    CHECK(screen_view_cursor(&s, &x, &y) && x == 0 && y == 2);
    CHECK(screen_scroll_view(&s, 1) && s.view_up == 1 && s.view_moved);
    CHECK_STR(rows(&s), "l5|l6|l7");
    CHECK(!screen_view_cursor(&s, &x, &y));
    CHECK(s.cy == 2 && s.lines[0].cells[1].ch == '6'); /* the grid is where it was */
    CHECK(screen_scroll_view(&s, 2) && s.view_up == 3);
    CHECK_STR(rows(&s), "l3|l4|l5");
    CHECK(screen_find(&s, "l3", true) && !screen_find(&s, "l7", true)); /* the view is read */
    CHECK(screen_scroll_view(&s, 99) && s.view_up == 5);
    CHECK_STR(rows(&s), "l1|l2|l3");
    CHECK(!screen_scroll_view(&s, 1) && s.view_up == 5);
    CHECK(!screen_scroll_view(&s, INT_MAX) && s.view_up == 5);
    CHECK(screen_scroll_view(&s, -2) && s.view_up == 3);

    /* More output: the view stays on the lines it shows. Nothing of what
     * it shows has changed, so nothing says it needs drawing again. */
    s.view_moved = false;
    put_line(&s, "l8");
    CHECK(s.view_up == 4 && !s.view_moved);
    CHECK_STR(rows(&s), "l3|l4|l5");
    CHECK(s.scrollback_count == 5);
    CHECK_STR(kept(&s, 0), "l2"); /* l1 made room for l6 */
    CHECK_STR(kept(&s, 4), "l6");

    /* Until those lines are the oldest and are dropped: then it moves on
     * with what is left, and has to be drawn again. */
    put_line(&s, "l9");
    CHECK(s.view_up == 5 && !s.view_moved);
    CHECK_STR(rows(&s), "l3|l4|l5");
    put_line(&s, "x1");
    CHECK(s.view_up == 5 && s.view_moved);
    CHECK_STR(rows(&s), "l4|l5|l6");

    /* Forward again stops at the grid. */
    CHECK(screen_scroll_view(&s, INT_MIN) && s.view_up == 0);
    CHECK_STR(rows(&s), "l9|x1|");
    CHECK(!screen_view_bottom(&s));
    screen_scroll_view(&s, 2);
    CHECK(screen_view_bottom(&s) && s.view_up == 0);

    /* A view that is not scrolled back follows the output as before. */
    put_line(&s, "x2");
    CHECK(s.view_up == 0);
    CHECK_STR(rows(&s), "x1|x2|");

    /* Forgetting everything puts a scrolled view back on the grid. */
    screen_scroll_view(&s, 3);
    s.view_moved = false;
    screen_clear_scrollback(&s);
    CHECK(s.scrollback_count == 0 && s.view_up == 0 && s.view_moved);
    CHECK_STR(rows(&s), "x1|x2|");
    put_line(&s, "x3");
    CHECK(s.scrollback_count == 1); /* and keeping goes on */
    CHECK_STR(kept(&s, 0), "x1");

    /* Keeping no lines at all. */
    screen_set_scrollback(&s, 0);
    put_line(&s, "x4");
    CHECK(s.scrollback_count == 0 && !screen_scroll_view(&s, 1));
    screen_free(&s);

    /* The set amount: ten thousand lines, however many pass. */
    screen_init(&s, 6, 2);
    for (int i = 1; i <= SCREEN_SCROLLBACK_LINES + 7; i++) {
        char number[16];
        snprintf(number, sizeof number, "%d", i);
        put_line(&s, number);
    }
    CHECK(s.scrollback_count == SCREEN_SCROLLBACK_LINES);
    CHECK_STR(kept(&s, 0), "7"); /* the grid holds the last line and the cursor's */
    CHECK_STR(kept(&s, SCREEN_SCROLLBACK_LINES - 1), "10006");
    screen_scroll_view(&s, SCREEN_SCROLLBACK_LINES);
    CHECK_STR(rows(&s), "7|8");
    screen_free(&s);
}

/* Which ways of leaving the top put a line in the scrollback. */
static void test_scrollback_sources(void) {
    Screen s;
    screen_init(&s, 4, 3);

    /* A wrap on the last row, with the mark that the line runs on, and the
     * colours and attributes of its cells. */
    screen_move_to(&s, 0, 2);
    s.pen = (Style){COLOR_INDEXED(1), COLOR_RGB(1, 2, 3), ATTR_BOLD};
    put_text(&s, "abcdefghijklm");
    s.pen = (Style){COLOR_DEFAULT, COLOR_DEFAULT, 0};
    CHECK(s.scrollback_count == 3); /* the two empty rows above it went first */
    CHECK(screen_kept_line(&s, 0)->len == 0 && !screen_kept_line(&s, 0)->wrapped);
    CHECK_STR(kept(&s, 2), "abcd");
    CHECK(screen_kept_line(&s, 2)->wrapped);
    Style style = screen_kept_line(&s, 2)->cells[3].style;
    CHECK(style.fg == COLOR_INDEXED(1) && style.bg == COLOR_RGB(1, 2, 3) && style.attrs == ATTR_BOLD);

    /* Blank cells with a background colour are part of the line; only
     * blanks in the default style are left off its end. */
    screen_clear_scrollback(&s);
    screen_erase_display(&s, ERASE_ALL);
    screen_move_to(&s, 0, 0);
    put_text(&s, "a");
    s.pen.bg = COLOR_INDEXED(4);
    screen_erase_chars(&s, 2);
    s.pen.bg = COLOR_DEFAULT;
    screen_scroll_up(&s, 1); /* SU keeps what it pushes out */
    CHECK(s.scrollback_count == 1 && screen_kept_line(&s, 0)->len == 3);
    CHECK(screen_kept_line(&s, 0)->cells[2].style.bg == COLOR_INDEXED(4));
    screen_scroll_up(&s, 99);
    CHECK(s.scrollback_count == 4); /* no more lines than the region has */

    /* Not kept: lines that are deleted, erased, pushed off the bottom, or
     * scrolled out of a region that starts below the first row. */
    screen_clear_scrollback(&s);
    screen_move_to(&s, 0, 0);
    put_line(&s, "top");
    put_line(&s, "mid");
    put_text(&s, "end");
    screen_move_to(&s, 0, 0);
    screen_delete_lines(&s, 1);
    screen_insert_lines(&s, 1);
    screen_scroll_down(&s, 1);
    screen_reverse_linefeed(&s);
    screen_erase_display(&s, ERASE_ALL);
    CHECK(s.scrollback_count == 0);
    screen_set_scroll_region(&s, 1, 2);
    screen_move_to(&s, 0, 2);
    put_line(&s, "in");
    screen_scroll_up(&s, 1);
    CHECK(s.scrollback_count == 0);

    /* Kept: out of a region that starts at the first row, even when it
     * ends above the last. */
    screen_set_scroll_region(&s, 0, 1);
    put_line(&s, "r1");
    put_line(&s, "r2");
    CHECK(s.scrollback_count == 1);
    CHECK_STR(kept(&s, 0), "r1");
    screen_free(&s);

    /* A window that loses rows: the lines that leave the top are kept. */
    screen_init(&s, 6, 4);
    put_line(&s, "first");
    put_line(&s, "second");
    put_line(&s, "third");
    put_text(&s, "$ ");
    screen_resize(&s, 6, 2);
    CHECK(s.scrollback_count == 2);
    CHECK_STR(kept(&s, 0), "first");
    CHECK_STR(kept(&s, 1), "second");
    CHECK_STR(rows(&s), "third|$");

    /* Kept lines stay as wide as they were. A narrower window shows their
     * start, and all of them again when it is widened; a wider one shows
     * blanks after their end. */
    screen_scroll_view(&s, 2);
    CHECK_STR(rows(&s), "first|second");
    screen_resize(&s, 3, 2);
    CHECK(s.view_up == 2);
    CHECK_STR(rows(&s), "fir|sec");
    screen_resize(&s, 9, 2);
    CHECK_STR(rows(&s), "first|second");
    int len;
    Line *line;
    screen_view_row(&s, 1, &len, &line);
    CHECK(len == 6 && line == NULL);
    screen_scroll_view(&s, -1);
    CHECK_STR(rows(&s), "second|thi");
    screen_view_row(&s, 1, &len, &line);
    CHECK(len == 9 && line == &s.lines[0]);

    /* Rows lost while the view is scrolled back: it stays on its lines. */
    screen_resize(&s, 9, 1);
    CHECK(s.scrollback_count == 3 && s.view_up == 2);
    CHECK_STR(rows(&s), "second");
    screen_free(&s);
}


/* Two screens of one terminal: what goes from one to the other when the
 * program changes screens, and what each keeps. */
static void test_hand_over(void) {
    Screen first, other;
    int x, y;
    screen_init(&first, 6, 4);
    screen_init(&other, 6, 4);
    screen_set_scrollback(&other, 0);
    for (int i = 0; i < 5; i++) {
        put_line(&first, i % 2 ? "odd" : "even");
    }
    put_text(&first, "$ vi");
    CHECK(first.scrollback_count == 2 && first.cy == 3 && first.cx == 4);
    first.pen = (Style){COLOR_INDEXED(2), COLOR_INDEXED(4), ATTR_BOLD};
    screen_set_scroll_region(&first, 1, 2);
    screen_move_to(&first, 4, 3);
    first.cursor_hidden = true;
    screen_save_cursor(&first);
    screen_select(&first, (Pos){first.scrolled_off, 0}, (Pos){first.scrolled_off, 3});
    screen_scroll_view(&first, 2);
    other.view_moved = false;

    screen_hand_over(&other, &first);
    CHECK(other.cx == 4 && other.cy == 3 && other.cursor_hidden);
    CHECK(other.pen.fg == COLOR_INDEXED(2) && other.pen.bg == COLOR_INDEXED(4));
    CHECK(other.pen.attrs == ATTR_BOLD);
    CHECK(other.top == 1 && other.bottom == 2);
    CHECK(other.view_moved); /* all of it is drawn */
    CHECK(!first.selected && first.view_up == 0);
    /* Its text, its scrollback and its saved cursor stay behind. */
    CHECK_STR(rows(&other), "|||");
    CHECK(other.scrollback_count == 0 && other.saved_cx == 0 && other.saved_cy == 0);
    CHECK_STR(rows(&first), "even|odd|even|$ vi");
    CHECK(first.scrollback_count == 2 && first.saved_cx == 4 && first.saved_cy == 3);

    /* A screen that keeps no lines: they scroll away, and the view has
     * nowhere to go. */
    other.cursor_hidden = false;
    screen_set_scroll_region(&other, 0, 3);
    for (int i = 0; i < 9; i++) {
        put_line(&other, "page");
    }
    CHECK(other.scrollback_count == 0 && other.scrolled_off == 6);
    CHECK(!screen_scroll_view(&other, 1));
    CHECK(screen_first_line(&other) == 6 && screen_view_top(&other) == 6);
    CHECK(screen_view_cursor(&other, &x, &y) && x == 0 && y == 3);
    /* Selected text that scrolls off it is no longer selected. */
    screen_select(&other, (Pos){6, 0}, (Pos){6, 4});
    CHECK(other.selected);
    put_line(&other, "next");
    CHECK(!other.selected);

    screen_move_to(&other, 2, 1);
    other.pen = (Style){0};
    screen_hand_over(&first, &other);
    CHECK(first.cx == 2 && first.cy == 1 && !first.cursor_hidden);
    CHECK(first.pen.fg == COLOR_DEFAULT && first.pen.attrs == 0);
    CHECK(first.top == 0 && first.bottom == 3);
    screen_restore_cursor(&first);
    CHECK(first.cx == 4 && first.cy == 3 && first.pen.attrs == ATTR_BOLD);
    CHECK_STR(rows(&first), "even|odd|even|$ vi");
    CHECK(first.scrollback_count == 2);
    screen_free(&first);
    screen_free(&other);
}

/* The saved cursor goes up with its line when rows are lost from the top. */
static void test_resize_saved_cursor(void) {
    Screen s;
    screen_init(&s, 6, 5);
    for (int i = 0; i < 4; i++) {
        put_line(&s, "line");
    }
    put_text(&s, "$ ");
    screen_save_cursor(&s);
    CHECK(s.saved_cy == 4 && s.saved_cx == 2);
    screen_resize(&s, 6, 3);
    CHECK(s.cy == 2 && s.saved_cy == 2 && s.saved_cx == 2);
    /* Saved above the lines that left: the top row is as near as it gets. */
    screen_move_to(&s, 3, 0);
    screen_save_cursor(&s);
    screen_move_to(&s, 0, 2);
    screen_resize(&s, 6, 1);
    CHECK(s.cy == 0 && s.saved_cy == 0 && s.saved_cx == 3);
    screen_free(&s);
}

/* The scrollback written out as text. */
static void test_write_scrollback(void) {
    Screen s;
    char *text = NULL;
    size_t len = 0;
    screen_init(&s, 6, 2);
    FILE *out = open_memstream(&text, &len);
    screen_write_scrollback(&s, out);
    fclose(out);
    CHECK_STR(text, "");
    free(text);

    put_line(&s, "one");
    put_line(&s, "");
    put_line(&s, "  3  ");
    put_text(&s, "longer than six");
    screen_scroll_view(&s, 2); /* where the view is makes no difference */
    out = open_memstream(&text, &len);
    screen_write_scrollback(&s, out);
    fclose(out);
    CHECK_STR(text, "one\n\n  3\nlonger\n");
    CHECK_STR(rows(&s), "  3|longer");
    free(text);
    screen_free(&s);
}

void test_screen(void) {
    test_wrap();
    test_erase_across_wrap();
    test_move();
    test_erase();
    test_painted_over();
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
    test_scrollback();
    test_scrollback_sources();
    test_hand_over();
    test_resize_saved_cursor();
    test_write_scrollback();
}

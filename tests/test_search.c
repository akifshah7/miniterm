#include <stdlib.h>

#include "search.h"
#include "select.h"
#include "test.h"
#include "util.h"

/* The characters of a text that is UTF-8. */
static int decode(const char *text, uint32_t *chars, int max) {
    const unsigned char *p = (const unsigned char *)text;
    size_t left = strlen(text);
    int len = 0;
    while (left > 0 && len < max) {
        size_t n = utf8_decode(p, left, &chars[len]);
        if (n == 0) {
            break;
        }
        len++;
        p += n;
        left -= n;
    }
    return len;
}

static void put_text(Screen *s, const char *text) {
    uint32_t chars[128];
    int len = decode(text, chars, 128);
    for (int i = 0; i < len; i++) {
        screen_put(s, chars[i]);
    }
}

static void put_line(Screen *s, const char *text) {
    put_text(s, text);
    screen_carriage_return(s);
    screen_linefeed(s);
}

/* Where a text is found from a cell, up or down, as
 * "line:col-line:col": its first cell and the edge after its last. "none"
 * when it is not found, and then the two places must not have been
 * touched. */
static const char *found(const Screen *s, const char *text, int64_t line, int col, bool up) {
    static char buf[64];
    uint32_t chars[64];
    int len = decode(text, chars, 64);
    Pos start = {-7, -7}, end = {-7, -7};
    if (search_find(s, chars, len, (Pos){line, col}, up, &start, &end)) {
        snprintf(buf, sizeof buf, "%d:%d-%d:%d", (int)start.line, start.col, (int)end.line,
                 end.col);
    } else {
        CHECK(start.line == -7 && start.col == -7 && end.line == -7 && end.col == -7);
        snprintf(buf, sizeof buf, "none");
    }
    return buf;
}

/* The same, looking up from the end of everything. */
static const char *last(const Screen *s, const char *text) {
    return found(s, text, s->scrolled_off + s->rows - 1, s->cols, true);
}

/* The selected text; "(none)" when nothing is selected. */
static const char *selected(const Screen *s) {
    static char buf[512];
    char *text = select_text(s);
    snprintf(buf, sizeof buf, "%s", text ? text : "(none)");
    free(text);
    return buf;
}

/* Where the box's hit begins, as "line:col"; "none" without a hit. */
static const char *hit(const Search *q) {
    static char buf[32];
    if (q->found) {
        snprintf(buf, sizeof buf, "%d:%d", (int)q->hit_start.line, q->hit_start.col);
    } else {
        snprintf(buf, sizeof buf, "none");
    }
    return buf;
}

static void test_find(void) {
    Screen s;
    screen_init(&s, 12, 4);
    put_line(&s, "one foo two");
    put_line(&s, "Foo and FOO");
    put_line(&s, "bar");
    put_text(&s, "foo");

    /* Up: the last place that begins at or before the cell. */
    CHECK_STR(last(&s, "foo"), "3:0-3:3");
    CHECK_STR(found(&s, "foo", 2, 12, true), "1:8-1:11");
    CHECK_STR(found(&s, "foo", 1, 8, true), "1:8-1:11");
    CHECK_STR(found(&s, "foo", 1, 7, true), "1:0-1:3");
    CHECK_STR(found(&s, "foo", 0, 4, true), "0:4-0:7");
    CHECK_STR(found(&s, "foo", 0, 3, true), "none");
    /* Down: the first place that begins after it. */
    CHECK_STR(found(&s, "foo", 0, 0, false), "0:4-0:7");
    CHECK_STR(found(&s, "foo", 0, 4, false), "1:0-1:3");
    CHECK_STR(found(&s, "foo", 1, 0, false), "1:8-1:11");
    CHECK_STR(found(&s, "foo", 1, 8, false), "3:0-3:3");
    CHECK_STR(found(&s, "foo", 3, 0, false), "none");

    /* Small letters match in either case; with a capital among them, the
     * text matches as it is written. */
    CHECK_STR(last(&s, "and foo"), "1:4-1:11");
    CHECK_STR(last(&s, "Foo"), "1:0-1:3");
    CHECK_STR(last(&s, "FOO"), "1:8-1:11");
    CHECK_STR(last(&s, "fOo"), "none");

    /* The blanks after the end of a line are not text; blanks between two
     * words are. */
    CHECK_STR(last(&s, "foo "), "1:0-1:4");
    CHECK_STR(last(&s, "two "), "none");
    CHECK_STR(last(&s, "bar "), "none");
    CHECK_STR(last(&s, " "), "1:7-1:8");

    /* A text never reaches from one line into the next. */
    CHECK_STR(last(&s, "twoFoo"), "none");
    CHECK_STR(last(&s, "barfoo"), "none");

    /* From past the last line is from its end; before the first line
     * there is nothing. No text is found nowhere. */
    CHECK_STR(found(&s, "bar", 99, 0, true), "2:0-2:3");
    CHECK_STR(found(&s, "bar", 99, 0, false), "none");
    CHECK_STR(found(&s, "bar", -1, 0, true), "none");
    CHECK_STR(found(&s, "bar", -1, 0, false), "none");
    CHECK_STR(last(&s, ""), "none");
    CHECK_STR(last(&s, "one foo two and more"), "none");

    /* A cell in the empty rest of a row counts as the row's end. */
    CHECK_STR(found(&s, "bar", 2, 7, true), "2:0-2:3");
    CHECK_STR(found(&s, "foo", 2, 7, false), "3:0-3:3");

    /* Characters outside ASCII match themselves and nothing else. */
    screen_carriage_return(&s);
    screen_put(&s, 0xC9); /* E with acute, capital and small */
    screen_put(&s, 0xE9);
    uint32_t small[] = {0xE9}, capital[] = {0xC9};
    Pos start, end;
    CHECK(search_find(&s, small, 1, (Pos){3, 12}, true, &start, &end) && start.col == 1);
    CHECK(search_find(&s, capital, 1, (Pos){3, 12}, true, &start, &end) && start.col == 0);
    screen_free(&s);
}

/* A line that ran over the right edge is one line. */
static void test_wrapped(void) {
    Screen s;
    screen_init(&s, 6, 4);
    put_line(&s, "abcdefghij");
    put_line(&s, "kl    mn");
    CHECK_STR(last(&s, "efgh"), "0:4-1:2");
    CHECK_STR(last(&s, "fg"), "0:5-1:1");
    CHECK_STR(last(&s, "ghij"), "1:0-1:4");
    CHECK_STR(last(&s, "abcdefghij"), "0:0-1:4");
    CHECK_STR(last(&s, "ijkl"), "none");
    /* The blanks at the end of a row that runs on are between two words. */
    CHECK_STR(last(&s, "l    m"), "2:1-3:1");
    /* At or before a cell of the second row is also all of the first. */
    CHECK_STR(found(&s, "ef", 1, 0, true), "0:4-0:6");
    CHECK_STR(found(&s, "fg", 1, 0, true), "0:5-1:1");
    CHECK_STR(found(&s, "gh", 0, 5, true), "none");
    CHECK_STR(found(&s, "gh", 0, 5, false), "1:0-1:2");

    /* What is found is what a selection of those places holds. */
    screen_select(&s, (Pos){0, 4}, (Pos){1, 2});
    CHECK_STR(selected(&s), "efgh");
    screen_free(&s);

    /* Places that overlap are each a place. */
    screen_init(&s, 3, 3);
    put_text(&s, "aaaaa");
    CHECK_STR(last(&s, "aa"), "1:0-1:2");
    CHECK_STR(found(&s, "aa", 0, 2, true), "0:2-1:1");
    CHECK_STR(found(&s, "aa", 0, 1, true), "0:1-0:3");
    CHECK_STR(found(&s, "aa", 0, 1, false), "0:2-1:1");
    screen_free(&s);
}

/* A program paints over the row a line ran on into: the two rows are two
 * lines, to a search and to a selection. A line editor that goes on with
 * the line does not part them. */
static void test_painted_over(void) {
    Screen s;
    screen_init(&s, 8, 3);
    put_text(&s, "AAAAAAAABB");
    CHECK_STR(last(&s, "AB"), "0:7-1:1");
    screen_move_to(&s, 0, 1);
    put_text(&s, "ZZ");
    CHECK_STR(last(&s, "AZ"), "none");
    CHECK_STR(last(&s, "ZZ"), "1:0-1:2");
    screen_select(&s, (Pos){0, 6}, (Pos){1, 2});
    CHECK_STR(selected(&s), "AA\nZZ");
    screen_free(&s);

    screen_init(&s, 8, 3);
    put_text(&s, "AAAAAAAABB");
    screen_carriage_return(&s);
    screen_erase_line(&s, ERASE_AFTER);
    put_text(&s, "ZZ");
    CHECK_STR(last(&s, "AZ"), "0:7-1:1");
    screen_select(&s, (Pos){0, 6}, (Pos){1, 2});
    CHECK_STR(selected(&s), "AAZZ");
    screen_free(&s);
}

/* The lines that have scrolled off the top are looked through like the
 * grid's. */
static void test_kept(void) {
    Screen s;
    char line[32];
    screen_init(&s, 8, 3);
    for (int i = 1; i <= 10; i++) {
        snprintf(line, sizeof line, "line %d", i);
        put_line(&s, line);
    }
    CHECK(s.scrollback_count == 8 && s.scrolled_off == 8);
    CHECK_STR(last(&s, "line 3"), "2:0-2:6");
    CHECK_STR(last(&s, "ne 1"), "9:2-9:6");
    CHECK_STR(found(&s, "ne 1", 8, 8, true), "0:2-0:6");
    CHECK_STR(found(&s, "line", 0, 0, false), "1:0-1:4");
    CHECK_STR(found(&s, "line 9", 0, 0, false), "8:0-8:6");
    /* Where the view is makes no difference to what is found. */
    screen_scroll_view(&s, 5);
    CHECK_STR(last(&s, "line 3"), "2:0-2:6");
    CHECK_STR(last(&s, "ne 1"), "9:2-9:6");
    screen_free(&s);

    /* A line whose first row is kept and whose second is in the grid. */
    screen_init(&s, 4, 2);
    put_line(&s, "abcdefgh");
    CHECK(s.scrollback_count == 1);
    CHECK_STR(last(&s, "cdef"), "0:2-1:2");
    screen_free(&s);

    /* A kept line wider than the window is shown without its end, so the
     * row after it does not follow on what is shown; in a window as wide
     * as it was, it does again. */
    screen_init(&s, 8, 2);
    put_line(&s, "abcdefghijkl");
    CHECK_STR(last(&s, "ghij"), "0:6-1:2");
    screen_resize(&s, 4, 2);
    CHECK_STR(last(&s, "abcd"), "0:0-0:4");
    CHECK_STR(last(&s, "ijkl"), "1:0-1:4");
    CHECK_STR(last(&s, "dijk"), "none");
    CHECK_STR(last(&s, "ghij"), "none");
    screen_resize(&s, 8, 2);
    CHECK_STR(last(&s, "ghij"), "0:6-1:2");
    /* In a wider one the kept row is shorter than the window and still
     * runs on. */
    screen_resize(&s, 10, 2);
    CHECK_STR(last(&s, "ghij"), "0:6-1:2");
    screen_free(&s);
}

/* Thirty lines, "item 1" to "item 30", in a window of four rows: lines 0
 * to 26 are kept, the grid has 27 to 29 and an empty row. */
static void thirty_items(Screen *s) {
    char line[32];
    screen_init(s, 10, 4);
    for (int i = 1; i <= 30; i++) {
        snprintf(line, sizeof line, "item %d", i);
        put_line(s, line);
    }
}

static void test_box(void) {
    Screen s;
    Search q = {0};
    thirty_items(&s);
    CHECK(s.scrolled_off == 27 && s.view_up == 0);

    /* Opening the box selects and moves nothing. */
    search_open(&q, &s);
    CHECK(q.open && q.len == 0 && !q.found && !s.selected && s.view_up == 0);
    CHECK(q.origin.line == 30);
    search_step(&q, &s, true);
    search_erase(&q, &s);
    CHECK(q.len == 0 && !q.found && !s.selected);

    /* The nearest hit above is in the window: it is selected and the view
     * stays. */
    search_type(&q, &s, "item 2");
    CHECK_STR(hit(&q), "28:0");
    CHECK_STR(selected(&s), "item 2");
    CHECK(s.sel_start.line == 28 && s.sel_end.line == 28 && s.sel_end.col == 6);
    CHECK(s.view_up == 0);

    /* One more letter and the nearest is far up: the view goes there,
     * with the hit in the middle row. */
    search_type(&q, &s, "1");
    CHECK_STR(hit(&q), "20:0");
    CHECK_STR(selected(&s), "item 21");
    CHECK(s.view_up == 9 && screen_view_top(&s) == 18);

    /* There is no other further up or down: the hit stays. */
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "20:0");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "20:0");
    CHECK_STR(selected(&s), "item 21");
    CHECK(s.view_up == 9);

    /* With the letter taken off again, the nearest is the first one. */
    search_erase(&q, &s);
    CHECK_STR(hit(&q), "28:0");
    CHECK(s.view_up == 1 && screen_view_top(&s) == 26);

    /* Up from hit to hit; the view moves only when the hit leaves it. */
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "27:0");
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "26:0");
    CHECK(s.view_up == 1);
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "25:0");
    CHECK(s.view_up == 4 && screen_view_top(&s) == 23);

    /* A longer text is looked for from the hit, so a hit that still fits
     * stays; one that does not gives way to the next above. */
    search_type(&q, &s, "6");
    CHECK_STR(hit(&q), "25:0");
    CHECK_STR(selected(&s), "item 26");
    search_erase(&q, &s);
    search_type(&q, &s, "3");
    CHECK_STR(hit(&q), "22:0");
    CHECK_STR(selected(&s), "item 23");

    /* Not found: the hit is no longer selected and the view stays. One
     * character less and it is back. */
    int view = s.view_up;
    search_type(&q, &s, "z");
    CHECK(!q.found && !s.selected && s.view_up == view && q.len == 8);
    search_step(&q, &s, true);
    search_step(&q, &s, false);
    CHECK(!q.found && !s.selected && s.view_up == view);
    search_erase(&q, &s);
    CHECK_STR(hit(&q), "22:0");
    CHECK_STR(selected(&s), "item 23");

    /* Down again, past where the search began. */
    search_erase(&q, &s);
    CHECK_STR(hit(&q), "25:0");
    search_step(&q, &s, false);
    search_step(&q, &s, false);
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "28:0");
    CHECK(s.view_up == 2 && screen_view_top(&s) == 25);
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "28:0");

    /* The view can be moved away by hand; stepping where there is no
     * further hit brings the one there is back into the window. */
    screen_scroll_view(&s, 20);
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "28:0");
    CHECK(s.view_up == 1);

    /* Closing the box leaves the hit selected and the view alone. */
    search_close(&q);
    CHECK(!q.open && s.view_up == 1);
    CHECK_STR(selected(&s), "item 2");

    /* A box opened while the view is scrolled back looks up from the
     * last row the window shows, not from where the shell writes. */
    screen_scroll_view(&s, 9);
    CHECK(s.view_up == 10 && screen_view_top(&s) == 17);
    search_open(&q, &s);
    CHECK(q.len == 0 && !q.found && q.origin.line == 20);
    search_type(&q, &s, "item");
    CHECK_STR(hit(&q), "20:0");
    CHECK(s.view_up == 10);

    /* A selection that is not the hit is not the search's to give up. */
    screen_select(&s, (Pos){18, 0}, (Pos){18, 4});
    search_type(&q, &s, "zz");
    CHECK(!q.found);
    CHECK_STR(selected(&s), "item");
    screen_free(&s);
}

/* Several hits in one row, and in the two rows of one line: each is a
 * step. */
static void test_steps(void) {
    Screen s;
    Search q = {0};
    screen_init(&s, 8, 4);
    put_line(&s, "ab ab ab");
    put_text(&s, "xxxxxxxabab");
    search_open(&q, &s);
    search_type(&q, &s, "ab");
    CHECK_STR(hit(&q), "2:1");
    /* The next one up begins in the last cell of the row above. */
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "1:7");
    CHECK(s.sel_start.line == 1 && s.sel_start.col == 7 && s.sel_end.line == 2 &&
          s.sel_end.col == 1);
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:6");
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:3");
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:0");
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:0");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "0:3");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "0:6");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "1:7");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "2:1");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "2:1");
    screen_free(&s);
}

/* What is typed into the box. */
static void test_typing(void) {
    Screen s;
    Search q = {0};
    screen_init(&s, 10, 2);
    search_open(&q, &s);
    /* Control characters and bytes that are not UTF-8 are left out. */
    search_type(&q, &s, "a\x01" "b\x7f\xff\xc3\xa9\x1b\xe2\x82\xac\xc2\x85");
    CHECK(q.len == 4 && q.text[0] == 'a' && q.text[1] == 'b' && q.text[2] == 0xE9 &&
          q.text[3] == 0x20AC);
    search_erase(&q, &s);
    search_erase(&q, &s);
    CHECK(q.len == 2 && q.text[1] == 'b');
    /* The box is full at SEARCH_MAX characters. */
    for (int i = 0; i < SEARCH_MAX; i++) {
        search_type(&q, &s, "xy");
    }
    CHECK(q.len == SEARCH_MAX && q.text[SEARCH_MAX - 1] == 'y' && q.text[2] == 'x');
    /* Opening it again empties it. */
    search_open(&q, &s);
    CHECK(q.len == 0);
    screen_free(&s);
}

/* The hit is a selection, and the screen gives a selection up when its
 * text changes. The search then starts over from where it stood. */
static void test_changes(void) {
    Screen s;
    Search q = {0};
    screen_init(&s, 10, 4);
    put_line(&s, "red one");
    put_line(&s, "red two");
    put_text(&s, "red three");
    search_open(&q, &s);
    search_type(&q, &s, "red");
    CHECK_STR(hit(&q), "2:0");
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "1:0");
    /* The hit is written over. */
    screen_move_to(&s, 0, 1);
    put_text(&s, "xxx");
    CHECK(!s.selected);
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:0");
    CHECK_STR(selected(&s), "red");
    /* Writing beside the hit leaves it selected. */
    screen_move_to(&s, 4, 0);
    put_text(&s, "1");
    CHECK_STR(selected(&s), "red");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "2:0");
    screen_free(&s);

    /* The hit's line is dropped from a full scrollback: nothing is left
     * at or above where the search stood. */
    screen_init(&s, 10, 2);
    screen_set_scrollback(&s, 3);
    put_line(&s, "needle");
    put_line(&s, "hay 1");
    put_line(&s, "hay 2");
    search_open(&q, &s);
    search_type(&q, &s, "needle");
    CHECK_STR(hit(&q), "0:0");
    CHECK_STR(selected(&s), "needle");
    put_line(&s, "hay 3");
    CHECK(screen_first_line(&s) == 0 && s.selected);
    put_line(&s, "hay 4");
    CHECK(screen_first_line(&s) == 1 && !s.selected);
    search_step(&q, &s, true);
    CHECK(!q.found && !s.selected);
    search_step(&q, &s, false);
    CHECK(!q.found && !s.selected);
    /* Other text is still found from there on down, not up. */
    search_erase(&q, &s);
    CHECK(q.len == 5 && !q.found);
    screen_free(&s);

    /* A program that fills the window has a screen of its own: the same
     * text is looked for on the screen that is shown now. */
    Screen shell, other;
    screen_init(&shell, 10, 3);
    screen_init(&other, 10, 3);
    put_line(&shell, "here");
    put_line(&other, "");
    put_text(&other, "or here");
    search_open(&q, &shell);
    search_type(&q, &shell, "here");
    CHECK_STR(hit(&q), "0:0");
    search_again(&q, &other);
    CHECK_STR(hit(&q), "1:3");
    CHECK_STR(selected(&other), "here");
    screen_free(&shell);
    screen_free(&other);
}

#define ACUTE "\xcc\x81"   /* U+0301, a combining acute accent */
#define DOT_UNDER "\xcc\xa3" /* U+0323, a combining dot below */
#define E_ACUTE "\xc3\xa9" /* U+00E9, the two as one character */
#define NI "\xe6\x97\xa5"  /* U+65E5, U+672C and U+8A9E: two cells each */
#define HON "\xe6\x9c\xac"
#define GO "\xe8\xaa\x9e"

/* Characters that are not one cell each: the text is compared with the
 * characters, and what is found is given in cells. */
static void test_characters(void) {
    Screen s;
    Search q = {0};
    screen_init(&s, 16, 5);
    put_line(&s, "ab" NI HON GO "cd");              /* a0 b1 2-3 4-5 6-7 c8 d9 */
    put_line(&s, "cafe" ACUTE " cafe caf" E_ACUTE); /* 0-3, 5-8, 10-13 */
    put_line(&s, "x" ACUTE DOT_UNDER "y");
    /* Fifteen letters and one cell left, which a wide character does not
     * fit in: it goes to the next row, and the line is one line. */
    put_text(&s, "abcdefghijklmno" NI HON);
    CHECK(s.lines[3].wrapped && s.lines[3].cells[15].ch == CELL_NONE && s.cy == 4 && s.cx == 4);

    /* A wide character is one character, and the hit takes both its
     * cells. */
    CHECK_STR(found(&s, NI HON, 2, 16, true), "0:2-0:6");
    CHECK_STR(found(&s, HON GO "c", 2, 16, true), "0:4-0:9");
    CHECK_STR(found(&s, GO, 4, 16, true), "0:6-0:8");
    CHECK_STR(found(&s, "b" NI, 4, 16, true), "0:1-0:4");
    /* Its second cell is a place to look from like its first. */
    CHECK_STR(found(&s, HON, 0, 5, true), "0:4-0:6");
    CHECK_STR(found(&s, HON, 0, 4, true), "0:4-0:6");
    CHECK_STR(found(&s, HON, 0, 3, true), "none");
    CHECK_STR(found(&s, HON, 0, 2, false), "0:4-0:6");
    CHECK_STR(found(&s, HON, 0, 3, false), "0:4-0:6");
    CHECK_STR(found(&s, HON, 0, 4, false), "4:2-4:4");
    CHECK_STR(found(&s, HON, 0, 5, false), "4:2-4:4");

    /* Across the edge where the wide character did not fit: the cell left
     * over there is no character. */
    CHECK_STR(last(&s, "no" NI HON), "3:13-4:4");
    CHECK_STR(last(&s, "o" NI), "3:14-4:2");
    CHECK_STR(found(&s, "o", 3, 15, true), "3:14-3:15");
    CHECK_STR(found(&s, NI, 3, 15, false), "4:0-4:2");
    CHECK_STR(found(&s, NI, 4, 0, false), "none");

    /* A mark is a character after the one it is on. A letter does not
     * find the letter with a mark, in either way of writing that, and a
     * mark alone finds nothing. */
    CHECK_STR(last(&s, "cafe"), "1:5-1:9");
    CHECK_STR(found(&s, "cafe", 1, 4, true), "none");
    CHECK_STR(last(&s, "cafe" ACUTE), "1:0-1:4");
    CHECK_STR(last(&s, "caf" E_ACUTE), "1:10-1:14");
    CHECK_STR(last(&s, "caf"), "1:10-1:13");
    CHECK_STR(found(&s, "e", 1, 16, true), "1:8-1:9");
    CHECK_STR(found(&s, "e", 1, 7, true), "none");
    CHECK_STR(last(&s, ACUTE), "none");
    CHECK_STR(last(&s, "e" ACUTE " c"), "1:3-1:6");
    /* All the marks of a cell, or none of it. */
    CHECK_STR(last(&s, "x"), "none");
    CHECK_STR(last(&s, "x" ACUTE), "none");
    CHECK_STR(last(&s, "x" ACUTE DOT_UNDER), "2:0-2:1");
    CHECK_STR(last(&s, "x" ACUTE DOT_UNDER "y"), "2:0-2:2");
    CHECK_STR(last(&s, DOT_UNDER "y"), "none");
    CHECK_STR(last(&s, "y"), "2:1-2:2");

    /* The box: the hit is selected whole, and from hit to hit. */
    search_open(&q, &s);
    search_type(&q, &s, NI);
    search_type(&q, &s, HON);
    CHECK(q.len == 2);
    CHECK_STR(hit(&q), "4:0");
    CHECK_STR(selected(&s), NI HON);
    CHECK(s.sel_end.line == 4 && s.sel_end.col == 4);
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:2");
    CHECK_STR(selected(&s), NI HON);
    CHECK(s.sel_end.line == 0 && s.sel_end.col == 6);
    search_step(&q, &s, true);
    CHECK_STR(hit(&q), "0:2");
    search_step(&q, &s, false);
    CHECK_STR(hit(&q), "4:0");
    search_erase(&q, &s);
    CHECK(q.len == 1);
    CHECK_STR(selected(&s), NI);
    search_close(&q);

    /* Backspace takes a character with the marks on it. */
    search_open(&q, &s);
    search_type(&q, &s, "x" ACUTE DOT_UNDER);
    CHECK(q.len == 3);
    CHECK_STR(hit(&q), "2:0");
    CHECK_STR(selected(&s), "x" ACUTE DOT_UNDER);
    search_type(&q, &s, "y");
    CHECK_STR(selected(&s), "x" ACUTE DOT_UNDER "y");
    search_erase(&q, &s);
    CHECK(q.len == 3);
    search_erase(&q, &s);
    CHECK(q.len == 0 && !q.found);
    search_type(&q, &s, ACUTE);
    CHECK(q.len == 1 && !q.found);
    search_erase(&q, &s);
    CHECK(q.len == 0);
    search_close(&q);
    screen_free(&s);
}

void test_search(void) {
    test_characters();
    test_find();
    test_wrapped();
    test_painted_over();
    test_kept();
    test_box();
    test_steps();
    test_typing();
    test_changes();
}

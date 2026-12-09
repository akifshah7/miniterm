#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "url.h"

static void put_text(Screen *s, const char *text) {
    for (; *text; text++) {
        screen_put(s, (unsigned char)*text);
    }
}

static void put_line(Screen *s, const char *text) {
    put_text(s, text);
    screen_carriage_return(s);
    screen_linefeed(s);
}

/* The address a cell is part of; "none" when it is part of none, and then
 * the two places must not have been touched. */
static const char *at(const Screen *s, int64_t line, int col) {
    static char buf[URL_MAX + 1];
    Pos start = {-7, -7}, end = {-7, -7};
    if (url_at(s, line, col, &start, &end)) {
        char *text = url_text(s, start, end);
        snprintf(buf, sizeof buf, "%s", text);
        free(text);
    } else {
        CHECK(start.line == -7 && start.col == -7 && end.line == -7 && end.col == -7);
        snprintf(buf, sizeof buf, "none");
    }
    return buf;
}

/* Where it begins and ends, as "line:col-line:col": its first cell and
 * the edge after its last. */
static const char *span(const Screen *s, int64_t line, int col) {
    static char buf[64];
    Pos start, end;
    if (url_at(s, line, col, &start, &end)) {
        snprintf(buf, sizeof buf, "%d:%d-%d:%d", (int)start.line, start.col, (int)end.line,
                 end.col);
    } else {
        snprintf(buf, sizeof buf, "none");
    }
    return buf;
}

/* One line of text in a window wide enough for it: the address that the
 * first character of `on` in it is part of. */
static const char *in_line(const char *text, const char *on) {
    static char buf[URL_MAX + 1];
    Screen s;
    screen_init(&s, 120, 2);
    put_text(&s, text);
    const char *found = strstr(text, on);
    snprintf(buf, sizeof buf, "%s", found ? at(&s, 0, (int)(found - text)) : "not in the text");
    screen_free(&s);
    return buf;
}

static void test_where(void) {
    Screen s;
    screen_init(&s, 40, 3);
    put_line(&s, "see https://example.com/a?b=c#d now");
    /* Every cell of it, and none beside it. */
    CHECK_STR(span(&s, 0, 3), "none");
    for (int col = 4; col < 31; col++) {
        CHECK_STR(span(&s, 0, col), "0:4-0:31");
    }
    CHECK_STR(at(&s, 0, 4), "https://example.com/a?b=c#d");
    CHECK_STR(span(&s, 0, 31), "none");
    CHECK_STR(span(&s, 0, 0), "none");
    CHECK_STR(span(&s, 0, 33), "none");
    /* The blank rest of the row, an empty row, and places that are no
     * cell of the window. */
    CHECK_STR(span(&s, 0, 39), "none");
    CHECK_STR(span(&s, 1, 0), "none");
    CHECK_STR(span(&s, 0, -1), "none");
    CHECK_STR(span(&s, 0, 40), "none");
    CHECK_STR(span(&s, 3, 4), "none");
    CHECK_STR(span(&s, -1, 4), "none");
    screen_free(&s);

    /* At the very start of a line and up to its very end. */
    screen_init(&s, 20, 2);
    put_text(&s, "http://example.com/x");
    CHECK_STR(span(&s, 0, 0), "0:0-0:20");
    CHECK_STR(span(&s, 0, 19), "0:0-0:20");
    CHECK_STR(at(&s, 0, 19), "http://example.com/x");
    screen_free(&s);
}

static void test_schemes(void) {
    CHECK_STR(in_line("http://a.example", "a."), "http://a.example");
    CHECK_STR(in_line("https://a.example", "a."), "https://a.example");
    CHECK_STR(in_line("ftp://a.example/f", "a."), "ftp://a.example/f");
    CHECK_STR(in_line("file:///etc/hosts", "etc"), "file:///etc/hosts");
    CHECK_STR(in_line("HTTPS://A.EXAMPLE", "A."), "HTTPS://A.EXAMPLE");
    CHECK_STR(in_line("Http://a.example", "a."), "Http://a.example");
    /* Not one of them, or not all of one. */
    CHECK_STR(in_line("gopher://a.example", "a."), "none");
    CHECK_STR(in_line("mailto:me@a.example", "a."), "none");
    CHECK_STR(in_line("www.a.example", "a."), "none");
    CHECK_STR(in_line("https:/a.example", "a."), "none");
    CHECK_STR(in_line("https//a.example", "a."), "none");
    CHECK_STR(in_line("a.example/https", "a."), "none");
    /* A scheme is the start of a word. After a letter or a digit it is
     * the end of one; after anything else it begins an address. */
    CHECK_STR(in_line("xhttps://a.example", "a."), "none");
    CHECK_STR(in_line("2https://a.example", "a."), "none");
    CHECK_STR(in_line("shttp://a.example", "a."), "none");
    CHECK_STR(in_line("git+https://a.example", "a."), "https://a.example");
    CHECK_STR(in_line("git+https://a.example", "git"), "none");
    CHECK_STR(in_line("url=https://a.example", "a."), "https://a.example");
    CHECK_STR(in_line("url=https://a.example", "url"), "none");
    /* A scheme with nothing after it is no address. */
    CHECK_STR(in_line("https:// and", "https"), "none");
    CHECK_STR(in_line("a url like https://...", "https"), "none");
    CHECK_STR(in_line("https://.", "https"), "none");
    CHECK_STR(in_line("https://a", "https"), "https://a");
    /* One that has another in it is one address, wherever the pointer
     * is. */
    CHECK_STR(in_line("https://a.example/?u=https://b.example/c d", "b."),
              "https://a.example/?u=https://b.example/c");
    CHECK_STR(in_line("https://a.example/?u=https://b.example/c d", "a."),
              "https://a.example/?u=https://b.example/c");
    CHECK_STR(in_line("http://,https://b.example c", "b."), "http://,https://b.example");
}

static void test_ends(void) {
    /* What ends an address. */
    CHECK_STR(in_line("https://a.example/x y", "a."), "https://a.example/x");
    CHECK_STR(in_line("\"https://a.example/x\"", "a."), "https://a.example/x");
    CHECK_STR(in_line("<https://a.example/x>", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x|y", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x\\y", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x`", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/{x}", "a."), "https://a.example/");
    CHECK_STR(in_line("https://a.example/x^", "a."), "https://a.example/x");
    /* Every character an address is written with goes on with it. */
    CHECK_STR(in_line("https://u:p@a.example:8080/~b/c-d_e.f?g=h&i=%20+j#k!$'(l)*m,n;o=", "a."),
              "https://u:p@a.example:8080/~b/c-d_e.f?g=h&i=%20+j#k!$'(l)*m,n;o=");
    CHECK_STR(in_line("http://[::1]:8080/x", "8080"), "http://[::1]:8080/x");

    /* The end of the sentence is not the end of the address. */
    CHECK_STR(in_line("https://a.example/x.", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x, and", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x; and", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x: and", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x!", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x?", "a."), "https://a.example/x");
    CHECK_STR(in_line("'https://a.example/x'", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x...", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x?!.", "a."), "https://a.example/x");
    /* The same characters inside it stay. */
    CHECK_STR(in_line("https://a.example/x.y,z;w:v!u?t's", "a."),
              "https://a.example/x.y,z;w:v!u?t's");
    /* What was taken off is not part of it: the pointer on it is on
     * nothing. */
    CHECK_STR(in_line("https://a.example/x. ", "x."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/x. ", ". "), "none");
    CHECK_STR(in_line("(https://a.example/x) ", ") "), "none");

    /* A closing bracket with no opening one in the address belongs to
     * what is around it. */
    CHECK_STR(in_line("(https://a.example/x)", "a."), "https://a.example/x");
    CHECK_STR(in_line("(https://a.example/x)", "("), "none");
    CHECK_STR(in_line("[https://a.example/x]", "a."), "https://a.example/x");
    CHECK_STR(in_line("[text](https://a.example/x).", "a."), "https://a.example/x");
    CHECK_STR(in_line("(see https://a.example/x_(y))", "a."), "https://a.example/x_(y)");
    CHECK_STR(in_line("https://a.example/x_(y)", "a."), "https://a.example/x_(y)");
    CHECK_STR(in_line("https://a.example/x_(y).", "a."), "https://a.example/x_(y)");
    CHECK_STR(in_line("https://a.example/x_(y),)", "a."), "https://a.example/x_(y)");
    CHECK_STR(in_line("https://a.example/x]])", "a."), "https://a.example/x");
    CHECK_STR(in_line("https://a.example/(x", "a."), "https://a.example/(x");
    CHECK_STR(in_line("http://[::1]/", "1"), "http://[::1]/");
}

/* An address that runs over the right edge is one address. */
static void test_wrapped(void) {
    Screen s;
    screen_init(&s, 10, 6);
    put_line(&s, "a https://example.com/one/two/three b");
    put_line(&s, "https://");
    put_line(&s, "x.example");
    /* Rows 0 to 3: "a https://", "example.co", "m/one/two/", "three b". */
    for (int col = 2; col < 10; col++) {
        CHECK_STR(span(&s, 0, col), "0:2-3:5");
    }
    for (int col = 0; col < 10; col++) {
        CHECK_STR(span(&s, 1, col), "0:2-3:5");
        CHECK_STR(span(&s, 2, col), "0:2-3:5");
    }
    CHECK_STR(span(&s, 3, 0), "0:2-3:5");
    CHECK_STR(span(&s, 3, 4), "0:2-3:5");
    CHECK_STR(at(&s, 2, 5), "https://example.com/one/two/three");
    CHECK_STR(span(&s, 3, 5), "none");
    CHECK_STR(span(&s, 3, 6), "none");
    CHECK_STR(span(&s, 0, 0), "none");
    /* Two rows that are two lines are not read as one: the scheme alone
     * is no address, and what stands under it does not begin with one. */
    CHECK_STR(span(&s, 4, 3), "none");
    CHECK_STR(span(&s, 5, 3), "none");
    screen_free(&s);

    /* An address that ends in the last column, with other text in the
     * next row: the edge after it is the right edge. */
    screen_init(&s, 10, 3);
    put_line(&s, "http://a.b");
    put_line(&s, "c");
    CHECK_STR(span(&s, 0, 9), "0:0-0:10");
    CHECK_STR(span(&s, 1, 0), "none");
    screen_free(&s);

    /* A row that is full and does not run on, and an address that
     * begins the next: nothing of the row above belongs to it. */
    screen_init(&s, 10, 3);
    put_line(&s, "abcdefghij");
    put_line(&s, "http://x.y");
    CHECK_STR(span(&s, 1, 4), "1:0-1:10");
    CHECK_STR(span(&s, 1, 0), "1:0-1:10");
    CHECK_STR(span(&s, 0, 4), "none");
    screen_free(&s);

    /* A row that was painted over is a line of its own again (the wrap
     * mark is taken off, see screen.h). */
    screen_init(&s, 10, 3);
    put_text(&s, "http://a.b/cdef");
    CHECK_STR(at(&s, 0, 3), "http://a.b/cdef");
    screen_move_to(&s, 0, 1);
    put_text(&s, "xy");
    CHECK_STR(at(&s, 0, 3), "http://a.b");
    CHECK_STR(span(&s, 1, 0), "none");
    screen_free(&s);
}

/* In the kept lines as in the grid, and across from one to the other. */
static void test_kept(void) {
    Screen s;
    screen_init(&s, 12, 2);
    put_line(&s, "http://a.b/c");
    put_line(&s, "x http://d.e/fghijk y");
    put_line(&s, "last");
    /* Lines 0 to 2 are kept: the first address, and "x http://d.e" with
     * "/fghijk y" after it. */
    CHECK(s.scrollback_count == 3 && s.scrolled_off == 3);
    CHECK_STR(span(&s, 0, 5), "0:0-0:12");
    CHECK_STR(span(&s, 1, 5), "1:2-2:7");
    CHECK_STR(span(&s, 2, 3), "1:2-2:7");
    CHECK_STR(at(&s, 2, 3), "http://d.e/fghijk");
    /* Where the view is makes no difference. */
    screen_scroll_view(&s, 3);
    CHECK_STR(span(&s, 2, 3), "1:2-2:7");
    screen_free(&s);

    /* Its first row kept and its second in the grid. */
    screen_init(&s, 8, 2);
    put_line(&s, "http://a.b/c");
    CHECK(s.scrollback_count == 1);
    CHECK_STR(span(&s, 0, 2), "0:0-1:4");
    CHECK_STR(span(&s, 1, 2), "0:0-1:4");
    screen_free(&s);

    /* A kept line wider than the window is shown without its end, and
     * what is shown of the address is all that is found; in a window as
     * wide as the line was, it is whole again. */
    screen_init(&s, 12, 2);
    put_line(&s, "http://a.b/cdefghij");
    CHECK_STR(at(&s, 0, 3), "http://a.b/cdefghij");
    screen_resize(&s, 8, 2);
    CHECK_STR(at(&s, 0, 3), "http://a");
    CHECK_STR(span(&s, 1, 0), "none");
    screen_resize(&s, 12, 2);
    CHECK_STR(at(&s, 0, 3), "http://a.b/cdefghij");
    /* In a wider one the kept row is shorter than the window and still
     * runs on. */
    screen_resize(&s, 14, 2);
    CHECK_STR(span(&s, 0, 3), "0:0-1:7");
    CHECK_STR(at(&s, 1, 3), "http://a.b/cdefghij");
    screen_free(&s);
}

/* A run of address characters is looked through up to URL_MAX of them and
 * no further. */
static void test_long(void) {
    Screen s;
    static char text[URL_MAX + 64], found[URL_MAX + 1];
    const int cols = 100;
    for (int extra = -1; extra <= 1; extra++) {
        /* An address of URL_MAX characters less one, exactly that many,
         * and one more, after a blank. */
        int len = URL_MAX + extra;
        memset(text, 'a', sizeof text);
        memcpy(text, " http://", 8);
        text[1 + len] = '\0';
        screen_init(&s, cols, 4);
        put_text(&s, text);
        int64_t last_row = len / cols;
        snprintf(found, sizeof found, "%s", at(&s, 0, 1));
        CHECK_STR(found, extra <= 0 ? text + 1 : "none");
        CHECK_STR(at(&s, last_row / 2, 50), extra <= 0 ? text + 1 : "none");
        CHECK_STR(at(&s, last_row, len % cols), extra <= 0 ? text + 1 : "none");
        screen_free(&s);
    }
    /* A long run that is no address, with one after it: the run before
     * the blank does not count. */
    memset(text, 'a', sizeof text);
    memcpy(text + URL_MAX + 10, " http://b.c", 12);
    screen_init(&s, cols, 4);
    put_text(&s, text);
    CHECK_STR(at(&s, (URL_MAX + 11) / cols, (URL_MAX + 11) % cols + 8), "http://b.c");
    CHECK_STR(at(&s, (URL_MAX + 9) / cols, (URL_MAX + 9) % cols), "none");
    screen_free(&s);
}

/* Characters that are not one cell each end an address like any other
 * character outside ASCII. */
static void test_characters(void) {
    Screen s;
    screen_init(&s, 40, 4);
    /* A letter with a combining mark on it is not that letter. */
    put_text(&s, "http://a.example/caf");
    screen_put(&s, 'e');
    screen_put(&s, 0x301);
    put_line(&s, "s");
    CHECK(s.lines[0].cells[20].ch == 'e' && s.lines[0].cells[20].marks[0] == 0x301);
    CHECK_STR(at(&s, 0, 3), "http://a.example/caf");
    CHECK_STR(span(&s, 0, 19), "0:0-0:20");
    CHECK_STR(span(&s, 0, 20), "none");
    CHECK_STR(span(&s, 0, 21), "none");
    /* A wide character, in either of its cells. */
    put_text(&s, "see http://b.example/x");
    screen_put(&s, 0x65E5);
    put_line(&s, "y");
    CHECK_STR(at(&s, 1, 21), "http://b.example/x");
    CHECK_STR(span(&s, 1, 21), "1:4-1:22");
    CHECK_STR(span(&s, 1, 22), "none");
    CHECK_STR(span(&s, 1, 23), "none");
    CHECK_STR(span(&s, 1, 24), "none");
    /* An address that begins right after one. */
    screen_put(&s, 0x65E5);
    put_line(&s, "http://c.example");
    CHECK_STR(span(&s, 2, 0), "none");
    CHECK_STR(span(&s, 2, 1), "none");
    CHECK_STR(at(&s, 2, 2), "http://c.example");
    CHECK_STR(span(&s, 2, 17), "2:2-2:18");
    screen_free(&s);

    /* The cell left over at the edge, where a wide character did not fit,
     * ends the address of a line that runs on. */
    screen_init(&s, 10, 3);
    put_text(&s, "ftp://a/b");
    screen_put(&s, 0x65E5);
    put_text(&s, "c");
    CHECK(s.lines[0].wrapped && s.lines[0].cells[9].ch == CELL_NONE);
    CHECK_STR(span(&s, 0, 8), "0:0-0:9");
    CHECK_STR(span(&s, 0, 9), "none");
    CHECK_STR(span(&s, 1, 2), "none");
    screen_free(&s);
}

void test_url(void) {
    test_characters();
    test_where();
    test_schemes();
    test_ends();
    test_wrapped();
    test_kept();
    test_long();
}

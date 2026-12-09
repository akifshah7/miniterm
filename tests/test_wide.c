#define _XOPEN_SOURCE 700
#include <locale.h>
#include <stdlib.h>
#include <wchar.h>

#include "font.h"
#include "render.h"
#include "select.h"
#include "term.h"
#include "test.h"
#include "util.h"
#include "width.h"

/*
 * Characters that are two cells wide, and those that take no cell.
 *
 * The tests write fullwidth capital letters (U+FF21 and on) where they need
 * a wide character, so that a row can be shown as a string of ASCII:
 * put(&s, "aBc") writes a, a fullwidth B and c, and cells() shows the row
 * as "aB>c": the letter in the first cell of a wide character and '>' in
 * its second, '.' for a blank, '_' for a cell that holds no character and
 * is no second half.
 */

static void put(Screen *s, const char *text) {
    for (; *text; text++) {
        unsigned char c = (unsigned char)*text;
        screen_put(s, c == '.' ? ' ' : c >= 'A' && c <= 'Z' ? 0xFF21u + (c - 'A') : c);
    }
}

static const char *cells(const Screen *s, int y) {
    static char buf[128];
    int len;
    const Cell *row = screen_view_row(s, y, &len, NULL);
    for (int x = 0; x < len; x++) {
        uint32_t ch = row[x].ch;
        buf[x] = cell_is_tail(row, x)                ? '>'
                 : ch == CELL_NONE                   ? '_'
                 : ch == ' '                         ? '.'
                 : ch >= 0xFF21 && ch <= 0xFF3A      ? (char)('A' + (ch - 0xFF21))
                 : ch < 0x7F                         ? (char)ch
                                                     : '?';
    }
    buf[len] = '\0';
    return buf;
}

static const char *text_of(const Screen *s, int y) {
    static char buf[512];
    screen_row_text(s, y, buf);
    return buf;
}

/* Sets up a row: a screen of the given size with the text on its first
 * row and the cursor at column x. */
static void row_with(Screen *s, int cols, const char *text, int x) {
    screen_init(s, cols, 3);
    put(s, text);
    screen_move_to(s, x, 0);
}

static void test_table(void) {
    /* One cell: ASCII, Latin-1, box drawing, the replacement character,
     * the euro sign, the soft hyphen. */
    CHECK(char_width('a') == 1 && char_width(0xE9) == 1 && char_width(0xAD) == 1);
    CHECK(char_width(0x2500) == 1 && char_width(0x2588) == 1 && char_width(0xFFFD) == 1);
    CHECK(char_width(0x20AC) == 1 && char_width(0x10FFFF) == 1);
    /* Two: Chinese, Japanese and Korean, fullwidth forms, emoji. */
    CHECK(char_width(0x4E2D) == 2 && char_width(0x65E5) == 2 && char_width(0x3042) == 2);
    CHECK(char_width(0x30AB) == 2 && char_width(0xAC00) == 2 && char_width(0xD7A3) == 2);
    CHECK(char_width(0xFF21) == 2 && char_width(0x3000) == 2 && char_width(0x20000) == 2);
    CHECK(char_width(0x1F600) == 2 && char_width(0x1F468) == 2 && char_width(0x1F3FB) == 2);
    /* The ends of a run. */
    CHECK(char_width(0x10FF) == 1 && char_width(0x1100) == 2 && char_width(0x115F) == 2);
    /* The halfwidth forms beside the fullwidth ones are one cell. */
    CHECK(char_width(0xFF60) == 2 && char_width(0xFF61) == 1 && char_width(0xFF76) == 1);
    /* Signs that are emoji only with a variation selector after them are
     * one cell, and so is each half of a flag. */
    CHECK(char_width(0x2764) == 1 && char_width(0x2600) == 1 && char_width(0x1F1E6) == 1);
    /* None: combining marks, the joiner, variation selectors. */
    CHECK(char_width(0x300) == 0 && char_width(0x301) == 0 && char_width(0x36F) == 0);
    CHECK(char_width(0x200B) == 0 && char_width(0x200D) == 0 && char_width(0xFE0F) == 0);
    CHECK(char_width(0x1160) == 0 && char_width(0x3099) == 0 && char_width(0xE0100) == 0);
    CHECK(char_width(0x2FF) == 1 && char_width(0x370) == 1);

    /* The whole table against the C library, which is what a shell asks:
     * every character there is. One the library does not know (-1) is one
     * cell to a line editor, and so it is here. */
    const char *old = setlocale(LC_CTYPE, NULL);
    char *saved = xstrdup(old ? old : "C");
    if ((setlocale(LC_CTYPE, "C.UTF-8") || setlocale(LC_CTYPE, "en_US.UTF-8")) &&
        wcwidth(0x4E2D) == 2) {
        long compared = 0, differ = 0, wide = 0, none = 0;
        for (uint32_t cp = 0x20; cp <= 0x10FFFF; cp++) {
            if (cp >= 0x7F && cp < 0xA0) {
                continue; /* control characters, which are never written */
            }
            int theirs = wcwidth((wchar_t)cp);
            int expected = theirs == 2 ? 2 : theirs == 0 ? 0 : 1;
            int ours = char_width(cp);
            compared++;
            wide += ours == 2;
            none += ours == 0;
            if (ours != expected && differ++ < 5) {
                fprintf(stderr, "U+%04X is %d cells here and %d to the C library\n", (unsigned)cp,
                        ours, theirs);
            }
        }
        CHECK(differ == 0);
        CHECK(compared == 0x10FFFF - 0x20 + 1 - 0x21);
        printf("     %ld characters have the width the C library gives them: %ld are two cells,\n"
               "     %ld none. (After an upgrade of the C library: make width-table)\n",
               compared, wide, none);
    } else {
        printf("     no UTF-8 locale on this machine: the widths were not compared with the C\n"
               "     library's\n");
    }
    setlocale(LC_CTYPE, saved);
    free(saved);
}

static void test_put(void) {
    Screen s;

    /* Two cells, and the cursor two further on. */
    screen_init(&s, 8, 3);
    CHECK(screen_put(&s, 'a') == 1 && screen_put(&s, 0x65E5) == 2 && screen_put(&s, 'c') == 1);
    CHECK(s.cx == 4 && s.cy == 0);
    CHECK(s.lines[0].cells[1].ch == 0x65E5 && s.lines[0].cells[2].ch == CELL_NONE);
    CHECK(cell_is_tail(s.lines[0].cells, 2) && !cell_is_tail(s.lines[0].cells, 1));
    CHECK(!cell_is_tail(s.lines[0].cells, 0) && !cell_is_tail(s.lines[0].cells, 3));
    /* The text has it once. */
    CHECK_STR(text_of(&s, 0), "a\xe6\x97\xa5" "c");
    /* Both cells have the style it was written in. */
    s.pen = (Style){COLOR_INDEXED(2), COLOR_INDEXED(4), ATTR_BOLD};
    put(&s, "D");
    CHECK(s.lines[0].cells[4].style.bg == COLOR_INDEXED(4) &&
          s.lines[0].cells[5].style.bg == COLOR_INDEXED(4) &&
          s.lines[0].cells[5].style.attrs == ATTR_BOLD);
    CHECK_STR(cells(&s, 0), "a?>cD>..");
    screen_free(&s);

    /* A wide character that ends in the last column: the cursor stays
     * there and the wrap is owed, as after any character written there. */
    screen_init(&s, 6, 3);
    put(&s, "abcdE");
    CHECK_STR(cells(&s, 0), "abcdE>");
    CHECK(s.cx == 5 && s.cy == 0 && s.wrap_pending && !s.lines[0].wrapped);
    put(&s, "f");
    CHECK_STR(cells(&s, 1), "f.....");
    CHECK(s.lines[0].wrapped && s.cx == 1 && s.cy == 1);
    screen_free(&s);

    /* One cell left and a wide character to write: it goes to the next
     * line whole. The cell that is left holds no character; the line runs
     * on, and its text does not have a blank in it for that cell. */
    screen_init(&s, 6, 3);
    put(&s, "abcde");
    CHECK(s.cx == 5 && !s.wrap_pending);
    put(&s, "F");
    CHECK_STR(cells(&s, 0), "abcde_");
    CHECK_STR(cells(&s, 1), "F>....");
    CHECK(s.cx == 2 && s.cy == 1 && !s.wrap_pending && s.lines[0].wrapped);
    CHECK_STR(text_of(&s, 0), "abcde");
    CHECK(screen_find(&s, "abcde\xef\xbc\xa6", false));
    CHECK(!screen_find(&s, "abcde \xef\xbc\xa6", false));
    /* What was in that cell before is gone. */
    screen_move_to(&s, 0, 0);
    put(&s, "ABc");
    CHECK_STR(cells(&s, 0), "A>B>c_");
    screen_move_to(&s, 5, 0);
    put(&s, "x");
    screen_move_to(&s, 5, 0);
    put(&s, "G");
    CHECK_STR(cells(&s, 0), "A>B>c_");
    CHECK_STR(cells(&s, 1), "G>....");
    screen_free(&s);

    /* With the wrap already owed it goes to the next line like any other
     * character, and nothing is left over. */
    screen_init(&s, 6, 3);
    put(&s, "abcdefG");
    CHECK_STR(cells(&s, 0), "abcdef");
    CHECK_STR(cells(&s, 1), "G>....");
    screen_free(&s);

    /* On the last row the screen scrolls for it. */
    screen_init(&s, 4, 2);
    put(&s, "abcdefgH");
    CHECK_STR(cells(&s, 0), "efg_");
    CHECK_STR(cells(&s, 1), "H>..");
    CHECK(s.scrollback_count == 1 && s.cy == 1 && s.cx == 2);
    screen_free(&s);

    /* A screen two cells wide holds one to a row; one cell wide, none. */
    screen_init(&s, 2, 3);
    put(&s, "ABc");
    CHECK_STR(cells(&s, 0), "A>");
    CHECK_STR(cells(&s, 1), "B>");
    CHECK_STR(cells(&s, 2), "c.");
    screen_free(&s);
    screen_init(&s, 1, 3);
    CHECK(screen_put(&s, 0x65E5) == 0);
    CHECK(s.cx == 0 && s.cy == 0 && !s.wrap_pending && s.lines[0].cells[0].ch == ' ');
    CHECK(screen_put(&s, 'a') == 1);
    screen_free(&s);

    /* A character that takes no cell moves nothing, also not when a wrap
     * is owed. It stays with the character before it (test_marks.c). */
    screen_init(&s, 4, 3);
    put(&s, "ab");
    CHECK(screen_put(&s, 0x301) == 0 && screen_put(&s, 0x200D) == 0 && screen_put(&s, 0xFE0F) == 0);
    CHECK(s.cx == 2 && s.cy == 0);
    CHECK_STR(cells(&s, 0), "ab..");
    put(&s, "cd");
    CHECK(s.wrap_pending && screen_put(&s, 0x301) == 0 && s.wrap_pending && s.cy == 0);
    screen_free(&s);
}

static void test_halves(void) {
    Screen s;

    /* Writing over either half of a wide character leaves a blank where
     * the other half was. */
    row_with(&s, 8, "aBc", 1);
    put(&s, "x");
    CHECK_STR(cells(&s, 0), "ax.c....");
    screen_free(&s);
    row_with(&s, 8, "aBc", 2);
    put(&s, "y");
    CHECK_STR(cells(&s, 0), "a.yc....");
    screen_free(&s);
    /* A wide one over the second half of one and the first of the next. */
    row_with(&s, 8, "ABC", 1);
    put(&s, "D");
    CHECK_STR(cells(&s, 0), ".D>.C>..");
    CHECK(s.cx == 3);
    screen_free(&s);
    /* Over a whole one, and over two narrow ones: nothing else changes. */
    row_with(&s, 8, "ABcd", 2);
    put(&s, "E");
    screen_move_to(&s, 4, 0);
    put(&s, "F");
    CHECK_STR(cells(&s, 0), "A>E>F>..");
    screen_free(&s);
    /* The blank keeps the colours the half had. */
    screen_init(&s, 8, 3);
    s.pen = (Style){COLOR_DEFAULT, COLOR_INDEXED(1), 0};
    put(&s, "A");
    s.pen = (Style){0};
    screen_move_to(&s, 1, 0);
    put(&s, "x");
    CHECK(s.lines[0].cells[0].ch == ' ' && s.lines[0].cells[0].style.bg == COLOR_INDEXED(1));
    CHECK(s.lines[0].cells[1].ch == 'x' && s.lines[0].cells[1].style.bg == COLOR_DEFAULT);
    screen_free(&s);

    /* Erasing: half a character erased is the character erased. */
    row_with(&s, 8, "aBcD", 2);
    screen_erase_chars(&s, 1);
    CHECK_STR(cells(&s, 0), "a..cD>..");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 1);
    screen_erase_chars(&s, 1);
    CHECK_STR(cells(&s, 0), "a..cD>..");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 1);
    screen_erase_chars(&s, 2);
    CHECK_STR(cells(&s, 0), "a..cD>..");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 2);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK_STR(cells(&s, 0), "a.......");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 4);
    screen_erase_line(&s, ERASE_BEFORE);
    CHECK_STR(cells(&s, 0), "........");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 1);
    screen_erase_line(&s, ERASE_BEFORE);
    CHECK_STR(cells(&s, 0), "...cD>..");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 2);
    screen_erase_display(&s, ERASE_AFTER);
    CHECK_STR(cells(&s, 0), "a.......");
    screen_free(&s);

    /* Inserting cells: a wide character the gap opens in the middle of is
     * given up, and so is one that is pushed half way off the edge. */
    row_with(&s, 8, "aBcD", 2);
    screen_insert_chars(&s, 1);
    CHECK_STR(cells(&s, 0), "a...cD>.");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 1);
    screen_insert_chars(&s, 2);
    CHECK_STR(cells(&s, 0), "a..B>cD>");
    screen_free(&s);
    row_with(&s, 8, "abcdefG", 0);
    screen_insert_chars(&s, 1);
    CHECK_STR(cells(&s, 0), ".abcdef.");
    screen_free(&s);
    row_with(&s, 8, "abcdefG", 0);
    screen_insert_chars(&s, 2);
    CHECK_STR(cells(&s, 0), "..abcdef");
    screen_free(&s);

    /* Deleting cells: a wide character of which half is deleted leaves a
     * blank for the other half; deleted whole, nothing. */
    row_with(&s, 8, "aBcD", 1);
    screen_delete_chars(&s, 1);
    CHECK_STR(cells(&s, 0), "a.cD>...");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 1);
    screen_delete_chars(&s, 2);
    CHECK_STR(cells(&s, 0), "acD>....");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 2);
    screen_delete_chars(&s, 1);
    CHECK_STR(cells(&s, 0), "a.cD>...");
    screen_free(&s);
    row_with(&s, 8, "aBcD", 2);
    screen_delete_chars(&s, 3);
    CHECK_STR(cells(&s, 0), "a.......");
    screen_free(&s);

    /* A narrower window: a wide character the new edge cuts in half is
     * given up; one that just fits stays. */
    row_with(&s, 6, "abcdE", 0);
    screen_resize(&s, 5, 3);
    CHECK_STR(cells(&s, 0), "abcd.");
    screen_free(&s);
    row_with(&s, 6, "abcdE", 0);
    screen_resize(&s, 7, 3);
    screen_resize(&s, 6, 3);
    CHECK_STR(cells(&s, 0), "abcdE>");
    screen_free(&s);
}

static void test_text(void) {
    Screen s;
    char *dump = NULL;
    size_t len = 0;

    /* The dump of the cells counts a wide character as its two columns
     * and writes it once. */
    screen_init(&s, 8, 2);
    put(&s, "aB");
    s.pen = (Style){COLOR_INDEXED(1), COLOR_DEFAULT, 0};
    put(&s, "Cd");
    FILE *out = open_memstream(&dump, &len);
    screen_write_cells(&s, out);
    fclose(out);
    CHECK_STR(dump, "1:1-3    fg=default bg=default - \"a\xef\xbc\xa2\"\n"
                    "1:4-6    fg=1       bg=default - \"\xef\xbc\xa3" "d\"\n");
    free(dump);

    /* A line in the scrollback keeps its wide characters; in a window
     * made narrower, the row that shows it ends with the first half of
     * one. Its text has the character all the same. */
    screen_carriage_return(&s);
    screen_linefeed(&s);
    screen_linefeed(&s);
    CHECK(s.scrollback_count == 1);
    dump = NULL;
    out = open_memstream(&dump, &len);
    screen_write_scrollback(&s, out);
    fclose(out);
    CHECK_STR(dump, "a\xef\xbc\xa2\xef\xbc\xa3" "d\n");
    free(dump);
    screen_resize(&s, 4, 2);
    screen_scroll_view(&s, 1);
    int row_len;
    const Cell *row = screen_view_row(&s, 0, &row_len, NULL);
    CHECK(row_len == 4 && row[3].ch == 0xFF23);
    CHECK_STR(text_of(&s, 0), "a\xef\xbc\xa2\xef\xbc\xa3");
    screen_free(&s);
}

static void test_selection(void) {
    Screen s;
    Selector sel = {0};

    /* "ab CDE fg": a, b, a blank, three wide characters, a blank, f, g. */
    screen_init(&s, 12, 3);
    put(&s, "ab.CDE.fg");
    CHECK_STR(cells(&s, 0), "ab.C>D>E>.fg");

    /* A selection never ends between the two cells of a character. */
    screen_select(&s, (Pos){0, 4}, (Pos){0, 6});
    CHECK(s.selected && s.sel_start.col == 3 && s.sel_end.col == 7);
    screen_select(&s, (Pos){0, 0}, (Pos){0, 4});
    CHECK(s.sel_start.col == 0 && s.sel_end.col == 5);
    screen_select(&s, (Pos){0, 4}, (Pos){0, 4});
    CHECK(s.selected && s.sel_start.col == 3 && s.sel_end.col == 5);
    screen_select(&s, (Pos){0, 5}, (Pos){0, 7});
    CHECK(s.sel_start.col == 5 && s.sel_end.col == 7);
    char *text = select_text(&s);
    CHECK_STR(text, "\xef\xbc\xa4");
    free(text);

    /* With the mouse, the middle of a wide character is the line between
     * its two cells. A drag from anywhere in the first cell of the first
     * one to anywhere in the second cell of the last takes all three;
     * from the second cell of the first to the first cell of the last,
     * the one between. Where in a cell the pointer is (which of its edges
     * is nearer) makes no difference. */
    for (int near = 0; near <= 1; near++) {
        select_press(&sel, &s, (SelectPoint){0, 3, 3 + near}, 1);
        select_move(&sel, &s, (SelectPoint){0, 8, 8 + near});
        select_release(&sel);
        text = select_text(&s);
        CHECK_STR(text, "\xef\xbc\xa3\xef\xbc\xa4\xef\xbc\xa5");
        free(text);
        select_press(&sel, &s, (SelectPoint){0, 4, 4 + near}, 1);
        select_move(&sel, &s, (SelectPoint){0, 7, 7 + near});
        select_release(&sel);
        text = select_text(&s);
        CHECK_STR(text, "\xef\xbc\xa4");
        free(text);
    }
    /* Shift and a click in the second cell of the last carries it on to
     * the end of that character. */
    select_extend(&sel, &s, (SelectPoint){0, 8, 8});
    select_release(&sel);
    text = select_text(&s);
    CHECK_STR(text, "\xef\xbc\xa4\xef\xbc\xa5");
    free(text);

    /* A double click on either cell of one takes the run of them, which
     * is a word. */
    for (int cell = 3; cell <= 8; cell++) {
        select_press(&sel, &s, (SelectPoint){0, cell, cell}, 2);
        select_release(&sel);
        CHECK(s.sel_start.col == 3 && s.sel_end.col == 9);
    }
    text = select_text(&s);
    CHECK_STR(text, "\xef\xbc\xa3\xef\xbc\xa4\xef\xbc\xa5");
    free(text);

    /* A selection is given up when half of a selected character is
     * written over, and kept when the character beside it is. */
    screen_select(&s, (Pos){0, 3}, (Pos){0, 5});
    screen_move_to(&s, 4, 0);
    put(&s, "x");
    CHECK(!s.selected);
    CHECK_STR(cells(&s, 0), "ab..xD>E>.fg");
    screen_select(&s, (Pos){0, 0}, (Pos){0, 5});
    screen_move_to(&s, 6, 0); /* the second half of D: D goes, and x stays */
    put(&s, "y");
    CHECK(s.selected);
    CHECK_STR(cells(&s, 0), "ab..x.yE>.fg");
    screen_select(&s, (Pos){0, 0}, (Pos){0, 8});
    CHECK(s.sel_end.col == 9);
    screen_move_to(&s, 8, 0);
    put(&s, "z");
    CHECK(!s.selected);
    screen_free(&s);

    /* A word that goes on in the next row past the cell left over at the
     * edge is one word, and its text has no blank in it. */
    screen_init(&s, 6, 3);
    put(&s, "x.ABcDE");
    CHECK_STR(cells(&s, 0), "x.A>B>");
    screen_free(&s);
    screen_init(&s, 6, 3);
    put(&s, "x.AbcDE");
    CHECK_STR(cells(&s, 0), "x.A>bc");
    screen_free(&s);
    screen_init(&s, 6, 3);
    put(&s, "x.abcDE.y");
    CHECK_STR(cells(&s, 0), "x.abc_");
    CHECK_STR(cells(&s, 1), "D>E>.y");
    select_press(&sel, &s, (SelectPoint){0, 3, 3}, 2);
    select_release(&sel);
    text = select_text(&s);
    CHECK_STR(text, "abc\xef\xbc\xa4\xef\xbc\xa5");
    free(text);
    select_press(&sel, &s, (SelectPoint){1, 2, 2}, 2);
    select_release(&sel);
    CHECK(s.sel_start.line == 0 && s.sel_start.col == 2 && s.sel_end.line == 1 &&
          s.sel_end.col == 4);
    /* Three clicks: the line with its newline. */
    select_press(&sel, &s, (SelectPoint){1, 0, 0}, 3);
    select_release(&sel);
    text = select_text(&s);
    CHECK_STR(text, "x abc\xef\xbc\xa4\xef\xbc\xa5 y\n");
    free(text);
    screen_free(&s);
}

static char replies[128];

static void on_reply(void *ctx, const char *data, size_t len) {
    (void)ctx;
    size_t have = strlen(replies);
    if (have + len < sizeof replies) {
        memcpy(replies + have, data, len);
        replies[have + len] = '\0';
    }
}

static void feed(Term *t, const char *bytes) {
    term_feed(t, (const uint8_t *)bytes, strlen(bytes));
}

static void test_terminal(void) {
    Term t;
    term_init(&t, 12, 3);
    t.reply = on_reply;

    /* Three wide characters and a letter, as UTF-8: the letter is in the
     * seventh column, and that is where the terminal says the cursor is
     * before it. */
    replies[0] = '\0';
    feed(&t, "\xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e\x1b[6nX");
    CHECK_STR(replies, "\x1b[1;7R");
    CHECK(t.screen.lines[0].cells[6].ch == 'X' && t.screen.cx == 7);
    /* An emoji is two cells. */
    replies[0] = '\0';
    feed(&t, "\r\n\xf0\x9f\x98\x80\x1b[6n");
    CHECK_STR(replies, "\x1b[2;3R");
    /* A sign with a variation selector after it is one, and a family of
     * three joined by two joiners is six: what the C library adds up to. */
    replies[0] = '\0';
    feed(&t, "\r\xe2\x9d\xa4\xef\xb8\x8f\x1b[6n");
    CHECK_STR(replies, "\x1b[2;2R");
    replies[0] = '\0';
    feed(&t, "\r\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7\x1b[6n");
    CHECK_STR(replies, "\x1b[2;7R");
    /* A letter and a combining accent: one cell. */
    replies[0] = '\0';
    feed(&t, "\r\n" "e\xcc\x81\x1b[6n");
    CHECK_STR(replies, "\x1b[3;2R");
    CHECK(t.screen.lines[2].cells[0].ch == 'e' && t.screen.lines[2].cells[1].ch == ' ');
    term_free(&t);

    /* REP repeats a wide character, two cells a time, and wraps it whole;
     * a character that took no cell is not what REP repeats. */
    term_init(&t, 7, 3);
    feed(&t, "\xe6\x97\xa5\x1b[3b");
    CHECK(t.screen.lines[0].cells[4].ch == 0x65E5 && t.screen.lines[0].cells[6].ch == CELL_NONE);
    CHECK(!cell_is_tail(t.screen.lines[0].cells, 6) && t.screen.lines[0].wrapped);
    CHECK(t.screen.lines[1].cells[0].ch == 0x65E5 && t.screen.cx == 2 && t.screen.cy == 1);
    feed(&t, "\r\n" "e\xcc\x81\x1b[2b");
    CHECK(t.screen.lines[2].cells[1].ch == 'e' && t.screen.lines[2].cells[2].ch == 'e' &&
          t.screen.cx == 3);
    term_free(&t);

    /* The cursor moves by cells: CUB 1 after a wide character is on its
     * second half, and a backspace is one cell too. */
    term_init(&t, 12, 3);
    feed(&t, "a\xe6\x97\xa5\x1b[D");
    CHECK(t.screen.cx == 2);
    feed(&t, "\x08");
    CHECK(t.screen.cx == 1);
    feed(&t, "\x1b[2C");
    CHECK(t.screen.cx == 3);
    term_free(&t);
}

/* Pixels of the cell that are not background, the background being the
 * top left pixel of the buffer. */
static int ink(const Renderer *r, int col, int row) {
    uint32_t bg = r->pixels[0];
    int n = 0;
    for (int y = 0; y < r->cell_h; y++) {
        for (int x = 0; x < r->cell_w; x++) {
            int px = r->pad + col * r->cell_w + x;
            int py = r->pad + row * r->cell_h + y;
            n += r->pixels[(size_t)py * (size_t)r->width + (size_t)px] != bg;
        }
    }
    return n;
}

static uint32_t pixel(const Renderer *r, int col, int row, int x, int y) {
    return r->pixels[(size_t)(r->pad + row * r->cell_h + y * r->scale) * (size_t)r->width +
                     (size_t)(r->pad + col * r->cell_w + x * r->scale)];
}

static void test_drawing(int scale) {
    Renderer r;
    RenderView v;
    Screen s;
    int w, h, y0, y1;
    int px = scale * scale, cell = FONT_W * FONT_H * px;

    /* The glyph: a box two cells wide, which does not touch the cells
     * beside it or the lines above and below. */
    const uint16_t *wide = font_wide_glyph(0x65E5);
    int lit = 0;
    for (int y = 0; y < FONT_H; y++) {
        CHECK(!(wide[y] & 0x8001));
        for (int x = 0; x < 16; x++) {
            lit += (wide[y] >> x) & 1;
        }
    }
    CHECK(wide[0] == 0 && wide[FONT_H - 1] == 0);
    CHECK(wide[3] == 0x7FFE && wide[11] == 0x7FFE && wide[7] == 0x4002);
    CHECK(lit == 2 * 14 + 7 * 2);

    render_init(&r, scale);
    render_view_init(&v);
    screen_init(&s, 6, 3);
    render_pixels_for_grid(&r, 6, 3, &w, &h);
    render_set_size(&r, w, h);
    s.cursor_hidden = true;
    put(&s, "aB");
    screen_move_to(&s, 0, 1);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    /* Half of the box in each of the two cells, and it is one box: its
     * top line runs through from one cell into the other. */
    CHECK(ink(&r, 1, 0) == lit / 2 * px && ink(&r, 2, 0) == lit / 2 * px);
    CHECK(ink(&r, 3, 0) == 0);
    uint32_t bg = r.pixels[0], fg = pixel(&r, 1, 0, 1, 3);
    CHECK(fg != bg && pixel(&r, 1, 0, 7, 3) == fg && pixel(&r, 2, 0, 0, 3) == fg);
    CHECK(pixel(&r, 1, 0, 7, 7) == bg && pixel(&r, 2, 0, 0, 7) == bg);
    CHECK(pixel(&r, 1, 0, 1, 7) == fg && pixel(&r, 2, 0, 6, 7) == fg);

    /* The cursor on either cell of it covers both, as a block and as an
     * underline; as a bar it stands before the character. */
    s.cursor_hidden = false;
    for (int x = 1; x <= 2; x++) {
        screen_move_to(&s, x, 0);
        s.cursor_shape = CURSOR_BLOCK;
        CHECK(render_draw(&r, &v, &s, &y0, &y1));
        CHECK(ink(&r, 1, 0) == cell - lit / 2 * px && ink(&r, 2, 0) == cell - lit / 2 * px);
        CHECK(ink(&r, 0, 0) < cell / 2 && ink(&r, 3, 0) == 0);
        s.cursor_shape = CURSOR_UNDERLINE;
        CHECK(render_draw(&r, &v, &s, &y0, &y1));
        CHECK(ink(&r, 1, 0) == (lit / 2 + 2 * FONT_W) * px);
        CHECK(ink(&r, 2, 0) == (lit / 2 + 2 * FONT_W) * px);
        s.cursor_shape = CURSOR_BAR;
        CHECK(render_draw(&r, &v, &s, &y0, &y1));
        /* Two columns of the first cell, of which the box has pixels in
         * one: column 1, at its 9 rows. */
        CHECK(ink(&r, 1, 0) == (lit / 2 + 2 * FONT_H - 9) * px);
        CHECK(ink(&r, 2, 0) == lit / 2 * px);
    }
    s.cursor_shape = CURSOR_BLOCK;
    /* After it, the cursor is one cell again. */
    screen_move_to(&s, 3, 0);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 2, 0) == lit / 2 * px && ink(&r, 3, 0) == cell && ink(&r, 4, 0) == 0);

    /* Selected, both cells are shown so. */
    s.cursor_hidden = true;
    screen_select(&s, (Pos){0, 2}, (Pos){0, 3});
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 1, 0) == cell - lit / 2 * px && ink(&r, 2, 0) == cell - lit / 2 * px);
    CHECK(ink(&r, 0, 0) < cell / 2 && ink(&r, 3, 0) == 0);
    screen_clear_selection(&s);

    /* The cell left over at the edge where a wide character did not fit
     * is empty. */
    screen_move_to(&s, 0, 1);
    put(&s, "abcdeF");
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 5, 1) == 0 && ink(&r, 0, 2) == lit / 2 * px && ink(&r, 1, 2) == lit / 2 * px);

    /* Bold makes the box thicker as one glyph across the two cells: a
     * pixel more at the right end of its top and bottom lines, and one
     * beside each of its two sides in the seven rows between. */
    screen_move_to(&s, 3, 0);
    s.pen.attrs = ATTR_BOLD;
    put(&s, "C");
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 3, 0) + ink(&r, 4, 0) == (lit + 2 + 2 * 7) * px);
    CHECK(pixel(&r, 3, 0, 2, 7) != r.pixels[0] && pixel(&r, 4, 0, 7, 7) != r.pixels[0]);

    /* A line in the scrollback, shown in a window made narrower so that
     * its last cell is the first half of a wide character: the half is
     * drawn, and nothing past the grid. */
    screen_free(&s);
    screen_init(&s, 6, 2);
    s.cursor_hidden = true;
    put(&s, "abcdE");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    screen_linefeed(&s);
    screen_resize(&s, 5, 2);
    screen_scroll_view(&s, 1);
    render_pixels_for_grid(&r, 5, 2, &w, &h);
    render_set_size(&r, w, h);
    CHECK(render_draw(&r, &v, &s, &y0, &y1));
    CHECK(ink(&r, 4, 0) == lit / 2 * px);

    screen_free(&s);
    render_free(&r);
}

void test_wide(void) {
    test_table();
    test_put();
    test_halves();
    test_text();
    test_selection();
    test_terminal();
    test_drawing(1);
    test_drawing(2);
}

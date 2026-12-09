#define _XOPEN_SOURCE 700
#include <stdlib.h>

#include "font.h"
#include "render.h"
#include "select.h"
#include "term.h"
#include "test.h"
#include "width.h"

/*
 * Combining marks: characters that take no cell and are kept in the cell
 * of the character before them.
 */

#define GRAVE "\xcc\x80"      /* U+0300 */
#define ACUTE "\xcc\x81"      /* U+0301 */
#define CIRCUMFLEX "\xcc\x82" /* U+0302 */
#define DIAERESIS "\xcc\x88"  /* U+0308 */
#define DOT_BELOW "\xcc\xa3"  /* U+0323 */
#define WIDE "\xe6\x97\xa5"   /* U+65E5, two cells */

/* Writes UTF-8 that is known to be good, a character at a time. */
static void put(Screen *s, const char *text) {
    const unsigned char *p = (const unsigned char *)text;
    while (*p) {
        int more = *p >= 0xF0 ? 3 : *p >= 0xE0 ? 2 : *p >= 0xC0 ? 1 : 0;
        uint32_t cp = more == 3 ? *p & 0x07u : more == 2 ? *p & 0x0Fu : more == 1 ? *p & 0x1Fu : *p;
        for (p++; more > 0; more--, p++) {
            cp = cp << 6 | (*p & 0x3Fu);
        }
        screen_put(s, cp);
    }
}

static const char *text_of(const Screen *s, int y) {
    static char buf[512];
    screen_row_text(s, y, buf);
    return buf;
}

static const Cell *cell(const Screen *s, int x, int y) {
    return &s->lines[y].cells[x];
}

/* True if the cell holds this character with these two marks; 0 for none. */
static bool holds(const Screen *s, int x, int y, uint32_t ch, uint32_t first, uint32_t second) {
    const Cell *c = cell(s, x, y);
    return c->ch == ch && c->marks[0] == first && c->marks[1] == second;
}

static void test_put(void) {
    Screen s;

    /* A mark joins the character before the cursor, takes no cell, and
     * the cursor stays where it is. */
    screen_init(&s, 6, 3);
    put(&s, "ab");
    CHECK(screen_put(&s, 0x301) == 0);
    CHECK(s.cx == 2 && s.cy == 0 && !s.wrap_pending);
    CHECK(holds(&s, 0, 0, 'a', 0, 0) && holds(&s, 1, 0, 'b', 0x301, 0) && holds(&s, 2, 0, ' ', 0, 0));
    CHECK_STR(text_of(&s, 0), "ab" ACUTE);
    /* A second one goes after the first, and a third is not kept. */
    CHECK(screen_put(&s, 0x323) == 0 && holds(&s, 1, 0, 'b', 0x301, 0x323));
    CHECK(screen_put(&s, 0x308) == 0 && holds(&s, 1, 0, 'b', 0x301, 0x323));
    CHECK(s.cx == 2);
    CHECK_STR(text_of(&s, 0), "ab" ACUTE DOT_BELOW);
    /* The next character is in the next cell and has none. */
    put(&s, "c");
    CHECK(holds(&s, 2, 0, 'c', 0, 0) && s.cx == 3);
    /* The row is to be drawn again. */
    s.lines[0].dirty = false;
    screen_put(&s, 0x302);
    CHECK(s.lines[0].dirty && holds(&s, 2, 0, 'c', 0x302, 0));
    /* A joiner and a variation selector are kept in the same way. */
    put(&s, "d");
    screen_put(&s, 0xFE0F);
    screen_put(&s, 0x200D);
    CHECK(holds(&s, 3, 0, 'd', 0xFE0F, 0x200D) && s.cx == 4);
    screen_free(&s);

    /* On a wide character the mark is in its first cell, whether the
     * cursor is after the character or on its second half. */
    screen_init(&s, 6, 3);
    put(&s, WIDE);
    screen_put(&s, 0x301);
    CHECK(holds(&s, 0, 0, 0x65E5, 0x301, 0) && holds(&s, 1, 0, CELL_NONE, 0, 0) && s.cx == 2);
    screen_move_to(&s, 1, 0);
    screen_put(&s, 0x308);
    CHECK(holds(&s, 0, 0, 0x65E5, 0x301, 0x308) && holds(&s, 1, 0, CELL_NONE, 0, 0) && s.cx == 1);
    CHECK(cell_is_tail(s.lines[0].cells, 1));
    CHECK_STR(text_of(&s, 0), WIDE ACUTE DIAERESIS);
    screen_free(&s);

    /* After a character in the last column the cursor is still on it and
     * a wrap is owed: the mark goes on that character, the wrap is still
     * owed, and the next character starts the next line. */
    screen_init(&s, 3, 3);
    put(&s, "abc");
    CHECK(s.wrap_pending && s.cx == 2);
    screen_put(&s, 0x301);
    CHECK(holds(&s, 2, 0, 'c', 0x301, 0) && holds(&s, 1, 0, 'b', 0, 0));
    CHECK(s.wrap_pending && s.cx == 2 && s.cy == 0);
    put(&s, "d");
    CHECK(holds(&s, 0, 1, 'd', 0, 0) && s.lines[0].wrapped && s.cy == 1);
    CHECK_STR(text_of(&s, 0), "abc" ACUTE);
    screen_free(&s);
    /* The same for a wide character that fills the last two columns. */
    screen_init(&s, 3, 3);
    put(&s, "a" WIDE);
    CHECK(s.wrap_pending && s.cx == 2);
    screen_put(&s, 0x301);
    CHECK(holds(&s, 1, 0, 0x65E5, 0x301, 0) && holds(&s, 0, 0, 'a', 0, 0) && s.wrap_pending);
    screen_free(&s);

    /* At the start of a line there is no character before the cursor:
     * the mark is not kept, not on the line above either. */
    screen_init(&s, 4, 3);
    put(&s, "abcd");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    CHECK(screen_put(&s, 0x301) == 0 && s.cx == 0 && s.cy == 1);
    CHECK_STR(text_of(&s, 0), "abcd");
    CHECK_STR(text_of(&s, 1), "");
    CHECK(holds(&s, 0, 1, ' ', 0, 0) && holds(&s, 3, 0, 'd', 0, 0));
    screen_free(&s);

    /* Nor is it kept after a cell that holds no character: the one left
     * over where a wide character did not fit, in a window made wider. */
    screen_init(&s, 3, 3);
    put(&s, "ab" WIDE);
    CHECK(cell(&s, 2, 0)->ch == CELL_NONE && cell(&s, 0, 1)->ch == 0x65E5);
    screen_resize(&s, 5, 3);
    screen_move_to(&s, 3, 0);
    screen_put(&s, 0x301);
    CHECK(holds(&s, 2, 0, CELL_NONE, 0, 0) && holds(&s, 1, 0, 'b', 0, 0));
    screen_free(&s);

    /* After a blank the mark is on the blank, which is text from then on
     * and not the empty end of the line. */
    screen_init(&s, 6, 3);
    put(&s, "a");
    screen_move_to(&s, 3, 0);
    screen_put(&s, 0x301);
    CHECK(holds(&s, 2, 0, ' ', 0x301, 0) && holds(&s, 1, 0, ' ', 0, 0));
    CHECK(!cell_is_blank(cell(&s, 2, 0)) && cell_is_blank(cell(&s, 1, 0)));
    CHECK(!cell_is_blank(cell(&s, 0, 0)));
    CHECK_STR(text_of(&s, 0), "a  " ACUTE);
    screen_free(&s);
}

static void test_changes(void) {
    Screen s;

    /* A character written over a marked one has no marks. */
    screen_init(&s, 6, 3);
    put(&s, "e" ACUTE "o" DIAERESIS);
    screen_move_to(&s, 0, 0);
    put(&s, "u");
    CHECK(holds(&s, 0, 0, 'u', 0, 0) && holds(&s, 1, 0, 'o', 0x308, 0));
    CHECK_STR(text_of(&s, 0), "uo" DIAERESIS);
    /* Erased, the cell is a plain blank: ECH, EL and ED. */
    screen_erase_chars(&s, 1);
    CHECK(cell_is_blank(cell(&s, 1, 0)));
    CHECK_STR(text_of(&s, 0), "u");
    screen_move_to(&s, 0, 0);
    put(&s, "e" ACUTE "o" DIAERESIS "x" ACUTE);
    screen_move_to(&s, 1, 0);
    screen_erase_line(&s, ERASE_AFTER);
    CHECK_STR(text_of(&s, 0), "e" ACUTE);
    CHECK(cell_is_blank(cell(&s, 1, 0)) && cell_is_blank(cell(&s, 2, 0)));
    screen_erase_display(&s, ERASE_ALL);
    CHECK_STR(text_of(&s, 0), "");
    CHECK(cell_is_blank(cell(&s, 0, 0)));

    /* A wide character that is given up because half of it was written
     * over leaves a plain blank, not a blank with its mark. */
    screen_move_to(&s, 0, 0);
    put(&s, WIDE ACUTE);
    screen_move_to(&s, 1, 0);
    put(&s, "x");
    CHECK(cell_is_blank(cell(&s, 0, 0)) && holds(&s, 1, 0, 'x', 0, 0));
    CHECK_STR(text_of(&s, 0), " x");

    /* Cells that ICH and DCH move take their marks along. */
    screen_erase_display(&s, ERASE_ALL);
    screen_move_to(&s, 0, 0);
    put(&s, "ae" ACUTE "z");
    screen_move_to(&s, 1, 0);
    screen_insert_chars(&s, 2);
    CHECK(holds(&s, 3, 0, 'e', 0x301, 0) && cell_is_blank(cell(&s, 1, 0)));
    CHECK_STR(text_of(&s, 0), "a  e" ACUTE "z");
    screen_delete_chars(&s, 2);
    CHECK(holds(&s, 1, 0, 'e', 0x301, 0) && holds(&s, 2, 0, 'z', 0, 0));
    CHECK_STR(text_of(&s, 0), "ae" ACUTE "z");
    /* DCH of the marked cell itself takes the mark with it. */
    screen_delete_chars(&s, 1);
    CHECK_STR(text_of(&s, 0), "az");
    CHECK(holds(&s, 1, 0, 'z', 0, 0));

    /* A new width keeps them. */
    screen_move_to(&s, 2, 0);
    put(&s, "o" DIAERESIS);
    screen_resize(&s, 9, 3);
    CHECK_STR(text_of(&s, 0), "azo" DIAERESIS);
    screen_resize(&s, 3, 3);
    CHECK_STR(text_of(&s, 0), "azo" DIAERESIS);
    screen_resize(&s, 2, 3);
    CHECK_STR(text_of(&s, 0), "az");
    screen_free(&s);

    /* A line that scrolls off the top keeps them, and a blank with a mark
     * at its end is not cut off as an empty one would be. */
    screen_init(&s, 6, 2);
    put(&s, "e" ACUTE);
    screen_move_to(&s, 4, 0);
    screen_put(&s, 0x308);
    screen_carriage_return(&s);
    screen_linefeed(&s);
    screen_linefeed(&s);
    CHECK(s.scrollback_count == 1);
    const SavedLine *kept = screen_kept_line(&s, 0);
    CHECK(kept->len == 4 && kept->cells[0].ch == 'e' && kept->cells[0].marks[0] == 0x301);
    CHECK(kept->cells[3].ch == ' ' && kept->cells[3].marks[0] == 0x308);
    screen_scroll_view(&s, 1);
    CHECK_STR(text_of(&s, 0), "e" ACUTE "   " DIAERESIS);
    char *out = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&out, &len);
    screen_write_scrollback(&s, f);
    fclose(f);
    CHECK_STR(out, "e" ACUTE "   " DIAERESIS "\n");
    free(out);
    screen_free(&s);
}

static void test_text(void) {
    Screen s;
    static char buf[128];

    /* The text of a row has each mark after its character. */
    screen_init(&s, 8, 2);
    put(&s, "cafe" ACUTE "!");
    CHECK(screen_row_text(&s, 0, buf) == 7);
    CHECK_STR(buf, "cafe" ACUTE "!");
    CHECK(screen_find(&s, "cafe" ACUTE "!", true) && screen_find(&s, "e" ACUTE, false));
    /* It is what was sent: the letter and the mark, not the one character
     * that Latin-1 has for the two. */
    CHECK(!screen_find(&s, "caf\xc3\xa9", false));
    /* In the dump of the cells the five cells are five columns. */
    char *out = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&out, &len);
    screen_write_cells(&s, f);
    fclose(f);
    CHECK_STR(out, "1:1-5    fg=default bg=default - \"cafe" ACUTE "!\"\n");
    free(out);
    screen_free(&s);

    /* The longest a row's text can be: every cell a character of four
     * bytes with two marks of four bytes. It fits the room the header
     * says to give, to the byte. */
    CHECK(char_width(0x1D400) == 1 && char_width(0xE0100) == 0);
    screen_init(&s, 4, 2);
    for (int i = 0; i < 4; i++) {
        screen_put(&s, 0x1D400);
        screen_put(&s, 0xE0100);
        screen_put(&s, 0xE0101);
    }
    CHECK(s.wrap_pending && holds(&s, 3, 0, 0x1D400, 0xE0100, 0xE0101));
    char *exact = malloc((size_t)s.cols * CELL_TEXT_MAX + 1);
    CHECK(screen_row_text(&s, 0, exact) == 48 && strlen(exact) == 48);
    free(exact);
    f = open_memstream(&out, &len);
    screen_write_text(&s, f);
    fclose(f);
    CHECK(len == 48 + 2);
    free(out);
    CHECK(screen_find(&s, "\xf0\x9d\x90\x80\xf3\xa0\x84\x80\xf3\xa0\x84\x81", false));
    screen_select(&s, (Pos){0, 0}, (Pos){1, 5});
    char *text = select_text(&s);
    CHECK(strlen(text) == 48 + 2);
    free(text);
    screen_free(&s);
}

static void test_selection(void) {
    Screen s;
    Selector sel = {0};

    /* What is copied has the mark after its letter. */
    screen_init(&s, 12, 3);
    put(&s, "cafe" ACUTE " au");
    screen_select(&s, (Pos){0, 3}, (Pos){0, 4});
    char *text = select_text(&s);
    CHECK_STR(text, "e" ACUTE);
    free(text);
    screen_select(&s, (Pos){0, 0}, (Pos){0, 13});
    text = select_text(&s);
    CHECK_STR(text, "cafe" ACUTE " au\n");
    free(text);
    /* A double click takes the word with it, from any of its cells; the
     * letter with the mark is a letter like the others. */
    for (int x = 0; x <= 3; x++) {
        select_press(&sel, &s, (SelectPoint){0, x, x}, 2);
        select_release(&sel);
        text = select_text(&s);
        CHECK_STR(text, "cafe" ACUTE);
        free(text);
    }

    /* A mark put on a selected character changes the selected text, and
     * the selection is given up; put on another character, it is not. */
    screen_select(&s, (Pos){0, 0}, (Pos){0, 2});
    CHECK(s.selected && s.cx == 7);
    screen_put(&s, 0x308);
    CHECK(s.selected && holds(&s, 6, 0, 'u', 0x308, 0));
    screen_move_to(&s, 2, 0);
    screen_put(&s, 0x308);
    CHECK(!s.selected && holds(&s, 1, 0, 'a', 0x308, 0));
    /* A mark that is not kept changes nothing. */
    screen_select(&s, (Pos){0, 3}, (Pos){0, 4});
    screen_move_to(&s, 4, 0);
    screen_put(&s, 0x308);
    CHECK(!s.selected && holds(&s, 3, 0, 'e', 0x301, 0x308));
    screen_select(&s, (Pos){0, 3}, (Pos){0, 4});
    screen_put(&s, 0x302);
    CHECK(s.selected && holds(&s, 3, 0, 'e', 0x301, 0x308));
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

    /* As UTF-8 from the shell: the letter and its accent are one cell,
     * and the terminal says the cursor is in the second. */
    replies[0] = '\0';
    feed(&t, "e" ACUTE "\x1b[6nX");
    CHECK_STR(replies, "\x1b[1;2R");
    CHECK(holds(&t.screen, 0, 0, 'e', 0x301, 0) && holds(&t.screen, 1, 0, 'X', 0, 0));
    /* The mark may come in a later read than its letter, and in two. */
    feed(&t, "\r\no\xcc");
    CHECK(holds(&t.screen, 0, 1, 'o', 0, 0));
    feed(&t, "\x88");
    CHECK(holds(&t.screen, 0, 1, 'o', 0x308, 0) && t.screen.cx == 1);
    /* REP repeats the letter that was printed last, without what was put
     * on it afterwards. */
    feed(&t, "\r\ne" ACUTE "\x1b[2b");
    CHECK(holds(&t.screen, 0, 2, 'e', 0x301, 0) && holds(&t.screen, 1, 2, 'e', 0, 0));
    CHECK(holds(&t.screen, 2, 2, 'e', 0, 0) && t.screen.cx == 3);
    /* On the other screen and back: the marks are where they were. */
    feed(&t, "\x1b[?1049h" "a" GRAVE "\x1b[?1049l");
    CHECK(holds(&t.screen, 0, 0, 'e', 0x301, 0) && holds(&t.screen, 0, 1, 'o', 0x308, 0));
    term_free(&t);
}

/* The letters of Latin-1 that Unicode says are a letter and one mark, as
 * Python's unicodedata lists them. */
static const struct {
    uint32_t whole, letter, mark;
} latin1[] = {
    {0xC0, 'A', 0x0300}, {0xC1, 'A', 0x0301}, {0xC2, 'A', 0x0302}, {0xC3, 'A', 0x0303},
    {0xC4, 'A', 0x0308}, {0xC5, 'A', 0x030A}, {0xC7, 'C', 0x0327}, {0xC8, 'E', 0x0300},
    {0xC9, 'E', 0x0301}, {0xCA, 'E', 0x0302}, {0xCB, 'E', 0x0308}, {0xCC, 'I', 0x0300},
    {0xCD, 'I', 0x0301}, {0xCE, 'I', 0x0302}, {0xCF, 'I', 0x0308}, {0xD1, 'N', 0x0303},
    {0xD2, 'O', 0x0300}, {0xD3, 'O', 0x0301}, {0xD4, 'O', 0x0302}, {0xD5, 'O', 0x0303},
    {0xD6, 'O', 0x0308}, {0xD9, 'U', 0x0300}, {0xDA, 'U', 0x0301}, {0xDB, 'U', 0x0302},
    {0xDC, 'U', 0x0308}, {0xDD, 'Y', 0x0301}, {0xE0, 'a', 0x0300}, {0xE1, 'a', 0x0301},
    {0xE2, 'a', 0x0302}, {0xE3, 'a', 0x0303}, {0xE4, 'a', 0x0308}, {0xE5, 'a', 0x030A},
    {0xE7, 'c', 0x0327}, {0xE8, 'e', 0x0300}, {0xE9, 'e', 0x0301}, {0xEA, 'e', 0x0302},
    {0xEB, 'e', 0x0308}, {0xEC, 'i', 0x0300}, {0xED, 'i', 0x0301}, {0xEE, 'i', 0x0302},
    {0xEF, 'i', 0x0308}, {0xF1, 'n', 0x0303}, {0xF2, 'o', 0x0300}, {0xF3, 'o', 0x0301},
    {0xF4, 'o', 0x0302}, {0xF5, 'o', 0x0303}, {0xF6, 'o', 0x0308}, {0xF9, 'u', 0x0300},
    {0xFA, 'u', 0x0301}, {0xFB, 'u', 0x0302}, {0xFC, 'u', 0x0308}, {0xFD, 'y', 0x0301},
    {0xFF, 'y', 0x0308},
};
#define LATIN1_PAIRS (sizeof latin1 / sizeof latin1[0])

/* The marks the font draws: over the letter, the horn, and under or
 * through the letter. */
static const uint32_t over[] = {0x300, 0x301, 0x302, 0x303, 0x304, 0x305, 0x306,
                                0x307, 0x308, 0x309, 0x30A, 0x30B, 0x30C};
static const uint32_t fixed[] = {0x323, 0x326, 0x327, 0x328, 0x331,
                                 0x332, 0x335, 0x336, 0x337, 0x338};
#define HORN 0x31Bu
#define COUNT(a) ((int)(sizeof(a) / sizeof(a)[0]))

static void with(uint32_t cp, uint32_t first, uint32_t second, uint8_t glyph[FONT_H]) {
    uint32_t marks[2] = {first, second};
    font_glyph_with_marks(cp, marks, second ? 2 : first ? 1 : 0, glyph);
}

static int top_row(const uint8_t *glyph) {
    int y = 0;
    while (y < FONT_H && glyph[y] == 0) {
        y++;
    }
    return y;
}

static bool is_latin1_pair(uint32_t letter, uint32_t mark) {
    for (size_t i = 0; i < LATIN1_PAIRS; i++) {
        if (latin1[i].letter == letter && latin1[i].mark == mark) {
            return true;
        }
    }
    return false;
}

static void test_glyphs(void) {
    uint8_t g[FONT_H], mark[FONT_H], second[FONT_H];

    /* Which marks there are. */
    int have = 0;
    for (uint32_t cp = 0; cp < 0x3000; cp++) {
        have += font_has_mark(cp);
    }
    CHECK(have == COUNT(over) + 1 + COUNT(fixed));
    for (int i = 0; i < COUNT(over); i++) {
        CHECK(font_has_mark(over[i]));
    }
    for (int i = 0; i < COUNT(fixed); i++) {
        CHECK(font_has_mark(fixed[i]));
    }
    CHECK(font_has_mark(HORN) && !font_has_mark('e') && !font_has_mark(0x200D));
    CHECK(!font_has_mark(0xFE0F) && !font_has_mark(0x30D) && !font_has_mark(0x3099));

    /* With no mark, and with marks the font has no picture of, the glyph
     * is the character's own. */
    with('e', 0, 0, g);
    CHECK(memcmp(g, font_glyph('e'), FONT_H) == 0);
    with('e', 0x200D, 0xFE0F, g);
    CHECK(memcmp(g, font_glyph('e'), FONT_H) == 0);
    with('S', 0x30D, 0, g);
    CHECK(memcmp(g, font_glyph('S'), FONT_H) == 0);

    /* A letter and the mark that make a character of Latin-1 are drawn
     * as that character, all 53 of them; and with a mark the font cannot
     * draw between or after, too. */
    CHECK(LATIN1_PAIRS == 53);
    int alike = 0;
    for (size_t i = 0; i < LATIN1_PAIRS; i++) {
        with(latin1[i].letter, latin1[i].mark, 0, g);
        alike += memcmp(g, font_glyph(latin1[i].whole), FONT_H) == 0;
        with(latin1[i].letter, latin1[i].mark, 0x200D, g);
        alike += memcmp(g, font_glyph(latin1[i].whole), FONT_H) == 0;
    }
    CHECK(alike == 2 * 53);

    /* On a blank a mark is as it was drawn: every one has pixels, no two
     * are alike, those over the letter keep to rows 0 to 4 and end on row
     * 3, those under it keep to rows 12 to 14. */
    uint8_t pictures[32][FONT_H];
    int count = 0;
    for (uint32_t cp = 0x300; cp < 0x370; cp++) {
        if (font_has_mark(cp)) {
            with(' ', cp, 0, pictures[count++]);
        }
    }
    int empty = 0, same = 0;
    for (int a = 0; a < count; a++) {
        empty += top_row(pictures[a]) == FONT_H;
        for (int b = 0; b < a; b++) {
            same += memcmp(pictures[a], pictures[b], FONT_H) == 0;
        }
    }
    CHECK(count == 24 && empty == 0 && same == 0);
    for (int i = 0; i < COUNT(over); i++) {
        with(' ', over[i], 0, mark);
        CHECK(top_row(mark) >= 1 && top_row(mark) <= 3 && mark[3] != 0);
        int below = 0;
        for (int y = 4; y < FONT_H; y++) {
            below += mark[y] != 0;
        }
        CHECK(below == 0);
    }
    for (uint32_t cp = 0x323; cp <= 0x332; cp++) {
        if (font_has_mark(cp)) {
            with(' ', cp, 0, mark);
            CHECK(top_row(mark) >= 12 && mark[FONT_H - 1] == 0);
        }
    }
    /* The three lines are as wide as the cell, so that they run on. */
    with(' ', 0x305, 0, mark);
    CHECK(mark[3] == 0xFF);
    with(' ', 0x332, 0, mark);
    CHECK(mark[13] == 0xFF);
    with(' ', 0x336, 0, mark);
    CHECK(mark[8] == 0xFF);

    /* Over a lowercase letter the mark is where it was drawn and the
     * letter is whole. */
    int wrong = 0, tried = 0;
    for (const char *p = "acemnorsuvwxz"; *p; p++) {
        const uint8_t *letter = font_glyph((uint32_t)*p);
        CHECK(top_row(letter) == 5);
        for (int i = 0; i < COUNT(over); i++) {
            if (is_latin1_pair((uint32_t)*p, over[i])) {
                continue;
            }
            with(' ', over[i], 0, mark);
            with((uint32_t)*p, over[i], 0, g);
            for (int y = 0; y < FONT_H; y++) {
                wrong += g[y] != (letter[y] | mark[y]);
            }
            tried++;
        }
    }
    CHECK(wrong == 0 && tried == 13 * 13 - 20);

    /* A capital or a tall letter starts on row 2. It is made a row
     * shorter (its first row moves down onto its second) and the mark
     * moves up as far as it can: one of two rows is on rows 0 and 1 with
     * row 2 left empty, one of three ends on row 2. */
    wrong = tried = 0;
    for (const char *p = "BDFGHJKLMPQRSTVWXZbdhkl0123456789"; *p; p++) {
        const uint8_t *letter = font_glyph((uint32_t)*p);
        CHECK(top_row(letter) == 2);
        for (int i = 0; i < COUNT(over); i++) {
            with(' ', over[i], 0, mark);
            with((uint32_t)*p, over[i], 0, g);
            int up = top_row(mark) < 2 ? top_row(mark) : 2;
            for (int y = 0; y < FONT_H; y++) {
                uint8_t expected = y < 3 ? mark[y + up] : y == 3 ? letter[2] : letter[y];
                wrong += g[y] != expected;
            }
            wrong += up == 2 && g[2] != 0;
            tried++;
        }
    }
    CHECK(wrong == 0 && tried == 33 * 13);
    /* t starts on row 3 and stays as it is. */
    with(' ', 0x30C, 0, mark);
    with('t', 0x30C, 0, g);
    CHECK(top_row(font_glyph('t')) == 3);
    CHECK(g[0] == mark[2] && g[1] == mark[3] && g[2] == 0);
    CHECK(memcmp(g + 3, font_glyph('t') + 3, FONT_H - 3) == 0);

    /* i and j give up their dot for a mark over them, and keep it with
     * one under them. */
    for (const char *p = "ij"; *p; p++) {
        const uint8_t *letter = font_glyph((uint32_t)*p);
        CHECK(top_row(letter) == 2 && letter[4] == 0);
        with(' ', 0x303, 0, mark);
        with((uint32_t)*p, 0x303, 0, g);
        CHECK(memcmp(g, mark, 5) == 0 && memcmp(g + 5, letter + 5, FONT_H - 5) == 0);
        with(' ', 0x323, 0, mark);
        with((uint32_t)*p, 0x323, 0, g);
        CHECK(memcmp(g, letter, 5) == 0);
    }

    /* A mark under or through the letter is drawn where it is, on any
     * letter, and the letter is whole. */
    wrong = 0;
    for (const char *p = "eSgq"; *p; p++) {
        const uint8_t *letter = font_glyph((uint32_t)*p);
        for (int i = 0; i < COUNT(fixed); i++) {
            if (is_latin1_pair((uint32_t)*p, fixed[i])) {
                continue;
            }
            with(' ', fixed[i], 0, mark);
            with((uint32_t)*p, fixed[i], 0, g);
            for (int y = 0; y < FONT_H; y++) {
                wrong += g[y] != (letter[y] | mark[y]);
            }
        }
    }
    CHECK(wrong == 0);

    /* Two marks over a letter: the second goes over the first. On s, the
     * caron on rows 2 and 3 and the acute on rows 0 and 1. */
    with(' ', 0x30C, 0, mark);
    with(' ', 0x301, 0, second);
    with('s', 0x30C, 0x301, g);
    CHECK(g[0] == second[2] && g[1] == second[3] && g[2] == mark[2] && g[3] == mark[3]);
    CHECK(g[4] == 0 && memcmp(g + 5, font_glyph('s') + 5, FONT_H - 5) == 0);
    /* On e with a circumflex, which is drawn as the character of Latin-1,
     * the acute goes over the circumflex and the letter is not made
     * shorter: its top is the accent it has. */
    with('e', 0x302, 0x301, g);
    CHECK(g[0] == second[2] && g[1] == second[3]);
    CHECK(memcmp(g + 2, font_glyph(0xEA) + 2, FONT_H - 2) == 0);
    /* One over and one under: each where it belongs, in either order. */
    with(' ', 0x323, 0, second);
    with('s', 0x30C, 0x323, g);
    wrong = 0;
    for (int y = 0; y < FONT_H; y++) {
        wrong += g[y] != (font_glyph('s')[y] | mark[y] | second[y]);
    }
    uint8_t other[FONT_H];
    with('s', 0x323, 0x30C, other);
    CHECK(wrong == 0 && memcmp(g, other, FONT_H) == 0);

    /* The horn is joined to the letter's top: on o as it was drawn, on O
     * three rows higher, and on an O made shorter for an accent two rows
     * higher, with the accent over the letter as on any other. */
    uint8_t horn[FONT_H];
    with(' ', HORN, 0, horn);
    CHECK(top_row(horn) == 3 && horn[4] != 0 && horn[5] == 0);
    with('o', HORN, 0, g);
    wrong = 0;
    for (int y = 0; y < FONT_H; y++) {
        wrong += g[y] != (font_glyph('o')[y] | horn[y]);
    }
    CHECK(wrong == 0);
    with('O', HORN, 0, g);
    CHECK(g[0] == horn[3] && g[1] == horn[4]);
    CHECK(memcmp(g + 2, font_glyph('O') + 2, FONT_H - 2) == 0);
    with(' ', 0x301, 0, mark);
    for (int order = 0; order < 2; order++) {
        with('O', order ? 0x301 : HORN, order ? HORN : 0x301, g);
        CHECK(g[0] == mark[2] && g[1] == (mark[3] | horn[3]) && g[2] == horn[4]);
        CHECK(g[3] == font_glyph('O')[2]);
        CHECK(memcmp(g + 4, font_glyph('O') + 4, FONT_H - 4) == 0);
    }
}

static bool same_pixels(const Renderer *a, const Renderer *b) {
    return a->width == b->width && a->height == b->height &&
           memcmp(a->pixels, b->pixels, (size_t)a->width * (size_t)a->height * sizeof(uint32_t)) ==
               0;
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

static int lit(const uint8_t *glyph) {
    int n = 0;
    for (int y = 0; y < FONT_H; y++) {
        for (int x = 0; x < FONT_W; x++) {
            n += (glyph[y] >> x) & 1;
        }
    }
    return n;
}

static void test_drawing(int scale) {
    Renderer a, b;
    RenderView va, vb;
    Screen s, t;
    int w, h, y0, y1;
    int px = scale * scale, whole = FONT_W * FONT_H * px;
    uint8_t g[FONT_H];

    render_init(&a, scale);
    render_init(&b, scale);
    render_view_init(&va);
    render_view_init(&vb);
    render_pixels_for_grid(&a, 8, 3, &w, &h);
    render_set_size(&a, w, h);
    render_set_size(&b, w, h);
    screen_init(&s, 8, 3);
    screen_init(&t, 8, 3);
    s.cursor_hidden = t.cursor_hidden = true;

    /* An e and an acute accent are drawn as the character Latin-1 has
     * for them, pixel for pixel, in every way a cell can be drawn: plain,
     * bold, italic, both, underlined, in reverse, dim, and in colours. */
    static const Style styles[] = {
        {COLOR_DEFAULT, COLOR_DEFAULT, 0},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_BOLD},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_ITALIC},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_BOLD | ATTR_ITALIC},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_UNDERLINE},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_REVERSE},
        {COLOR_DEFAULT, COLOR_DEFAULT, ATTR_DIM},
        {COLOR_INDEXED(1), COLOR_INDEXED(4), 0},
    };
    for (size_t i = 0; i < sizeof styles / sizeof styles[0]; i++) {
        s.pen = t.pen = styles[i];
        put(&s, "e" ACUTE);
        put(&t, "\xc3\xa9");
    }
    CHECK(s.wrap_pending && t.wrap_pending);
    CHECK(render_draw(&a, &va, &s, &y0, &y1) && render_draw(&b, &vb, &t, &y0, &y1));
    CHECK(same_pixels(&a, &b));
    CHECK(ink(&a, 0, 0) == lit(font_glyph(0xE9)) * px);
    /* Bold thickens the accent with the letter. */
    CHECK(ink(&a, 1, 0) > ink(&a, 0, 0));

    /* A mark Latin-1 has no character for: the cell has the pixels of
     * the letter with the mark on it, and a mark on a blank those of the
     * mark. The cells beside them have none. */
    s.pen = (Style){0};
    screen_move_to(&s, 1, 1);
    put(&s, "S\xcc\x8c");
    screen_move_to(&s, 4, 1);
    put(&s, " " ACUTE);
    CHECK(render_draw(&a, &va, &s, &y0, &y1));
    with('S', 0x30C, 0, g);
    /* The S gives up its second row, of two pixels, and gets the caron's
     * three. */
    CHECK(lit(g) == lit(font_glyph('S')) - 2 + 3 && ink(&a, 1, 1) == lit(g) * px);
    CHECK(ink(&a, 4, 1) == 2 * px);
    CHECK(ink(&a, 0, 1) == 0 && ink(&a, 2, 1) == 0 && ink(&a, 3, 1) == 0 && ink(&a, 5, 1) == 0);

    /* A mark that arrives later is drawn: the row counts as changed. */
    screen_move_to(&s, 0, 2);
    put(&s, "o");
    CHECK(render_draw(&a, &va, &s, &y0, &y1));
    CHECK(ink(&a, 0, 2) == lit(font_glyph('o')) * px);
    CHECK(!render_draw(&a, &va, &s, &y0, &y1));
    screen_put(&s, 0x308);
    CHECK(render_draw(&a, &va, &s, &y0, &y1));
    CHECK(ink(&a, 0, 2) == lit(font_glyph(0xF6)) * px);
    /* And is gone from the picture when the cell is written over. */
    screen_move_to(&s, 0, 2);
    put(&s, "o");
    CHECK(render_draw(&a, &va, &s, &y0, &y1));
    CHECK(ink(&a, 0, 2) == lit(font_glyph('o')) * px);

    /* The cursor as a block on a marked letter is the cell with the
     * letter and its mark cut out. */
    screen_put(&s, 0x308);
    screen_move_to(&s, 0, 2);
    s.cursor_hidden = false;
    CHECK(render_draw(&a, &va, &s, &y0, &y1));
    CHECK(ink(&a, 0, 2) == whole - lit(font_glyph(0xF6)) * px);
    s.cursor_hidden = true;

    /* A wide character is the same box with a mark as without. */
    screen_free(&s);
    screen_free(&t);
    screen_init(&s, 8, 3);
    screen_init(&t, 8, 3);
    s.cursor_hidden = t.cursor_hidden = true;
    put(&s, WIDE ACUTE "x");
    put(&t, WIDE "x");
    render_invalidate(&a);
    render_invalidate(&b);
    CHECK(render_draw(&a, &va, &s, &y0, &y1) && render_draw(&b, &vb, &t, &y0, &y1));
    CHECK(same_pixels(&a, &b) && ink(&a, 0, 0) > 0 && ink(&a, 1, 0) > 0);

    screen_free(&s);
    screen_free(&t);
    render_free(&a);
    render_free(&b);
}

void test_marks(void) {
    test_put();
    test_changes();
    test_text();
    test_selection();
    test_terminal();
    test_glyphs();
    test_drawing(1);
    test_drawing(2);
}

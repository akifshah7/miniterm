#include <stdlib.h>

#include "select.h"
#include "test.h"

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

/* The pointer in row y of the view: just inside the left edge of a cell,
 * or just inside its right edge. */
static SelectPoint left_of(const Screen *s, int y, int cell) {
    return (SelectPoint){screen_view_top(s) + y, cell, cell};
}

static SelectPoint right_of(const Screen *s, int y, int cell) {
    return (SelectPoint){screen_view_top(s) + y, cell, cell + 1};
}

/* The selected text; "(none)" when nothing is selected. */
static const char *selected(const Screen *s) {
    static char buf[512];
    char *text = select_text(s);
    snprintf(buf, sizeof buf, "%s", text ? text : "(none)");
    free(text);
    return buf;
}

/* A press, a move and a release by characters. */
static void drag(Screen *s, SelectPoint from, SelectPoint to) {
    Selector sel = {0};
    select_press(&sel, s, from, 1);
    select_move(&sel, s, to);
    select_release(&sel);
}

static void click(Screen *s, int y, int cell, int clicks) {
    Selector sel = {0};
    select_press(&sel, s, left_of(s, y, cell), clicks);
    select_release(&sel);
}

/* The selected columns of every row of the view, "-" for none. */
static const char *highlight(const Screen *s) {
    static char buf[256];
    size_t n = 0;
    for (int y = 0; y < s->rows; y++) {
        int from, to;
        if (screen_selection_in_row(s, y, &from, &to)) {
            n += (size_t)snprintf(buf + n, sizeof buf - n, "%s%d-%d", y ? " " : "", from, to);
        } else {
            n += (size_t)snprintf(buf + n, sizeof buf - n, "%s-", y ? " " : "");
        }
    }
    return buf;
}

static void test_characters(void) {
    Screen s;
    Selector sel = {0};
    screen_init(&s, 14, 4);
    put_line(&s, "hello world");
    put_line(&s, "foo (/usr/bin)");
    put_line(&s, "");
    put_text(&s, "end");

    /* A press alone selects nothing: there is no text between the place
     * of the press and itself. */
    select_press(&sel, &s, left_of(&s, 0, 0), 1);
    CHECK(sel.active && !s.selected);
    CHECK_STR(selected(&s), "(none)");

    /* The selection is what lies between the edge nearest the press and
     * the edge nearest the pointer. */
    select_move(&sel, &s, right_of(&s, 0, 4));
    CHECK_STR(selected(&s), "hello");
    CHECK_STR(highlight(&s), "0-5 - - -");
    select_move(&sel, &s, left_of(&s, 0, 1));
    CHECK_STR(selected(&s), "h");
    select_move(&sel, &s, left_of(&s, 0, 0));
    CHECK_STR(selected(&s), "(none)");

    /* Onto another line: the end of the first line is a newline, the rows
     * between are selected whole. */
    select_move(&sel, &s, right_of(&s, 1, 2));
    CHECK_STR(selected(&s), "hello world\nfoo");
    CHECK_STR(highlight(&s), "0-14 0-3 - -");
    select_move(&sel, &s, right_of(&s, 3, 0));
    CHECK_STR(selected(&s), "hello world\nfoo (/usr/bin)\n\ne");
    CHECK_STR(highlight(&s), "0-14 0-14 0-14 0-1");

    /* Past the end of a line's text the selection takes the rest of the
     * row, and with it the newline. */
    select_move(&sel, &s, right_of(&s, 0, 10));
    CHECK_STR(selected(&s), "hello world");
    select_move(&sel, &s, right_of(&s, 0, 11));
    CHECK_STR(selected(&s), "hello world\n");
    CHECK_STR(highlight(&s), "0-14 - - -");
    select_release(&sel);
    CHECK(!sel.active && s.selected);

    /* Once the button is up the pointer selects nothing more. */
    select_move(&sel, &s, right_of(&s, 3, 2));
    CHECK_STR(selected(&s), "hello world\n");

    /* Backwards is the same text. */
    drag(&s, right_of(&s, 1, 2), left_of(&s, 0, 6));
    CHECK_STR(selected(&s), "world\nfoo");
    CHECK(s.sel_start.line == 0 && s.sel_start.col == 6 && s.sel_end.line == 1);

    /* From past the end of one line: only its newline is taken. */
    drag(&s, left_of(&s, 0, 13), right_of(&s, 1, 2));
    CHECK_STR(selected(&s), "\nfoo");

    /* A new press gives the old selection up. */
    select_press(&sel, &s, left_of(&s, 2, 3), 1);
    CHECK(!s.selected);
    select_release(&sel);
    screen_free(&s);
}

static void test_words_and_lines(void) {
    Screen s;
    screen_init(&s, 14, 4);
    put_line(&s, "hello world");
    put_line(&s, "foo (/usr/bin)");
    put_line(&s, "--flag=a,b x_1");
    put_text(&s, "http://a.b/c?d");

    /* Twice: the word under the pointer. Letters, digits and the
     * punctuation of file names, options and addresses make a word. */
    click(&s, 0, 7, 2);
    CHECK_STR(selected(&s), "world");
    CHECK_STR(highlight(&s), "6-11 - - -");
    click(&s, 1, 8, 2);
    CHECK_STR(selected(&s), "/usr/bin");
    click(&s, 2, 0, 2);
    CHECK_STR(selected(&s), "--flag=a,b");
    click(&s, 2, 13, 2);
    CHECK_STR(selected(&s), "x_1");
    click(&s, 3, 5, 2);
    CHECK_STR(selected(&s), "http://a.b/c?d");
    /* Other characters stand alone; blanks go together. */
    click(&s, 1, 4, 2);
    CHECK_STR(selected(&s), "(");
    click(&s, 1, 3, 2);
    CHECK_STR(selected(&s), " ");
    click(&s, 0, 12, 2);
    CHECK_STR(selected(&s), "\n"); /* the blank rest of a row is its newline */

    /* Dragging after a double click selects by words. */
    Selector sel = {0};
    select_press(&sel, &s, left_of(&s, 0, 8), 2);
    select_move(&sel, &s, left_of(&s, 1, 1));
    CHECK_STR(selected(&s), "world\nfoo");
    select_move(&sel, &s, left_of(&s, 0, 2));
    CHECK_STR(selected(&s), "hello world");
    select_release(&sel);

    /* Three times: the line, with its newline. A fourth press is a first
     * one again. */
    click(&s, 1, 5, 3);
    CHECK_STR(selected(&s), "foo (/usr/bin)\n");
    CHECK_STR(highlight(&s), "- 0-14 - -");
    select_press(&sel, &s, left_of(&s, 1, 5), 3);
    select_move(&sel, &s, left_of(&s, 2, 0));
    CHECK_STR(selected(&s), "foo (/usr/bin)\n--flag=a,b x_1\n");
    select_move(&sel, &s, left_of(&s, 0, 13));
    CHECK_STR(selected(&s), "hello world\nfoo (/usr/bin)\n");
    select_release(&sel);
    click(&s, 1, 5, 4);
    CHECK_STR(selected(&s), "(none)");
    click(&s, 1, 5, 5);
    CHECK_STR(selected(&s), "/usr/bin");
    screen_free(&s);

    /* A line that ran over the right edge is one line: no newline where
     * it wrapped, a word across the wrap is one word, and three clicks
     * take both rows. Blanks at the wrap are part of the text. */
    screen_init(&s, 6, 4);
    put_text(&s, "ab cdefghi  jk");
    screen_carriage_return(&s);
    screen_linefeed(&s);
    put_text(&s, "next");
    CHECK(s.lines[0].wrapped && s.lines[1].wrapped && !s.lines[2].wrapped);
    click(&s, 1, 1, 2);
    CHECK_STR(selected(&s), "cdefghi");
    CHECK_STR(highlight(&s), "3-6 0-4 - -");
    click(&s, 0, 4, 2);
    CHECK_STR(selected(&s), "cdefghi");
    click(&s, 2, 1, 3);
    CHECK_STR(selected(&s), "ab cdefghi  jk\n");
    CHECK_STR(highlight(&s), "0-6 0-6 0-6 -");
    drag(&s, left_of(&s, 0, 3), right_of(&s, 2, 0));
    CHECK_STR(selected(&s), "cdefghi  j");
    click(&s, 1, 5, 2);
    CHECK_STR(selected(&s), "  ");
    screen_free(&s);

    /* Characters outside ASCII are part of words and come out as UTF-8. */
    screen_init(&s, 8, 2);
    screen_put(&s, 'a');
    screen_put(&s, 0xe9);
    screen_put(&s, 0x4e16);
    put_text(&s, " b");
    click(&s, 0, 1, 2);
    CHECK_STR(selected(&s), "a\xc3\xa9\xe4\xb8\x96");
    screen_free(&s);
}

/* The selection is on text, not on rows of the window. */
static void test_stays_on_text(void) {
    Screen s;
    screen_init(&s, 6, 3);
    const char *names[] = {"l1", "l2", "l3", "l4", "l5", "l6", "l7", "l8", "l9"};
    for (int i = 0; i < 5; i++) {
        put_line(&s, names[i]);
    }
    /* l1 to l3 are kept, the grid is l4, l5 and the cursor's row. Scrolled
     * back two lines the view is l2, l3, l4. */
    screen_scroll_view(&s, 2);
    drag(&s, left_of(&s, 0, 1), right_of(&s, 2, 0));
    CHECK_STR(selected(&s), "2\nl3\nl");
    CHECK_STR(highlight(&s), "1-6 0-6 0-1");
    CHECK(s.sel_start.line == 1 && s.sel_end.line == 3);

    /* The view moves: the same text is selected, in other rows. */
    screen_scroll_view(&s, 1);
    CHECK_STR(highlight(&s), "- 1-6 0-6");
    screen_view_bottom(&s);
    CHECK_STR(highlight(&s), "0-1 - -");
    CHECK_STR(selected(&s), "2\nl3\nl");

    /* More output: the lines go up and into the scrollback, the selection
     * goes with them. With the view scrolled back it stays in its rows. */
    screen_scroll_view(&s, 2);
    put_line(&s, names[5]);
    put_line(&s, names[6]);
    CHECK(s.selected && s.sel_start.line == 1 && s.sel_end.line == 3);
    CHECK_STR(selected(&s), "2\nl3\nl");
    CHECK(s.view_up == 4);
    CHECK_STR(highlight(&s), "1-6 0-6 0-1");
    /* With the view at the bottom it scrolls up with its text. */
    screen_view_bottom(&s);
    drag(&s, left_of(&s, 1, 0), right_of(&s, 1, 1));
    CHECK_STR(selected(&s), "l7");
    CHECK_STR(highlight(&s), "- 0-2 -");
    put_line(&s, names[7]);
    CHECK_STR(highlight(&s), "0-2 - -");
    put_line(&s, names[8]);
    CHECK_STR(highlight(&s), "- - -");
    CHECK_STR(selected(&s), "l7");
    screen_free(&s);

    /* A full scrollback, the view at its top, the selection on the oldest
     * lines. When the first of its lines is dropped the selection is given
     * up whole: what is left is not what was selected, and the rows it was
     * shown in now show other lines. */
    screen_init(&s, 6, 3);
    screen_set_scrollback(&s, 2);
    for (int i = 0; i < 4; i++) {
        put_line(&s, names[i]);
    }
    screen_scroll_view(&s, 2); /* l1, l2 kept; the view is l1, l2, l3 */
    drag(&s, left_of(&s, 0, 1), right_of(&s, 2, 0));
    CHECK_STR(selected(&s), "1\nl2\nl");
    CHECK_STR(highlight(&s), "1-6 0-6 0-1");
    s.view_moved = false;
    put_line(&s, names[4]);
    CHECK(!s.selected && s.view_moved);
    CHECK_STR(selected(&s), "(none)");
    CHECK_STR(highlight(&s), "- - -");
    CHECK(s.view_up == 2 && screen_view_top(&s) == 1); /* the view is l2, l3, l4 */

    /* A selection that begins below the dropped line stays on its text,
     * a row higher now, until its own first line goes. */
    drag(&s, left_of(&s, 1, 0), right_of(&s, 2, 0));
    CHECK_STR(selected(&s), "l3\nl");
    CHECK_STR(highlight(&s), "- 0-6 0-1");
    put_line(&s, names[5]);
    CHECK_STR(selected(&s), "l3\nl");
    CHECK_STR(highlight(&s), "0-6 0-1 -");
    put_line(&s, names[6]);
    CHECK_STR(selected(&s), "(none)");
    CHECK_STR(highlight(&s), "- - -");

    /* The same when the scrollback is emptied; a selection in the grid
     * loses nothing by that. */
    drag(&s, left_of(&s, 1, 0), right_of(&s, 2, 1));
    CHECK_STR(selected(&s), "l5\nl6");
    screen_clear_scrollback(&s);
    CHECK_STR(selected(&s), "(none)");
    drag(&s, left_of(&s, 0, 0), right_of(&s, 1, 1));
    CHECK_STR(selected(&s), "l6\nl7");
    screen_clear_scrollback(&s);
    CHECK_STR(selected(&s), "l6\nl7");
    screen_free(&s);

    /* With the button still down when the line of the press is dropped:
     * there is nothing to select from any more, wherever the pointer goes. */
    Selector sel = {0};
    screen_init(&s, 6, 3);
    screen_set_scrollback(&s, 2);
    for (int i = 0; i < 4; i++) {
        put_line(&s, names[i]);
    }
    screen_scroll_view(&s, 2);
    select_press(&sel, &s, left_of(&s, 0, 1), 1);
    select_move(&sel, &s, right_of(&s, 1, 1));
    CHECK_STR(selected(&s), "1\nl2");
    put_line(&s, names[4]);
    CHECK(!s.selected && sel.active);
    select_move(&sel, &s, right_of(&s, 2, 1));
    CHECK(!s.selected && !sel.active);
    select_move(&sel, &s, right_of(&s, 1, 1));
    CHECK_STR(selected(&s), "(none)");
    screen_free(&s);

    /* With no scrollback at all, text that leaves the top is gone and the
     * selection with it. */
    screen_init(&s, 6, 3);
    screen_set_scrollback(&s, 0);
    put_line(&s, "top");
    put_line(&s, "mid");
    drag(&s, left_of(&s, 0, 0), right_of(&s, 1, 2));
    CHECK_STR(selected(&s), "top\nmid");
    put_line(&s, "low");
    CHECK_STR(selected(&s), "(none)");
    CHECK(s.scrolled_off == 1);
    drag(&s, left_of(&s, 1, 0), right_of(&s, 1, 2));
    CHECK_STR(selected(&s), "low");
    put_line(&s, "x");
    CHECK_STR(selected(&s), "low");
    put_line(&s, "y");
    CHECK_STR(selected(&s), "(none)");
    screen_free(&s);
}

/* A press with Shift held carries the selection on to the pointer. */
static void test_extend(void) {
    Screen s;
    Selector sel = {0};
    screen_init(&s, 14, 4);
    put_line(&s, "hello world");
    put_line(&s, "foo (/usr/bin)");
    put_line(&s, "");
    put_text(&s, "end");

    /* Past its end: the end goes there. Before its start: the start. */
    drag(&s, left_of(&s, 0, 6), right_of(&s, 0, 10));
    CHECK_STR(selected(&s), "world");
    select_extend(&sel, &s, right_of(&s, 1, 2));
    CHECK(sel.active);
    CHECK_STR(selected(&s), "world\nfoo");
    select_release(&sel);
    select_extend(&sel, &s, left_of(&s, 0, 0));
    select_release(&sel);
    CHECK_STR(selected(&s), "hello world\nfoo");

    /* Inside it, the nearer end comes to the pointer: nearer by lines, and
     * by columns when both ends are as many lines away. */
    select_extend(&sel, &s, left_of(&s, 1, 1));
    select_release(&sel);
    CHECK_STR(selected(&s), "hello world\nf");
    select_extend(&sel, &s, left_of(&s, 0, 2));
    select_release(&sel);
    CHECK_STR(selected(&s), "llo world\nf");
    drag(&s, left_of(&s, 0, 2), right_of(&s, 0, 8));
    CHECK_STR(selected(&s), "llo wor");
    select_extend(&sel, &s, left_of(&s, 0, 4));
    select_release(&sel);
    CHECK_STR(selected(&s), "o wor");
    select_extend(&sel, &s, left_of(&s, 0, 7));
    select_release(&sel);
    CHECK_STR(selected(&s), "o w");

    /* The pointer can go on with the button down. */
    select_extend(&sel, &s, right_of(&s, 0, 10));
    CHECK_STR(selected(&s), "o world");
    select_move(&sel, &s, right_of(&s, 3, 2));
    CHECK_STR(selected(&s), "o world\nfoo (/usr/bin)\n\nend");
    select_move(&sel, &s, left_of(&s, 0, 1));
    CHECK_STR(selected(&s), "ell");
    select_release(&sel);

    /* With nothing selected it is an ordinary press. */
    screen_clear_selection(&s);
    select_extend(&sel, &s, left_of(&s, 1, 0));
    CHECK(sel.active && !s.selected);
    select_move(&sel, &s, right_of(&s, 1, 2));
    select_release(&sel);
    CHECK_STR(selected(&s), "foo");

    /* A selection made by words is carried on by words, one made by lines
     * by lines. */
    select_press(&sel, &s, left_of(&s, 0, 7), 2);
    select_release(&sel);
    CHECK_STR(selected(&s), "world");
    select_extend(&sel, &s, left_of(&s, 1, 6));
    select_release(&sel);
    CHECK_STR(selected(&s), "world\nfoo (/usr/bin");
    select_extend(&sel, &s, left_of(&s, 0, 2));
    select_release(&sel);
    CHECK_STR(selected(&s), "hello world\nfoo (/usr/bin");
    select_press(&sel, &s, left_of(&s, 1, 3), 3);
    select_release(&sel);
    CHECK_STR(selected(&s), "foo (/usr/bin)\n");
    select_extend(&sel, &s, left_of(&s, 3, 1));
    select_release(&sel);
    CHECK_STR(selected(&s), "foo (/usr/bin)\n\nend\n");
    select_extend(&sel, &s, left_of(&s, 0, 5));
    select_release(&sel);
    CHECK_STR(selected(&s), "hello world\nfoo (/usr/bin)\n\nend\n");
    screen_free(&s);
}

/* A fresh screen of 8 by 4 with "abcdefgh" on the first three rows and
 * "defg" selected in the second. */
static void init_selected(Screen *s) {
    screen_init(s, 8, 4);
    put_text(s, "abcdefghabcdefghabcdefgh");
    for (int y = 0; y < 3; y++) {
        s->lines[y].wrapped = false;
    }
    screen_move_to(s, 0, 3);
    drag(s, left_of(s, 1, 3), right_of(s, 1, 6));
}

/* A selection is given up when its text changes, and only then. */
static void test_given_up(void) {
    Screen s;
    init_selected(&s);
    CHECK_STR(selected(&s), "defg");

    /* Changes elsewhere, even in the same row, leave it alone. */
    put_text(&s, "x");
    screen_move_to(&s, 0, 1);
    put_text(&s, "ABC");
    screen_move_to(&s, 7, 1);
    put_text(&s, "H");
    screen_move_to(&s, 7, 1);
    screen_erase_line(&s, ERASE_AFTER);
    screen_move_to(&s, 2, 1);
    screen_erase_line(&s, ERASE_BEFORE);
    screen_erase_chars(&s, 1);
    screen_move_to(&s, 0, 0);
    screen_erase_line(&s, ERASE_ALL);
    screen_insert_chars(&s, 2);
    screen_move_to(&s, 0, 2);
    screen_delete_chars(&s, 2);
    screen_set_scroll_region(&s, 2, 3);
    screen_scroll_up(&s, 1);
    screen_scroll_down(&s, 1);
    screen_set_scroll_region(&s, 0, 3);
    screen_resize(&s, 8, 4); /* the size it has */
    CHECK(s.selected);
    CHECK_STR(selected(&s), "defg");
    screen_free(&s);

    /* Each of these changes selected text. */
    for (int change = 0;; change++) {
        init_selected(&s);
        screen_move_to(&s, 4, 1);
        switch (change) {
        case 0:
            put_text(&s, "X"); /* a character written over it */
            break;
        case 1:
            screen_erase_line(&s, ERASE_AFTER);
            break;
        case 2:
            screen_erase_line(&s, ERASE_BEFORE);
            break;
        case 3:
            screen_erase_chars(&s, 1);
            break;
        case 4:
            screen_move_to(&s, 0, 1);
            screen_insert_chars(&s, 1); /* it moves right */
            break;
        case 5:
            screen_move_to(&s, 0, 1);
            screen_delete_chars(&s, 1);
            break;
        case 6:
            screen_move_to(&s, 0, 0);
            screen_erase_display(&s, ERASE_AFTER);
            break;
        case 7:
            screen_erase_display(&s, ERASE_ALL);
            break;
        case 8:
            screen_move_to(&s, 0, 0);
            screen_insert_lines(&s, 1); /* it moves down */
            break;
        case 9:
            screen_move_to(&s, 0, 0);
            screen_delete_lines(&s, 1); /* it moves up, and not into the scrollback */
            break;
        case 10:
            screen_scroll_down(&s, 1);
            break;
        case 11:
            screen_set_scroll_region(&s, 1, 3);
            screen_scroll_up(&s, 1); /* out of a region below the first row */
            break;
        case 12:
            screen_move_to(&s, 0, 0);
            screen_reverse_linefeed(&s);
            break;
        case 13:
            screen_resize(&s, 9, 4);
            break;
        case 14:
            screen_resize(&s, 8, 3);
            break;
        default:
            change = -1;
            break;
        }
        if (change < 0) {
            screen_free(&s);
            break;
        }
        if (s.selected) {
            fprintf(stderr, "change %d left the selection in place\n", change);
        }
        CHECK(!s.selected);
        screen_free(&s);
    }

    /* Scrolling off the top keeps it; so does scrolling a region that
     * starts at the first row, for text inside the region. Text below
     * such a region stands still while the rest moves up: that is lost. */
    init_selected(&s);
    screen_scroll_up(&s, 2);
    CHECK_STR(selected(&s), "defg");
    CHECK(s.sel_start.line == 1 && s.scrolled_off == 2);
    screen_free(&s);
    init_selected(&s);
    screen_set_scroll_region(&s, 0, 2);
    screen_scroll_up(&s, 1);
    CHECK_STR(selected(&s), "defg");
    screen_set_scroll_region(&s, 0, 3);
    drag(&s, left_of(&s, 3, 0), right_of(&s, 3, 0));
    CHECK(s.selected);
    screen_set_scroll_region(&s, 0, 2);
    screen_scroll_up(&s, 1);
    CHECK(!s.selected);
    screen_free(&s);
}

void test_select(void) {
    test_characters();
    test_words_and_lines();
    test_stays_on_text();
    test_extend();
    test_given_up();
}

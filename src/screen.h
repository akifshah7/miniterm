#ifndef MINITERM_SCREEN_H
#define MINITERM_SCREEN_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* The screen model: a grid of character cells and a cursor, the lines that
 * have scrolled off its top, which of all that the window is looking at,
 * and which part of the text is selected. It knows nothing about escape
 * codes, windows or pixels. */

#define SCREEN_TAB_WIDTH 8
/* How many lines that scrolled off the top are kept. */
#define SCREEN_SCROLLBACK_LINES 10000

/* A colour: the terminal's default, one of the 256 of the palette, or
 * red, green and blue given directly. Which colour the default and each
 * palette entry is, is the renderer's business. */
typedef uint32_t Color;
#define COLOR_DEFAULT 0u
#define COLOR_INDEXED(n) (0x01000000u | (uint32_t)(n))
#define COLOR_RGB(r, g, b) \
    (0x02000000u | (uint32_t)(r) << 16 | (uint32_t)(g) << 8 | (uint32_t)(b))
#define COLOR_IS_INDEXED(c) ((c) >> 24 == 1)
#define COLOR_IS_RGB(c) ((c) >> 24 == 2)
#define COLOR_VALUE(c) ((c) & 0x00ffffffu) /* the index, or 0xRRGGBB */

enum {
    ATTR_BOLD = 1,
    ATTR_DIM = 2,
    ATTR_ITALIC = 4,
    ATTR_UNDERLINE = 8,
    ATTR_REVERSE = 16
};

/* How a character looks. */
typedef struct {
    Color fg, bg;
    uint8_t attrs; /* ATTR_ bits */
} Style;

/* A character that is two cells wide is in the first of them, and the
 * second holds CELL_NONE: no character of its own. The two are never
 * apart; when one of them is written over or erased, the other becomes a
 * blank. A cell also holds CELL_NONE at the right edge where a wide
 * character did not fit any more and went to the next line. */
#define CELL_NONE 0u

/* A character that takes no cell (a combining accent, a joiner, a
 * variation selector) is kept in the cell of the character it follows:
 * up to CELL_MARKS of them, in the order they came, 0 where there is none.
 * They go wherever the cell goes and are gone when it is written over or
 * erased. A cell without a character has none. */
#define CELL_MARKS 2
/* The most bytes of UTF-8 a cell's text is: its character and its marks. */
#define CELL_TEXT_MAX ((1 + CELL_MARKS) * 4)

typedef struct {
    uint32_t ch; /* Unicode code point; a blank cell holds ' ' */
    Style style;
    uint32_t marks[CELL_MARKS];
} Cell;

/* True if cell x of a row is the second half of the wide character in
 * the cell before it. */
bool cell_is_tail(const Cell *cells, int x);
/* True for a blank with no mark on it. */
bool cell_is_blank(const Cell *cell);
/* Writes the cell's character and its marks as UTF-8, CELL_TEXT_MAX bytes
 * at most, and returns how many; 0 for a cell without a character. */
size_t cell_text(const Cell *cell, char *out);

typedef struct {
    Cell *cells;
    /* The text ran off the right edge and continues on the next line; there
     * is no newline between them. Cleared again when the end of the line is
     * erased or the cursor backs up onto it from the line below. */
    bool wrapped;
    bool dirty; /* changed since it was last drawn */
} Line;

/* A line that scrolled off the top, as wide as it was then, less the
 * blank cells in the default style at its end unless it runs on into the
 * next line. */
typedef struct {
    Cell *cells;
    int len;
    bool wrapped;
} SavedLine;

/* A place in the text. Lines are numbered from the first line the terminal
 * ever showed, and a line keeps its number when it scrolls up the grid
 * and into the scrollback: the grid's first row is line scrolled_off. The
 * column is an edge between two cells: 0 is left of the first cell, cols
 * is right of the last. One more, cols + 1, is past the end of the line:
 * a selection that ends there takes in the line's newline. The edge
 * between the two cells of a wide character is no place: a selection that
 * would start or end there takes the whole character in. */
typedef struct {
    int64_t line;
    int col;
} Pos;

/* The character sets of a VT100. A program names two of them, G0 and G1,
 * and says which of the two the characters it sends are to be read in.
 * In the graphics set the small letters and a few signs stand for the
 * pieces of a frame and other pictures; term.c knows which. The screen
 * only keeps what was chosen, with the pen: it goes along to the other
 * screen, and is saved and restored with the cursor. */
typedef enum { CHARSET_ASCII, CHARSET_GRAPHICS } Charset;

typedef struct {
    Charset g[2]; /* G0 and G1 */
    int in_use;   /* 0 or 1: the one printed characters are read in */
} Charsets;

/* What the cursor looks like: the whole cell, a line under the character,
 * or a line before it. */
typedef enum { CURSOR_BLOCK, CURSOR_UNDERLINE, CURSOR_BAR } CursorShape;

typedef struct {
    int cols, rows;
    Line *lines; /* rows entries, top first */
    int cx, cy;  /* cursor column and row, zero-based */
    /* A program has asked for the cursor not to be shown. It is still
     * where it is, and moves and writes as ever. */
    bool cursor_hidden;
    /* The shape a program has asked the cursor to have, and whether it
     * asked for it to blink (DECSCUSR). A block that does not blink until
     * one asks. */
    CursorShape cursor_shape;
    bool cursor_blinks;
    /* A character was written in the last column: the cursor stays there and
     * the next printed character goes to the start of the next line. */
    bool wrap_pending;
    /* The cursor was put on its row by a program that named the row (CUP,
     * HVP, VPA, restoring a saved cursor), and has not left it since by a
     * line feed, a wrap, a backspace or a move by a number of rows. A
     * program that names rows is painting the screen row by row; one
     * that does not is going on with its text, as a shell's line editor
     * does on a command line that takes several rows. This is what tells
     * the two apart when the start of a row is written or erased: see
     * "which rows are one line" below. */
    bool addressed;
    /* The style characters are written in from now on. Erased cells and
     * the blank lines that scrolling brings in take its background colour
     * and nothing else of it. The line a wrap at the right edge scrolls
     * in is the exception: see screen_put. */
    Style pen;
    /* The character sets a program has chosen: ASCII, twice, until one
     * chooses otherwise. */
    Charsets charsets;
    /* The scroll region: the first and last row that move when the screen
     * scrolls, zero-based. The whole screen unless a program narrows it. */
    int top, bottom;
    /* Where the cursor was when it was last saved; the top left corner
     * before anything was. */
    int saved_cx, saved_cy;
    bool saved_wrap_pending;
    Style saved_pen;
    Charsets saved_charsets;

    /* The scrollback: the last scrollback_count lines that left the top,
     * oldest first, in a ring of scrollback_max slots that starts at
     * scrollback_first. */
    SavedLine *scrollback;
    int scrollback_max, scrollback_first, scrollback_count;
    /* How many lines above the grid the window is looking: 0 shows the
     * grid, scrollback_count has the oldest kept line in the top row. */
    int view_up;
    /* What the window shows has changed in a way the lines' dirty flags do
     * not tell (the view moved, or the selection changed); the renderer
     * draws every row and clears this. */
    bool view_moved;
    /* How many lines have left the top of the grid since the start, kept
     * or not. */
    int64_t scrolled_off;

    /* The selected text: from sel_start up to sel_end, which comes later. */
    bool selected;
    Pos sel_start, sel_end;
} Screen;

void screen_init(Screen *s, int cols, int rows);
void screen_free(Screen *s);

/* Keeps the text that still fits. When rows are lost, lines leave from the
 * top only as far as needed to keep the cursor's line on screen, and go to
 * the scrollback; the saved cursor goes up with its line. The scroll
 * region becomes the whole screen again. */
void screen_resize(Screen *s, int cols, int rows);

/* A terminal has two screens, and a program can change from one to the
 * other: `to` becomes the one in use and `from` is put aside, to be come
 * back to as it is. Both are the same size. What belongs to the terminal
 * and not to either screen goes along: where the cursor is, whether it is
 * shown, the pen, the character sets and the scroll region. What stays
 * behind in each is its text, its scrollback and its saved cursor. `from`
 * gives up its selection and its view returns to the grid; `to` is drawn
 * whole. */
void screen_hand_over(Screen *to, Screen *from);

/* ---- the scrollback and the view ----
 *
 * Lines that scroll off the top of the grid are kept when the scroll
 * region starts at the first row: by a line feed or a wrap on the region's
 * last row, by screen_scroll_up, and by a resize that loses rows. Lines
 * that are deleted, erased or scrolled out of a region further down are
 * not.
 *
 * The view is the rows the window shows. Scrolled back, it stays on the
 * same lines while more arrive below; only when the lines it shows are the
 * oldest and are dropped to make room does it move on with them. */

/* How many lines to keep from now on; SCREEN_SCROLLBACK_LINES to begin
 * with, 0 for none. Forgets the lines kept so far. */
void screen_set_scrollback(Screen *s, int max_lines);
/* Forgets the lines kept so far; the view returns to the grid. */
void screen_clear_scrollback(Screen *s);

/* Kept line i, the oldest being 0; there are scrollback_count of them. */
const SavedLine *screen_kept_line(const Screen *s, int i);

/* Moves the view by a number of lines, back into the scrollback (lines > 0)
 * or forward again, stopping at the oldest line and at the grid. Returns
 * true if it moved. */
bool screen_scroll_view(Screen *s, int lines);
/* Back to the grid. Returns true if the view was somewhere else. */
bool screen_view_bottom(Screen *s);

/* The cells in row y of the view. There are *len of them, which is less
 * than cols for a kept line that was shorter; the rest of the row is
 * blank. *line is the grid's line shown there, or NULL for a kept one. */
const Cell *screen_view_row(const Screen *s, int y, int *len, Line **line);
/* Where in the view the cursor is. False when it is below the last row,
 * or hidden. */
bool screen_view_cursor(const Screen *s, int *x, int *y);

/* Writes a character at the cursor and advances, wrapping at the right
 * edge. Returns how many cells it took. A wide character takes two and is
 * never cut in half by the edge: with one cell left on the line it goes
 * to the next. A wide one on a screen one column wide is not kept: 0.
 *
 * A wrap on the last line of the scroll region scrolls it, and the line
 * that comes in is blank in the default background, not the pen's: the
 * program did not ask for a scroll, and what the character leaves free of
 * the new line would otherwise be in the colour of its text.
 *
 * A character that takes no cell (a combining mark) joins the character
 * before the cursor, in that character's cell, and the cursor stays: 0.
 * It is not kept when there is no character before the cursor on its
 * line, or when that one has CELL_MARKS marks already. */
int screen_put(Screen *s, uint32_t cp);

void screen_carriage_return(Screen *s);
/* Moves down a line in the same column. On the last line of the scroll
 * region the region scrolls up instead; on the last line of the screen
 * below the region nothing happens. */
void screen_linefeed(Screen *s);
/* The opposite: up a line, scrolling the region down from its first line. */
void screen_reverse_linefeed(Screen *s);
/* Moves left one column. From the left edge of a line that the line above
 * wrapped onto, it goes back up to the end of that line, so that text can be
 * rubbed out across a wrap with nothing but backspaces and blanks. */
void screen_backspace(Screen *s);
void screen_tab(Screen *s);

/* Cursor movement that stops at the edges and never scrolls. Moving by a
 * number of rows also stops at the edge of the scroll region, unless the
 * cursor is already past that edge. screen_move_to is for a place that is
 * named by its row; to another column of the same row the cursor goes
 * with screen_move_to_column or screen_move_by, which do not say that the
 * row was named. */
void screen_move_to(Screen *s, int x, int y);
void screen_move_to_column(Screen *s, int x);
void screen_move_by(Screen *s, int dx, int dy);

/* ---- which rows are one line ----
 *
 * A row that text ran over the right edge of is marked `wrapped`: it and
 * the row below are one line, to a selection, a copy and a search. The
 * mark is set by the character that wraps and by nothing else. It is
 * taken off the row
 *
 *   - when the end of the row is erased, or the cursor backs up onto it
 *     from the row below;
 *   - when the row below is moved away, scrolled or blanked whole;
 *   - when the row below is erased whole or from its start to the cursor
 *     (EL 2, EL 1);
 *   - when the first cell of the row below is written, or erased from the
 *     cursor on (EL 0, ED 0, ECH), while the cursor is `addressed`: put on
 *     that row by its number.
 *
 * The last two are for programs that paint over the lower row of a line
 * that wrapped, after which the two rows have nothing to do with each
 * other. A line editor does to the lower rows of its own command line
 * what such a program does (bash: carriage return, erase to the end of
 * the line, the new text), and its line is still one line; it moves by
 * rows and never names one, and erases only from the cursor on. A
 * program that repaints a lower row the same way, without naming the row
 * and without erasing all of it, cannot be told from the editor, and the
 * mark stays. */

/* Everything a program can have set is as it was at the start: a blank
 * grid with the cursor in the top left corner and shown, the default pen,
 * the whole screen as the scroll region, nothing saved, and no scrollback.
 * The size stays. */
void screen_reset(Screen *s);

/* Remembers the cursor's place and the pen, and goes back to them. */
void screen_save_cursor(Screen *s);
void screen_restore_cursor(Screen *s);

typedef enum {
    ERASE_AFTER,  /* from the cursor to the end, the cursor's cell included */
    ERASE_BEFORE, /* from the start to the cursor, the cursor's cell included */
    ERASE_ALL
} EraseMode;

/* Blanks part of the cursor's line, or of the screen. The cursor stays. */
void screen_erase_line(Screen *s, EraseMode mode);
void screen_erase_display(Screen *s, EraseMode mode);
/* Blanks n cells from the cursor on; nothing moves. */
void screen_erase_chars(Screen *s, int n);

/* Opens a gap of n blanks at the cursor, pushing the rest of the line right
 * and off the edge; or closes one, pulling the rest left. */
void screen_insert_chars(Screen *s, int n);
void screen_delete_chars(Screen *s, int n);

/* Opens n blank lines at the cursor's line, pushing it and the lines below
 * down and off the end of the scroll region; or removes n lines there,
 * pulling the rest up. The cursor goes to the left edge. Nothing happens
 * when the cursor is outside the scroll region. */
void screen_insert_lines(Screen *s, int n);
void screen_delete_lines(Screen *s, int n);

/* Sets the scroll region to rows top..bottom, zero-based, and puts the
 * cursor in the top left corner. A region of less than two lines is refused
 * (false) and changes nothing. */
bool screen_set_scroll_region(Screen *s, int top, int bottom);

/* Moves the lines of the scroll region up or down by n; blank lines come in
 * at the other end. The cursor stays. Lines that go up and out of a region
 * that starts at the first row are kept in the scrollback. */
void screen_scroll_up(Screen *s, int n);
void screen_scroll_down(Screen *s, int n);

/* ---- line numbers and the selection ----
 *
 * The selection is a stretch of text between two places, and it stays on
 * that text: lines keep their numbers while they scroll up, so nothing has
 * to be done when output arrives below. It is given up as soon as any of
 * its text changes: a character written over it or a mark put on one of
 * its characters, an erase, lines moved
 * within the grid other than by scrolling off the top, a new window size,
 * and its first line being dropped from the scrollback. */

/* The number of the oldest kept line (of the grid's first row when there
 * is none), and of the line in the first row of the view. */
int64_t screen_first_line(const Screen *s);
int64_t screen_view_top(const Screen *s);

/* The cells of a numbered line, kept or in the grid: *len of them, as in
 * screen_view_row; *wrapped says whether it runs on into the next line.
 * NULL for a line that is not there (any more, or yet). */
const Cell *screen_line(const Screen *s, int64_t line, int *len, bool *wrapped);
/* True if what the window shows of a numbered line runs on into the next
 * line, which is there: the two are read as one. A kept line that is
 * wider than the window is shown without its end, so what follows in the
 * window is not what follows in the text, and it does not run on. */
bool screen_runs_on(const Screen *s, int64_t line);

/* Selects the text between two places, given in either order; places
 * outside the lines that exist are moved to the nearest that does. Nothing
 * is selected when there is nothing between them. */
void screen_select(Screen *s, Pos a, Pos b);
void screen_clear_selection(Screen *s);
/* The selected cells in row y of the view: columns *from up to but not
 * including *to. False when there are none. */
bool screen_selection_in_row(const Screen *s, int y, int *from, int *to);

/* The four below read the view: what the window shows, which is the grid
 * unless the view has been scrolled back. */

/* Row y as UTF-8 without trailing blanks. Returns the length; buf needs
 * cols * CELL_TEXT_MAX + 1 bytes. A wide character is there once, and a
 * mark follows the character it is on, so a row can have fewer or more
 * characters than it has cells. */
size_t screen_row_text(const Screen *s, int y, char *buf);

/* Every row as a line of UTF-8, trailing blanks removed. */
void screen_write_text(const Screen *s, FILE *out);

/* Not the view but the scrollback: every kept line as a line of UTF-8,
 * the oldest first, trailing blanks removed. */
void screen_write_scrollback(const Screen *s, FILE *out);

/* The colours and attributes of every cell, one line for each stretch of
 * cells in a row that look alike:
 *
 *     ROW:FIRST-LAST fg=COLOUR bg=COLOUR ATTRIBUTES "the characters"
 *
 * Rows and columns count from 1. A colour is "default", a palette index
 * from 0 to 255, or #rrggbb. The attributes are bold, dim, italic,
 * underline and reverse, with commas between, or "-" for none. Blank cells
 * in the default style at the end of a row are left out. A wide character
 * counts as the two columns it takes and is written once; marks are
 * written after the character they are on and count as no column. */
void screen_write_cells(const Screen *s, FILE *out);

/* True if text is on the screen: within one row, or running on from a row
 * into the rows its line wraps onto. With whole_row, one row must equal
 * it. */
bool screen_find(const Screen *s, const char *text, bool whole_row);

#endif

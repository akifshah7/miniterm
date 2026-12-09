#ifndef MINITERM_APP_H
#define MINITERM_APP_H

#include <SDL.h>
#include <stdbool.h>

#include "pty.h"
#include "render.h"
#include "search.h"
#include "select.h"
#include "session.h"
#include "term.h"

typedef struct Script Script;

typedef struct {
    int cols, rows;
    int scale;
    const char *script_path; /* NULL: a person is at the keyboard */
    const char *record_path; /* NULL: the session is not written down */
    char **command;          /* what the first tab runs */
    char **shell;            /* what a new tab or pane runs: the user's shell */
} Options;

#define APP_MAX_TABS RENDER_MAX_TABS
/* A tab is one pane or two side by side. */
#define TAB_MAX_PANES 2

struct App;

/* One pane: a shell on a pseudo-terminal of its own, the terminal it draws
 * on, and what belongs to the two. */
typedef struct Pane {
    struct App *app;
    int id;             /* never used twice; a wake event names its pane by it */
    char *name;         /* what the pane is called while its program has set no
                         * title: the command it runs */
    Term term;
    Pty pty;
    RenderView view;    /* where in the window it is drawn when its tab is in front */

    /* A helper thread sleeps until the shell has output or has exited, then
     * posts the app's wake_event with this pane's id and waits on
     * waker_resume before sleeping again. */
    SDL_Thread *waker;
    SDL_sem *waker_resume;
    int waker_stop[2];
    SDL_atomic_t pty_open;
    bool waker_waiting; /* the helper is parked until we have read everything */

    bool recorded;      /* what its terminal is given goes to the app's recording */
    bool shell_gone;    /* the shell exited or closed the terminal */
    Uint64 last_output; /* when the shell last wrote something */
    Selector selector;  /* the selection the left mouse button is making */
    Search search;      /* the search box; while it is open it has the keyboard */
    unsigned told_buttons; /* buttons whose press the program was told of, a bit each */
    int told_col, told_row; /* the cell of the last thing it was told */
} Pane;

/* One tab: its panes from left to right, which share the window below the
 * tab bar equally, and the one of them that is focused: where the keyboard
 * goes while the tab is in front. Tabs share the window; the one in front
 * is the one the window shows. */
typedef struct Tab {
    Pane *panes[TAB_MAX_PANES];
    int pane_count;     /* at least 1 */
    int focus;
    /* Ctrl+Shift+W found something running here and asks whether the tab
     * is to be closed all the same. While it asks, the question has the
     * keyboard. These are its wordings, the longest first. */
    bool asking;
    char question[RENDER_NOTICE_TEXTS][RENDER_NOTICE_COLS + 1];
} Tab;

/* The running program: one window showing one of its tabs. */
typedef struct App {
    SDL_Window *window;
    SDL_Surface *frame; /* wraps renderer.pixels for copying to the window */
    Renderer renderer;

    /* There is always at least one tab; `tab` is the one in front. */
    Tab *tabs[APP_MAX_TABS];
    int tab_count;
    Tab *tab;
    int next_pane_id;
    char **shell;       /* what a new tab or pane runs */
    Uint32 wake_event;
    bool check_exit;    /* some child has exited: see which shells are gone */

    bool shell_gone;    /* the last shell has exited: nothing is left running */
    bool need_draw;
    bool need_present;  /* the window lost its contents; copy the frame again */
    Uint64 last_present;
    Uint64 blink_since; /* when a key or output last made a blinking cursor show */
    int mouse_x, mouse_y; /* where the pointer last was, in window pixels */
    bool mouse_in;      /* and it is still over the window, as far as events have said */
    bool shift_down;    /* a Shift key is held, as far as key events have said */
    bool bar_drag;      /* the left button holds the thumb of the focused pane's scrollbar */
    int bar_grab;       /* how far below the thumb's top it took hold */
    Uint16 text_mod;    /* modifiers of the key press that typed text follows */
    bool key_sent;      /* that key press was sent already; its text is not wanted */

    Script *script;
    /* --record: what the terminal of the pane the window began with is
     * given, written down as it is given (session.h). Its other panes and
     * tabs are not recorded. */
    SessionWriter record;
    Uint64 record_start;
    bool quit;
} App;

/* Runs the terminal until the shell exits, the window is closed or the
 * script ends. Returns the process exit code. */
int app_run(const Options *opt);

/* The focused pane of the tab in front: where the keyboard goes. */
Pane *app_pane(const App *a);

/* What a script can do. Keys and text go through the same event queue as a
 * real keyboard, and what is saved or looked at is the focused pane of the
 * tab in front. Cells are counted in that pane. */
void app_inject_text(App *a, const char *utf8);
void app_inject_key(App *a, SDL_Keycode sym, Uint16 mod);
/* Turns the mouse wheel: notches > 0 away from the hand, which scrolls back. */
void app_inject_wheel(App *a, int notches);
/* The mouse: the pointer goes to a cell of the window, counted from 0, to
 * its left edge, its middle or its right edge, and a button (SDL_BUTTON_
 * LEFT, MIDDLE or RIGHT) goes down for the clicks-th time in a row, comes up, or
 * neither (button 0). */
typedef enum { CELL_LEFT, CELL_MIDDLE, CELL_RIGHT } CellSide;
void app_inject_mouse(App *a, int col, int row, CellSide side, int button, bool down, int clicks);
/* A button comes up where the pointer is. */
void app_inject_release(App *a, int button);
/* The pointer leaves the window. */
void app_inject_leave(App *a);
/* A Shift key goes down or comes up. */
void app_inject_shift(App *a, bool down);
/* A click of the left button on a cell with Shift held, which carries the
 * selection on to that cell and takes it in: the pointer is put on the
 * cell's far side as seen from the selection. */
void app_inject_shift_click(App *a, int col, int row);
/* Puts a text on the clipboard, as another program copying it would. */
void app_set_clipboard(App *a, const char *text);
/* Which tab is in front, counted from 0, and what a tab is called: the
 * title the program in its focused pane gave the window, or else the
 * command that pane runs. */
int app_front_tab(const App *a);
const char *app_tab_name(const App *a, int index);
/* A click of the left button on a tab of the tab bar, counted from 0. */
void app_inject_tab_click(App *a, int index);
/* A click of the left button in the middle of a pane of the tab in front,
 * counted from 0 at the left. */
void app_inject_pane_click(App *a, int index);
/* The left button on the scrollbar, level with the middle of a row of the
 * window, counted from 0 (rows before the first and after the last are
 * above and below the window): a click there, or with drag a press on the
 * middle of the thumb that is moved there and let go. */
void app_inject_scrollbar(App *a, int row, bool drag);
/* Asks for the window size at which the focused pane has this grid. */
void app_request_grid(App *a, int cols, int rows);
bool app_save_text(App *a, const char *path);
bool app_save_cells(App *a, const char *path);
/* Every line that has scrolled off the top of the shell's screen and is
 * kept, the oldest first, whichever screen is in use. */
bool app_save_scrollback(App *a, const char *path);
bool app_save_png(App *a, const char *path);
/* What the window is called: the title SDL was last given for it. */
const char *app_window_title(App *a);
/* The same as a line of text. */
bool app_save_title(App *a, const char *path);
/* The selected text; an empty file when nothing is selected. */
bool app_save_selection(App *a, const char *path);
/* The web address that is underlined in the window as it was last drawn,
 * because the pointer is over it, for the caller to free; NULL when none
 * is. While need_draw is set the window is behind and this with it. */
char *app_link(App *a);
/* What the tab in front asks before it is closed, in its longest
 * wording; NULL when it asks nothing. */
const char *app_question(const App *a);
/* The text of the clipboard, or of the primary selection, whoever owns it. */
bool app_save_clipboard(App *a, const char *path, bool primary);

#endif

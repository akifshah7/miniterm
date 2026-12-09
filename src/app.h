#ifndef MINITERM_APP_H
#define MINITERM_APP_H

#include <SDL.h>
#include <stdbool.h>

#include "pty.h"
#include "render.h"
#include "select.h"
#include "term.h"

typedef struct Script Script;

typedef struct {
    int cols, rows;
    int scale;
    const char *script_path; /* NULL: a person is at the keyboard */
    char **command;          /* NULL: the user's shell */
} Options;

/* The running program: one window showing one terminal. */
typedef struct App {
    SDL_Window *window;
    SDL_Surface *frame; /* wraps renderer.pixels for copying to the window */
    Renderer renderer;
    Term term;
    Pty pty;

    /* A helper thread sleeps until the shell has output or has exited, then
     * posts wake_event and waits on waker_resume before sleeping again. */
    SDL_Thread *waker;
    SDL_sem *waker_resume;
    int waker_stop[2];
    SDL_atomic_t pty_open;
    Uint32 wake_event;
    bool waker_waiting; /* the helper is parked until we have read everything */
    bool check_exit;

    bool shell_gone;    /* the shell exited or closed the terminal */
    bool need_draw;
    bool need_present;  /* the window lost its contents; copy the frame again */
    Uint64 last_present;
    Uint64 last_output; /* when the shell last wrote something */
    Uint64 blink_since; /* when a key or output last made a blinking cursor show */
    Selector selector;  /* the selection the left mouse button is making */
    int mouse_x, mouse_y; /* where the pointer last was, in window pixels */
    bool shift_down;    /* a Shift key is held, as far as key events have said */
    unsigned told_buttons; /* buttons whose press the program was told of, a bit each */
    int told_col, told_row; /* the cell of the last thing it was told */
    bool bar_drag;      /* the left button holds the scrollbar's thumb */
    int bar_grab;       /* how far below the thumb's top it took hold */
    Uint16 text_mod;    /* modifiers of the key press that typed text follows */
    bool key_sent;      /* that key press was sent already; its text is not wanted */

    Script *script;
    bool quit;
} App;

/* Runs the terminal until the shell exits, the window is closed or the
 * script ends. Returns the process exit code. */
int app_run(const Options *opt);

/* What a script can do. Keys and text go through the same event queue as a
 * real keyboard. */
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
/* A Shift key goes down or comes up. */
void app_inject_shift(App *a, bool down);
/* A click of the left button on a cell with Shift held, which carries the
 * selection on to that cell and takes it in: the pointer is put on the
 * cell's far side as seen from the selection. */
void app_inject_shift_click(App *a, int col, int row);
/* Puts a text on the clipboard, as another program copying it would. */
void app_set_clipboard(App *a, const char *text);
/* The left button on the scrollbar, level with the middle of a row of the
 * window, counted from 0 (rows before the first and after the last are
 * above and below the window): a click there, or with drag a press on the
 * middle of the thumb that is moved there and let go. */
void app_inject_scrollbar(App *a, int row, bool drag);
void app_request_grid(App *a, int cols, int rows);
bool app_save_text(App *a, const char *path);
bool app_save_cells(App *a, const char *path);
/* Every line that has scrolled off the top of the shell's screen and is
 * kept, the oldest first, whichever screen is in use. */
bool app_save_scrollback(App *a, const char *path);
bool app_save_png(App *a, const char *path);
/* The selected text; an empty file when nothing is selected. */
bool app_save_selection(App *a, const char *path);
/* The text of the clipboard, or of the primary selection, whoever owns it. */
bool app_save_clipboard(App *a, const char *path, bool primary);

#endif

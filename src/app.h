#ifndef MINITERM_APP_H
#define MINITERM_APP_H

#include <SDL.h>
#include <stdbool.h>

#include "pty.h"
#include "render.h"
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
void app_request_grid(App *a, int cols, int rows);
bool app_save_text(App *a, const char *path);
bool app_save_cells(App *a, const char *path);
bool app_save_png(App *a, const char *path);

#endif

#include "app.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "font.h"
#include "input.h"
#include "png.h"
#include "script.h"
#include "url.h"
#include "util.h"
#include "xerror.h"

/* What programs are told they are running in. Only part of what an xterm
 * understands is implemented so far (see term.h): enough for a shell's line
 * editor, and for programs that fill the window, such as vim and less. */
#define TERM_NAME "xterm-256color"
/* What the window is called until a program gives it a title. */
#define WINDOW_NAME "miniterm"

#define FRAME_MS 10            /* shortest time between two window updates */
#define READ_BUDGET (256 * 1024) /* shell output handled before drawing again */
#define RETRY_WRITE_MS 5
/* An unterminated string swallows all output after it. If the shell then
 * falls silent for this long, the string is given up (term_give_up_string).
 * Long enough that a string cut in two by a slow connection survives. */
#define STRING_IDLE_MS 1000
#define WHEEL_LINES 3 /* lines the view moves for one notch of the mouse wheel */

/* ---- the helper threads that watch the shells ---- */

/* One for each pane. It touches nothing the main loop changes: its pane's
 * descriptors, which stay as they are for as long as it runs, and the
 * semaphore. */
static int waker_main(void *arg) {
    Pane *p = arg;
    for (;;) {
        struct pollfd fds[3] = {
            {SDL_AtomicGet(&p->pty_open) ? p->pty.fd : -1, POLLIN, 0},
            {p->pty.exit_fd, POLLIN, 0},
            {p->waker_stop[0], POLLIN, 0},
        };
        if (poll(fds, 3, -1) < 0) {
            if (errno == EINTR) {
                continue;
            }
            return 1;
        }
        if (fds[2].revents) {
            return 0;
        }
        SDL_Event e;
        SDL_zero(e);
        e.type = p->app->wake_event;
        e.user.code = p->id;
        while (SDL_PushEvent(&e) < 0) {
            SDL_Delay(10); /* the event queue is full; the main loop will drain it */
        }
        SDL_SemWait(p->waker_resume);
    }
}

static bool start_waker(Pane *p) {
    if (pipe(p->waker_stop) < 0) {
        return false;
    }
    fcntl(p->waker_stop[0], F_SETFD, FD_CLOEXEC);
    fcntl(p->waker_stop[1], F_SETFD, FD_CLOEXEC);
    SDL_AtomicSet(&p->pty_open, 1);
    p->waker_resume = SDL_CreateSemaphore(0);
    if (!p->waker_resume) {
        return false;
    }
    p->waker = SDL_CreateThread(waker_main, "pty-waker", p);
    return p->waker != NULL;
}

static void stop_waker(Pane *p) {
    if (p->waker) {
        if (write(p->waker_stop[1], "", 1) < 0) {
            /* cannot happen on an empty pipe */
        }
        SDL_SemPost(p->waker_resume);
        SDL_WaitThread(p->waker, NULL);
        p->waker = NULL;
    }
    if (p->waker_resume) {
        SDL_DestroySemaphore(p->waker_resume);
        p->waker_resume = NULL;
    }
    for (int i = 0; i < 2; i++) {
        if (p->waker_stop[i] >= 0) {
            close(p->waker_stop[i]);
            p->waker_stop[i] = -1;
        }
    }
}

/* ---- window and drawing ---- */

Pane *app_pane(const App *a) {
    return a->tab->panes[a->tab->focus];
}

/* The grid of the index-th of count panes side by side in the window as it
 * is. */
static void pane_grid(const App *a, int index, int count, int *cols, int *rows) {
    int x0, x1;
    render_view_span(&a->renderer, count, index, &x0, &x1);
    render_grid_for_pixels(&a->renderer, x1 - x0, a->renderer.height, cols, rows);
}

/* When something a recorded terminal is given came, counted from the
 * start of the recording. */
static uint64_t record_ms(const App *a) {
    return SDL_GetTicks64() - a->record_start;
}

/* Makes a pane the index-th of count in its tab, and tells its shell if
 * that changes its size. */
static void place_pane(App *a, Pane *p, int index, int count) {
    int cols, rows;
    pane_grid(a, index, count, &cols, &rows);
    render_view_place(&p->view, index, count);
    if (cols != p->term.screen.cols || rows != p->term.screen.rows) {
        term_resize(&p->term, cols, rows);
        if (p->recorded) {
            session_write_size(&a->record, record_ms(a), cols, rows);
        }
        pty_resize(&p->pty, cols, rows, cols * a->renderer.cell_w, rows * a->renderer.cell_h);
    }
}

static void fit_to_window(App *a) {
    int w, h;
    SDL_Surface *ws = SDL_GetWindowSurface(a->window);
    if (ws) {
        w = ws->w;
        h = ws->h;
    } else {
        SDL_GetWindowSize(a->window, &w, &h);
    }
    if (render_set_size(&a->renderer, w, h)) {
        if (a->frame) {
            SDL_FreeSurface(a->frame);
        }
        a->frame = SDL_CreateRGBSurfaceWithFormatFrom(a->renderer.pixels, a->renderer.width,
                                                      a->renderer.height, 32,
                                                      a->renderer.width * 4,
                                                      SDL_PIXELFORMAT_RGB888);
    }
    /* Every pane has its share of the window, in front or not. */
    for (int i = 0; i < a->tab_count; i++) {
        Tab *t = a->tabs[i];
        for (int j = 0; j < t->pane_count; j++) {
            place_pane(a, t->panes[j], j, t->pane_count);
        }
    }
    a->need_draw = true;
}

static void present(App *a, int y0, int y1) {
    SDL_Surface *ws = SDL_GetWindowSurface(a->window);
    if (!ws || !a->frame) {
        return;
    }
    SDL_Rect src = {0, y0, a->renderer.width, y1 - y0};
    SDL_Rect dst = src;
    SDL_BlitSurface(a->frame, &src, ws, &dst);
    SDL_UpdateWindowSurfaceRects(a->window, &dst, 1);
}

/* The window is called what the program the keyboard goes to asked for, or
 * by its own name when that program asked for nothing. This is done as
 * often as the window is drawn and not whenever a title arrives, so a
 * program that sets a title with every line it prints costs one request to
 * the display for each picture and not one for each line. */
static void show_title(App *a) {
    const Pane *p = app_pane(a);
    const char *title = p->term.title[0] ? p->term.title : WINDOW_NAME;
    if (strcmp(SDL_GetWindowTitle(a->window), title) != 0) {
        SDL_SetWindowTitle(a->window, title);
    }
}

/* A tab is called what the program in its focused pane called the window,
 * and until then by the command that pane runs. */
const char *app_tab_name(const App *a, int index) {
    const Tab *t = a->tabs[index];
    const Pane *p = t->panes[t->focus];
    return p->term.title[0] ? p->term.title : p->name;
}

static bool point_at_links(App *a);

static void draw(App *a) {
    Tab *t = a->tab;
    bool changed = false;
    int y0 = 0, y1 = 0;
    /* Other text can be under the pointer than when it last moved. This
     * also tells each view of its search box. */
    point_at_links(a);
    for (int j = 0; j < t->pane_count; j++) {
        Pane *p = t->panes[j];
        int from, to;
        p->view.focused = j == t->focus;
        /* A tab's question stands in its focused pane. */
        const char *texts[RENDER_NOTICE_TEXTS];
        for (int i = 0; i < RENDER_NOTICE_TEXTS; i++) {
            texts[i] = t->question[i];
        }
        render_view_notice(&p->view, texts, t->asking && p->view.focused ? RENDER_NOTICE_TEXTS : 0);
        if (render_draw(&a->renderer, &p->view, &p->term.screen, &from, &to)) {
            y0 = changed && y0 < from ? y0 : from;
            y1 = changed && y1 > to ? y1 : to;
            changed = true;
        }
    }
    const char *names[APP_MAX_TABS];
    for (int i = 0; i < a->tab_count; i++) {
        names[i] = app_tab_name(a, i);
    }
    bool bar_changed = render_tabs(&a->renderer, names, a->tab_count, app_front_tab(a));
    if (a->need_present) {
        present(a, 0, a->renderer.height);
    } else {
        if (changed) {
            present(a, y0, y1);
        }
        if (bar_changed) {
            present(a, 0, a->renderer.top < a->renderer.height ? a->renderer.top
                                                               : a->renderer.height);
        }
    }
    a->need_draw = false;
    a->need_present = false;
    a->last_present = SDL_GetTicks64();
}

/* ---- input ---- */

/* Moves the view back into the scrollback (lines > 0) or forward again. */
static void scroll_view(App *a, Pane *p, int lines) {
    if (screen_scroll_view(&p->term.screen, lines)) {
        a->need_draw = true;
    }
}

/* What is typed goes to the shell, and the view goes back to where the
 * shell writes: the line being typed on should be in sight. */
static void send_typed(App *a, Pane *p, const char *bytes, size_t len) {
    pty_write(&p->pty, bytes, len);
    a->blink_since = SDL_GetTicks64();
    if (screen_view_bottom(&p->term.screen)) {
        a->need_draw = true;
    }
}

/* A page is the window less one line, which stays in sight to read on
 * from. */
static int page_lines(const Pane *p) {
    return p->term.screen.rows > 1 ? p->term.screen.rows - 1 : 1;
}

/* Shift with Page Up or Page Down scrolls the view by a page; the shell
 * is not told. */
static bool scroll_key(App *a, Pane *p, SDL_Keycode sym, Uint16 mod) {
    if (!(mod & KMOD_SHIFT) || (mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) ||
        (sym != SDLK_PAGEUP && sym != SDLK_PAGEDOWN)) {
        return false;
    }
    scroll_view(a, p, sym == SDLK_PAGEUP ? page_lines(p) : -page_lines(p));
    return true;
}

/* ---- the scrollbar ---- */

/* The pixel columns a pane has in the window. */
static void pane_span(const App *a, const Pane *p, int *x0, int *x1) {
    render_view_span(&a->renderer, p->view.count, p->view.index, x0, x1);
}

static bool on_scrollbar(const App *a, const Pane *p, int x) {
    int x0, x1;
    pane_span(a, p, &x0, &x1);
    return x >= x1 - a->renderer.bar_w && x < x1;
}

/* The pointer is over the pane's grid or the border around it. */
static bool on_grid(const App *a, const Pane *p, int x, int y) {
    int x0, x1;
    pane_span(a, p, &x0, &x1);
    return x >= x0 && x < x1 - a->renderer.bar_w && y >= a->renderer.top;
}

/* The left button goes down on the scrollbar: on the thumb it takes hold
 * of it, above or below the thumb it scrolls a page that way. */
static void press_scrollbar(App *a, Pane *p, int y) {
    int thumb_y, thumb_h;
    render_scrollbar(&a->renderer, &p->term.screen, &thumb_y, &thumb_h);
    if (y < thumb_y) {
        scroll_view(a, p, page_lines(p));
    } else if (y >= thumb_y + thumb_h) {
        scroll_view(a, p, -page_lines(p));
    } else {
        a->bar_drag = true;
        a->bar_grab = y - thumb_y;
    }
}

/* The thumb follows the pointer, and the view follows the thumb. */
static void drag_scrollbar(App *a, Pane *p, int y) {
    const Screen *s = &p->term.screen;
    scroll_view(a, p, render_scrollbar_view(&a->renderer, s, y - a->bar_grab) - s->view_up);
}

/* ---- the search box ---- */

/* A key for the search box of a pane, which has the keyboard while it is
 * open: nothing typed reaches the shell. Enter goes to the next hit
 * further up and Shift+Enter to the next one down, as do Up and Down;
 * Backspace takes the last character off; Escape closes the box. Every
 * other key that is not text does nothing. */
static void search_key(App *a, Pane *p, SDL_Keycode sym, Uint16 mod) {
    Screen *s = &p->term.screen;
    switch (sym) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        search_step(&p->search, s, !(mod & KMOD_SHIFT));
        break;
    case SDLK_UP:
    case SDLK_DOWN:
        search_step(&p->search, s, sym == SDLK_UP);
        break;
    case SDLK_BACKSPACE:
        search_erase(&p->search, s);
        break;
    case SDLK_ESCAPE:
        search_close(&p->search);
        a->blink_since = SDL_GetTicks64();
        break;
    default:
        return;
    }
    a->need_draw = true;
}

/* Text for the search box: typed, or pasted, of which the first line
 * counts. */
static void search_text(App *a, Pane *p, const char *text) {
    char *line = xstrdup(text);
    line[strcspn(line, "\r\n")] = '\0';
    search_type(&p->search, &p->term.screen, line);
    free(line);
    a->need_draw = true;
}

/* ---- the mouse: selecting, copying, pasting ---- */

/* Where in a pane's text the pointer is, from its place in the window.
 * Outside the pane's grid it counts as on the nearest cell of it. */
static SelectPoint point_at(const App *a, const Pane *p, int x, int y) {
    const Renderer *r = &a->renderer;
    const Screen *s = &p->term.screen;
    int x0, x1;
    pane_span(a, p, &x0, &x1);
    int px = x > x0 + r->pad ? x - x0 - r->pad : 0;
    int py = y > r->top + r->pad ? y - r->top - r->pad : 0;
    int row = py / r->cell_h < s->rows ? py / r->cell_h : s->rows - 1;
    int cell = px / r->cell_w < s->cols ? px / r->cell_w : s->cols - 1;
    int edge = (px + r->cell_w / 2) / r->cell_w;
    return (SelectPoint){screen_view_top(s) + row, cell, edge < s->cols ? edge : s->cols};
}

/* The selection follows the pointer while the left button is down. */
static void drag_selection(App *a, Pane *p) {
    if (p->selector.active) {
        select_move(&p->selector, &p->term.screen, point_at(a, p, a->mouse_x, a->mouse_y));
        a->need_draw = true;
    }
}

/* As in xterm, selecting and copying are two things. What is selected when
 * the button comes up goes to the primary selection, which the middle
 * button pastes; the clipboard is left alone until Ctrl+Shift+C puts the
 * selection there. With nothing selected neither is changed. */
static void copy_selection(const Pane *p, bool to_clipboard) {
    char *text = select_text(&p->term.screen);
    if (text) {
        if (to_clipboard) {
            SDL_SetClipboardText(text);
        } else {
            SDL_SetPrimarySelectionText(text);
        }
        free(text);
    }
}

/* Sends the text of the clipboard or of the primary selection to the
 * shell as if typed, marked as pasted if the program asked for that. */
static void paste(App *a, Pane *p, bool primary) {
    char *text = primary ? SDL_GetPrimarySelectionText() : SDL_GetClipboardText();
    if (text && *text && !primary && p->search.open) {
        search_text(a, p, text); /* the keys that paste are typing, and the box has that */
    } else if (text && *text) {
        size_t len;
        char *bytes = input_paste(text, p->term.bracketed_paste, &len);
        send_typed(a, p, bytes, len);
        free(bytes);
    }
    SDL_free(text);
}

/* ---- the mouse for a program that asked for it ---- */

/* The mouse belongs to the program when it has asked for it, with two
 * exceptions that keep the terminal's own use of it within reach. Shift
 * held makes the mouse select, paste and scroll as if nothing had been
 * asked, as in xterm. And a view that is scrolled back shows lines the
 * program is not drawing on, so there the mouse is the terminal's too. */
static bool program_has_mouse(const App *a, const Pane *p) {
    bool shift = a->shift_down || (SDL_GetModState() & KMOD_SHIFT);
    return p->term.mouse_mode != MOUSE_OFF && !shift && p->term.screen.view_up == 0;
}

/* The number a button is reported by, or -1 for one that is not. */
static int report_number(Uint8 sdl_button) {
    switch (sdl_button) {
    case SDL_BUTTON_LEFT:   return MOUSE_LEFT;
    case SDL_BUTTON_MIDDLE: return MOUSE_MIDDLE;
    case SDL_BUTTON_RIGHT:  return MOUSE_RIGHT;
    default:                return -1;
    }
}

/* Tells the program what the mouse did, at the cell under the pointer. A
 * movement is only told when it has reached another cell. */
static void tell_mouse(App *a, Pane *p, MouseEvent what, int button) {
    SelectPoint at = point_at(a, p, a->mouse_x, a->mouse_y);
    int row = (int)(at.line - screen_view_top(&p->term.screen));
    if (what == MOUSE_MOTION && at.cell == p->told_col && row == p->told_row) {
        return;
    }
    p->told_col = at.cell;
    p->told_row = row;
    char bytes[INPUT_MOUSE_MAX];
    Uint16 mod = (Uint16)(SDL_GetModState() & ~KMOD_SHIFT);
    size_t n = input_mouse(what, button, mod, at.cell, row, p->term.mouse_sgr, bytes);
    if (n > 0) {
        pty_write(&p->pty, bytes, n);
    }
}

/* The pointer has moved with the mouse in the program's hands: it is told
 * while one of its buttons is down if it asked for drags, and always if
 * it asked for every movement and the pointer is over its pane. */
static void tell_motion(App *a, Pane *p) {
    if (p->told_buttons && p->term.mouse_mode >= MOUSE_DRAGS) {
        int button = p->told_buttons & 1u << MOUSE_LEFT     ? MOUSE_LEFT
                     : p->told_buttons & 1u << MOUSE_MIDDLE ? MOUSE_MIDDLE
                                                            : MOUSE_RIGHT;
        tell_mouse(a, p, MOUSE_MOTION, button);
    } else if (!p->told_buttons && p->term.mouse_mode == MOUSE_MOVES &&
               program_has_mouse(a, p) && on_grid(a, p, a->mouse_x, a->mouse_y)) {
        tell_mouse(a, p, MOUSE_MOTION, MOUSE_NO_BUTTON);
    }
}

/* On the alternate screen there are no kept lines for the wheel to move
 * the view through, and a pager that has not asked for the mouse would
 * get nothing from it. So there each notch is sent as Up or Down keys, as
 * many as the lines a notch moves the view elsewhere, in the form the
 * program asked the arrow keys to have. Shift keeps the wheel for the
 * view, as it does when a program has the mouse. */
static bool wheel_is_arrows(const App *a, const Pane *p) {
    bool shift = a->shift_down || (SDL_GetModState() & KMOD_SHIFT);
    return p->term.alt && p->term.alt_scroll && p->term.mouse_mode == MOUSE_OFF && !shift;
}

static void send_wheel_arrows(App *a, Pane *p, int notches) {
    char bytes[INPUT_MAX];
    size_t n = input_key(notches > 0 ? SDLK_UP : SDLK_DOWN, KMOD_NONE, p->term.app_cursor_keys,
                         bytes);
    for (int i = (notches < 0 ? -notches : notches) * WHEEL_LINES; i > 0; i--) {
        send_typed(a, p, bytes, n);
    }
}

/* ---- the web address under the pointer ---- */

/* The mouse is in the middle of something in the focused pane: a button
 * is down that is selecting, holds the scrollbar's thumb or was reported
 * to the program. */
static bool mouse_busy(const App *a) {
    const Pane *p = app_pane(a);
    return p->selector.active || p->told_buttons || a->bar_drag;
}

/* The cell of a pane's grid that a place in the window is on. False when
 * it is on none: on the border around the grid, the scrollbar, the tab
 * bar or another pane. */
static bool cell_at(const App *a, const Pane *p, int x, int y, int *col, int *row) {
    const Renderer *r = &a->renderer;
    const Screen *s = &p->term.screen;
    int x0, x1;
    pane_span(a, p, &x0, &x1);
    int left = x0 + r->pad, top = r->top + r->pad;
    if (x < left || x >= x1 - r->bar_w || y < top || y >= r->height) {
        return false;
    }
    *col = (x - left) / r->cell_w;
    *row = (y - top) / r->cell_h;
    return *col < s->cols && *row < s->rows;
}

/* The web address in a pane's text that the pointer is over, if it is
 * over one and the mouse is free to point at it: it is doing nothing
 * else, the program in the pane has not asked for it (see
 * program_has_mouse: Shift, or a view that is scrolled back, keeps it for
 * the terminal), and neither a search box nor a notice lies over the
 * cell. */
static bool link_at(const App *a, const Pane *p, Pos *start, Pos *end) {
    const Screen *s = &p->term.screen;
    int col, row;
    return a->mouse_in && !mouse_busy(a) && !program_has_mouse(a, p) &&
           cell_at(a, p, a->mouse_x, a->mouse_y, &col, &row) &&
           !render_search_covers(&p->view, s, col, row) &&
           !render_notice_covers(&p->view, s, col, row) &&
           url_at(s, screen_view_top(s) + row, col, start, end);
}

/* Finds anew which address the pointer is over, in every pane of the tab
 * in front, and has it drawn underlined. This is asked after every event
 * and before every picture and not only when the pointer moves: the text
 * under a pointer that is still changes with output and with the view,
 * and whose the mouse is with a key. Returns true if the answer is
 * another than last time. */
static bool point_at_links(App *a) {
    bool changed = false;
    for (int j = 0; j < a->tab->pane_count; j++) {
        Pane *p = a->tab->panes[j];
        Pos start, end;
        /* The box as it is now is what can be in the pointer's way. */
        render_view_search(&p->view, p->search.open ? p->search.text : NULL, p->search.len,
                           p->search.len > 0 && !p->search.found);
        bool link = link_at(a, p, &start, &end);
        if (render_view_link(&p->view, link ? &start : NULL, link ? &end : NULL)) {
            changed = true;
        }
    }
    return changed;
}

/* ---- panes and tabs ---- */

/* The terminal's answer to a question from the program in a pane. */
static void reply_to_shell(void *ctx, const char *data, size_t len) {
    Pane *p = ctx;
    pty_write(&p->pty, data, len);
}

/* Starts argv on a terminal of the given size, for a pane. The pane is not
 * in the window yet and nothing watches its shell. Returns NULL with the
 * reason in error. */
static Pane *pane_new(App *a, char **argv, int cols, int rows, char *error, size_t error_cap) {
    Pane *p = xmalloc(sizeof *p);
    memset(p, 0, sizeof *p);
    p->app = a;
    p->id = a->next_pane_id++;
    p->waker_stop[0] = p->waker_stop[1] = -1;
    p->told_col = p->told_row = -1;
    render_view_init(&p->view);
    if (!pty_spawn(&p->pty, argv, TERM_NAME, cols, rows, cols * a->renderer.cell_w,
                   rows * a->renderer.cell_h, error, error_cap)) {
        free(p);
        return NULL;
    }
    const char *slash = strrchr(argv[0], '/');
    p->name = xstrdup(slash ? slash + 1 : argv[0]);
    term_init(&p->term, cols, rows);
    p->term.reply = reply_to_shell;
    p->term.reply_ctx = p;
    p->term.default_fg = RENDER_DEFAULT_FG;
    p->term.default_bg = RENDER_DEFAULT_BG;
    return p;
}

/* Hangs up on the pane's shell and lets go of all the pane has. */
static void pane_free(Pane *p) {
    stop_waker(p);
    pty_close(&p->pty);
    term_free(&p->term);
    free(p->name);
    free(p);
}

/* The user's shell in a new pane of the given size, with its watcher
 * running. Returns NULL with the reason in error. */
static Pane *start_shell(App *a, int cols, int rows, char *error, size_t error_cap) {
    Pane *p = pane_new(a, a->shell, cols, rows, error, error_cap);
    if (p && !start_waker(p)) {
        snprintf(error, error_cap, "cannot start the shell watcher: %s", SDL_GetError());
        pane_free(p);
        p = NULL;
    }
    return p;
}

static Tab *tab_new(Pane *first) {
    Tab *t = xmalloc(sizeof *t);
    memset(t, 0, sizeof *t);
    t->panes[0] = first;
    t->pane_count = 1;
    return t;
}

static void tab_free(Tab *t) {
    for (int j = 0; j < t->pane_count; j++) {
        pane_free(t->panes[j]);
    }
    free(t);
}

/* Every pane of every tab, for what is done to all of them. Returns how
 * many there are. */
static int all_panes(const App *a, Pane *panes[APP_MAX_TABS * TAB_MAX_PANES]) {
    int n = 0;
    for (int i = 0; i < a->tab_count; i++) {
        for (int j = 0; j < a->tabs[i]->pane_count; j++) {
            panes[n++] = a->tabs[i]->panes[j];
        }
    }
    return n;
}

/* The tab bar is there while there is more than one tab. It takes the top
 * row of cells: the window keeps its size, and every pane has a row less
 * for as long as the bar is shown. Below it the panes of a tab share the
 * width. */
static void layout(App *a) {
    render_set_tab_bar(&a->renderer, a->tab_count > 1);
    fit_to_window(a);
}

/* What the mouse was doing in a pane ends where it is, because the pane
 * is no longer the one the mouse is for: a selection stays as far as it
 * had got, and a program that was told of a button going down is told
 * that it came up. */
static void let_go_of_mouse(App *a, Pane *p) {
    select_release(&p->selector);
    for (int button = MOUSE_LEFT; button <= MOUSE_RIGHT; button++) {
        if ((p->told_buttons & 1u << button) && p->term.mouse_mode != MOUSE_OFF) {
            tell_mouse(a, p, MOUSE_RELEASE, button);
        }
    }
    p->told_buttons = 0;
    a->bar_drag = false;
}

/* Brings a tab to the front. */
static void show_tab(App *a, int index) {
    if (a->tabs[index] == a->tab) {
        return;
    }
    let_go_of_mouse(a, app_pane(a));
    a->tab->asking = false; /* a question is not kept for a tab that is left */
    a->tab = a->tabs[index];
    render_invalidate(&a->renderer);
    a->need_draw = true;
    a->blink_since = SDL_GetTicks64();
}

/* Gives a pane of the tab in front the focus. */
static void focus_pane(App *a, int index) {
    if (index == a->tab->focus) {
        return;
    }
    let_go_of_mouse(a, app_pane(a));
    a->tab->focus = index;
    a->need_draw = true;
    a->blink_since = SDL_GetTicks64();
}

/* The user's shell in a new tab, which goes to the end of the bar and
 * comes to the front. When the shell cannot be started the window stays
 * as it is and the reason goes to standard error. */
static void open_tab(App *a) {
    if (a->tab_count == APP_MAX_TABS) {
        return;
    }
    /* The bar comes first, so that the new shell starts at the size it
     * is going to have. */
    if (render_set_tab_bar(&a->renderer, true)) {
        fit_to_window(a);
    }
    char error[512];
    int cols, rows;
    pane_grid(a, 0, 1, &cols, &rows);
    Pane *p = start_shell(a, cols, rows, error, sizeof error);
    if (!p) {
        fprintf(stderr, "miniterm: cannot open a new tab: %s\n", error);
        layout(a);
        return;
    }
    a->tabs[a->tab_count++] = tab_new(p);
    show_tab(a, a->tab_count - 1);
}

/* Splits the tab in front: the user's shell in a new pane to the right of
 * the focused one, which gets the focus. The panes share the width
 * equally. A tab that has all the panes it can have stays as it is; and
 * when the shell cannot be started, so does the window, and the reason
 * goes to standard error. */
static void split_tab(App *a) {
    Tab *t = a->tab;
    if (t->pane_count == TAB_MAX_PANES) {
        return;
    }
    /* The panes that are there move over first, so that the new shell
     * starts at the size it is going to have. */
    int at = t->focus + 1;
    int count = t->pane_count + 1;
    for (int j = 0; j < t->pane_count; j++) {
        place_pane(a, t->panes[j], j < at ? j : j + 1, count);
    }
    char error[512];
    int cols, rows;
    pane_grid(a, at, count, &cols, &rows);
    Pane *p = start_shell(a, cols, rows, error, sizeof error);
    if (!p) {
        fprintf(stderr, "miniterm: cannot split the tab: %s\n", error);
        layout(a);
        return;
    }
    memmove(&t->panes[at + 1], &t->panes[at], (size_t)(t->pane_count - at) * sizeof t->panes[0]);
    t->panes[at] = p;
    t->pane_count = count;
    render_view_place(&p->view, at, count);
    focus_pane(a, at);
    a->need_draw = true;
}

/* Takes a tab out of the window. If it was in front, the tab to its
 * right comes to the front, or the one to its left when it was the last.
 * Not for the only tab. */
static void close_tab(App *a, int index) {
    Tab *t = a->tabs[index];
    memmove(&a->tabs[index], &a->tabs[index + 1],
            (size_t)(a->tab_count - index - 1) * sizeof a->tabs[0]);
    a->tab_count--;
    if (t == a->tab) {
        a->tab = a->tabs[index < a->tab_count ? index : a->tab_count - 1];
        a->bar_drag = false;
        render_invalidate(&a->renderer);
        a->blink_since = SDL_GetTicks64();
    }
    tab_free(t);
    /* Hanging up reads the word that some child has exited, which may
     * have been about another pane's. */
    a->check_exit = true;
    layout(a);
}

/* Takes a pane out of its tab, and the tab out of the window if that was
 * its only pane. The panes that stay share the width anew. If the pane
 * was focused, the pane to its right is now, or the one to its left when
 * it was the last. Not for the only pane of the only tab. */
static void close_pane(App *a, int tab_index, int index) {
    Tab *t = a->tabs[tab_index];
    if (t->pane_count == 1) {
        close_tab(a, tab_index);
        return;
    }
    Pane *p = t->panes[index];
    if (t == a->tab && index == t->focus) {
        a->bar_drag = false;
        a->blink_since = SDL_GetTicks64();
    }
    memmove(&t->panes[index], &t->panes[index + 1],
            (size_t)(t->pane_count - index - 1) * sizeof t->panes[0]);
    t->pane_count--;
    if (index < t->focus || t->focus == t->pane_count) {
        t->focus--;
    }
    pane_free(p);
    a->check_exit = true;
    layout(a);
}

/* The tab in front goes, with every pane in it and whatever runs there.
 * Its shells are hung up on, as they are when the window is closed, and
 * the only tab takes the window with it. */
static void close_front_tab(App *a) {
    if (a->tab_count == 1) {
        a->quit = true;
        return;
    }
    close_tab(a, app_front_tab(a));
}

/* True if a program of this name is one that path names: the kernel keeps
 * the first 15 characters of a name. */
static bool named_by(const char *name, const char *path) {
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    return *base && strncmp(name, base, PTY_NAME_MAX - 1) == 0 &&
           (strlen(name) == strlen(base) || strlen(name) == PTY_NAME_MAX - 1);
}

/* A shell by its name: the user's own, sh, and what /etc/shells lists. */
static bool is_shell(const App *a, const char *name) {
    if (named_by(name, a->shell[0]) || strcmp(name, "sh") == 0) {
        return true;
    }
    FILE *f = fopen("/etc/shells", "r");
    if (!f) {
        return false;
    }
    char line[256];
    bool found = false;
    while (!found && fgets(line, sizeof line, f)) {
        line[strcspn(line, "\n")] = '\0';
        found = line[0] == '/' && named_by(name, line);
    }
    fclose(f);
    return found;
}

/* What closing a tab would end besides shells: how many processes run in
 * its panes that are not the pane's own shell, with the name of one of
 * them, the focused pane's if it has one. A pane's own program counts
 * when it is no shell: `-e top`, or a shell that has made way for
 * another program with exec. */
static int tab_running(const App *a, const Tab *t, char name[PTY_NAME_MAX]) {
    int count = 0;
    name[0] = '\0';
    for (int k = 0; k < t->pane_count; k++) {
        const Pane *p = t->panes[(t->focus + k) % t->pane_count];
        char own[PTY_NAME_MAX], other[PTY_NAME_MAX];
        int others = pty_others(&p->pty, other);
        bool own_counts = pty_name(&p->pty, own) && !is_shell(a, own);
        if (count == 0 && (others > 0 || own_counts)) {
            memcpy(name, others > 0 ? other : own, PTY_NAME_MAX);
        }
        count += others + (own_counts ? 1 : 0);
    }
    return count;
}

/* Ctrl+Shift+W: closes the tab in front when nothing runs in it but
 * shells, and asks first when something does. */
static void ask_to_close_tab(App *a) {
    Tab *t = a->tab;
    char name[PTY_NAME_MAX];
    int count = tab_running(a, t, name);
    if (count == 0) {
        close_front_tab(a);
        return;
    }
    /* The name is the kernel's and can be anything; the notice is ASCII. */
    for (char *c = name; *c; c++) {
        if (*c < 0x20 || *c > 0x7e) {
            *c = '?';
        }
    }
    char running[48];
    if (count > 1) {
        snprintf(running, sizeof running, "%s and %d more are running.",
                 name[0] ? name : "A program", count - 1);
    } else {
        snprintf(running, sizeof running, "%s is running.", name[0] ? name : "A program");
    }
    const char *what = a->tab_count == 1 ? "window" : "tab";
    snprintf(t->question[0], sizeof t->question[0], "%s Close the %s? (y/n)", running, what);
    snprintf(t->question[1], sizeof t->question[1], "%s Close? (y/n)", running);
    snprintf(t->question[2], sizeof t->question[2], "Close the %s? (y/n)", what);
    snprintf(t->question[3], sizeof t->question[3], "Close? (y/n)");
    t->asking = true;
    a->need_draw = true;
}

/* An answer to the question the tab in front asks: yes closes it. */
static void answer(App *a, bool yes) {
    a->tab->asking = false;
    a->need_draw = true;
    a->blink_since = SDL_GetTicks64();
    if (yes) {
        close_front_tab(a);
    }
}

/* Ctrl+Tab and Ctrl+Shift+Tab bring the next and the previous tab to the
 * front, going round at the ends. */
static void step_tab(App *a, int by) {
    show_tab(a, (app_front_tab(a) + by + a->tab_count) % a->tab_count);
}

/* The pane the mouse wheel is for: the one under the pointer, focused or
 * not, unless the mouse is in the middle of something in the focused
 * one. */
static Pane *wheel_pane(const App *a) {
    if (mouse_busy(a)) {
        return app_pane(a);
    }
    return a->tab->panes[render_view_at(&a->renderer, a->tab->pane_count, a->mouse_x)];
}

static void take_event(App *a, const SDL_Event *e) {
    if (e->type == a->wake_event) {
        /* A pane that has been closed since is no longer there to find. */
        Pane *panes[APP_MAX_TABS * TAB_MAX_PANES];
        for (int i = all_panes(a, panes) - 1; i >= 0; i--) {
            if (panes[i]->id == e->user.code) {
                panes[i]->waker_waiting = true;
            }
        }
        a->check_exit = true;
        return;
    }
    Pane *p = app_pane(a);
    switch (e->type) {
    case SDL_QUIT:
        a->quit = true;
        break;
    case SDL_WINDOWEVENT:
        if (e->window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
            fit_to_window(a);
        } else if (e->window.event == SDL_WINDOWEVENT_EXPOSED) {
            a->need_draw = true;
            a->need_present = true;
        } else if (e->window.event == SDL_WINDOWEVENT_LEAVE) {
            a->mouse_in = false;
        }
        break;
    case SDL_MOUSEWHEEL: {
        /* Away from the hand is up, which is back in time. */
        int notches = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
        p = wheel_pane(a);
        if (program_has_mouse(a, p) && !p->selector.active) {
            for (int i = notches < 0 ? -notches : notches; i > 0; i--) {
                tell_mouse(a, p, MOUSE_PRESS, notches > 0 ? MOUSE_WHEEL_UP : MOUSE_WHEEL_DOWN);
            }
            break;
        }
        if (wheel_is_arrows(a, p) && !p->selector.active) {
            send_wheel_arrows(a, p, notches);
            break;
        }
        scroll_view(a, p, notches * WHEEL_LINES);
        drag_selection(a, p); /* other text is under the pointer now */
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        a->mouse_in = true;
        if (a->mouse_y < a->renderer.top) {
            /* The tab bar is the terminal's own, whatever a program asked. */
            if (e->button.button == SDL_BUTTON_LEFT) {
                show_tab(a, render_tab_at(&a->renderer, a->tab_count, a->mouse_x));
            }
            break;
        }
        /* A button that goes down on a pane gives it the focus, and then
         * does there what it does. */
        focus_pane(a, render_view_at(&a->renderer, a->tab->pane_count, a->mouse_x));
        p = app_pane(a);
        if (e->button.button == SDL_BUTTON_LEFT && on_scrollbar(a, p, a->mouse_x)) {
            press_scrollbar(a, p, a->mouse_y);
        } else if (program_has_mouse(a, p) && !p->selector.active &&
                   report_number(e->button.button) >= 0) {
            p->told_buttons |= 1u << report_number(e->button.button);
            tell_mouse(a, p, MOUSE_PRESS, report_number(e->button.button));
        } else if (e->button.button == SDL_BUTTON_LEFT) {
            SelectPoint at = point_at(a, p, a->mouse_x, a->mouse_y);
            if (a->shift_down || (SDL_GetModState() & KMOD_SHIFT)) {
                select_extend(&p->selector, &p->term.screen, at);
            } else {
                select_press(&p->selector, &p->term.screen, at, e->button.clicks);
            }
            a->need_draw = true;
        } else if (e->button.button == SDL_BUTTON_MIDDLE) {
            paste(a, p, true);
        }
        break;
    case SDL_MOUSEMOTION:
        a->mouse_x = e->motion.x;
        a->mouse_y = e->motion.y;
        a->mouse_in = true;
        if (a->bar_drag) {
            drag_scrollbar(a, p, a->mouse_y);
        } else if (p->selector.active) {
            drag_selection(a, p);
        } else {
            tell_motion(a, p);
        }
        break;
    case SDL_MOUSEBUTTONUP:
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        a->mouse_in = true;
        if (report_number(e->button.button) >= 0 &&
            (p->told_buttons & 1u << report_number(e->button.button))) {
            /* The program was told of the press, so the release is its
             * too, unless it has stopped asking meanwhile. */
            p->told_buttons &= ~(1u << report_number(e->button.button));
            if (p->term.mouse_mode != MOUSE_OFF) {
                tell_mouse(a, p, MOUSE_RELEASE, report_number(e->button.button));
            }
        } else if (e->button.button == SDL_BUTTON_LEFT && a->bar_drag) {
            drag_scrollbar(a, p, a->mouse_y);
            a->bar_drag = false;
        } else if (e->button.button == SDL_BUTTON_LEFT && p->selector.active) {
            drag_selection(a, p);
            select_release(&p->selector);
            copy_selection(p, false);
        }
        break;
    case SDL_KEYDOWN: {
        SDL_Keycode sym = e->key.keysym.sym;
        Uint16 mod = e->key.keysym.mod;
        bool shift = (mod & KMOD_SHIFT) && !(mod & (KMOD_ALT | KMOD_GUI));
        bool ctrl = (mod & KMOD_CTRL) != 0;
        if (sym == SDLK_LSHIFT || sym == SDLK_RSHIFT) {
            a->shift_down = true;
        }
        if (a->tab->asking) {
            /* The question has the keyboard: y closes the tab, n and
             * Escape keep it, and any other key is waited out. After a y
             * the pane p is gone. */
            bool letter = !(mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI));
            if (letter && sym == SDLK_y) {
                answer(a, true);
            } else if ((letter && sym == SDLK_n) || sym == SDLK_ESCAPE) {
                answer(a, false);
            }
            a->text_mod = KMOD_NONE;
            a->key_sent = true;
            break;
        }
        /* Keys that are for the terminal and are not sent to the shell:
         * Ctrl+Shift+C is not Ctrl+C. */
        bool copies = shift && ctrl && sym == SDLK_c;
        bool pastes = shift && ((ctrl && sym == SDLK_v) || (!ctrl && sym == SDLK_INSERT));
        bool opens = shift && ctrl && sym == SDLK_t;
        bool splits = shift && ctrl && sym == SDLK_e;
        bool finds = shift && ctrl && sym == SDLK_f;
        bool closes = shift && ctrl && sym == SDLK_w;
        /* Alt+Left and Alt+Right are the terminal's only in a tab that is
         * split; elsewhere they are the program's, as they always were. */
        bool crosses = (mod & KMOD_ALT) && !(mod & (KMOD_CTRL | KMOD_SHIFT | KMOD_GUI)) &&
                       (sym == SDLK_LEFT || sym == SDLK_RIGHT) && a->tab->pane_count > 1;
        /* Ctrl+Tab is the terminal's only while there is another tab to
         * go to; with one tab it is the Tab it always was. */
        bool steps = ctrl && sym == SDLK_TAB && !(mod & (KMOD_ALT | KMOD_GUI)) &&
                     a->tab_count > 1;
        if (copies || pastes || opens || splits || finds || closes || crosses || steps ||
            scroll_key(a, p, sym, mod)) {
            if (copies) {
                copy_selection(p, true);
            } else if (pastes) {
                paste(a, p, false); /* both paste the clipboard */
            } else if (opens) {
                open_tab(a);
            } else if (splits) {
                split_tab(a);
            } else if (finds && !p->search.open) {
                search_open(&p->search, &p->term.screen);
                a->need_draw = true;
            } else if (crosses) {
                /* To the pane on that side; at the end of the row, nowhere. */
                int to = a->tab->focus + (sym == SDLK_RIGHT ? 1 : -1);
                if (to >= 0 && to < a->tab->pane_count) {
                    focus_pane(a, to);
                }
            } else if (steps) {
                step_tab(a, mod & KMOD_SHIFT ? -1 : 1);
            } else if (closes && !e->key.repeat) {
                /* Once for each press: a key held down would go on to the
                 * tabs behind this one and to the window. After this the
                 * pane p may be gone. */
                ask_to_close_tab(a);
            }
            a->text_mod = KMOD_NONE;
            a->key_sent = true;
            break;
        }
        char bytes[INPUT_MAX];
        size_t n = input_key(sym, mod, p->term.app_cursor_keys, bytes);
        if (p->search.open) {
            /* The box has the keyboard. A key that would have sent the
             * shell something is not text, and brings none. */
            search_key(a, p, sym, mod);
            a->text_mod = KMOD_NONE;
            a->key_sent = n > 0;
            break;
        }
        if (n > 0) {
            send_typed(a, p, bytes, n);
            a->text_mod = KMOD_NONE;
        } else {
            a->text_mod = mod;
        }
        a->key_sent = n > 0;
        break;
    }
    case SDL_KEYUP:
        if (e->key.keysym.sym == SDLK_LSHIFT || e->key.keysym.sym == SDLK_RSHIFT) {
            a->shift_down = false;
        }
        a->key_sent = false;
        break;
    case SDL_TEXTINPUT:
        /* Some key presses that were sent as a control character come with
         * text as well: Ctrl+? brings "?". One meaning per key press. */
        if (a->key_sent) {
            a->key_sent = false;
            break;
        }
        if (a->tab->asking) {
            /* Text that came without a key press of its own. */
            if (strcmp(e->text.text, "y") == 0 || strcmp(e->text.text, "Y") == 0) {
                answer(a, true);
            } else if (strcmp(e->text.text, "n") == 0 || strcmp(e->text.text, "N") == 0) {
                answer(a, false);
            }
            break;
        }
        if (p->search.open) {
            search_text(a, p, e->text.text);
            break;
        }
        if (a->text_mod & INPUT_META) {
            send_typed(a, p, "\x1b", 1); /* Alt+x is sent as ESC x */
        }
        send_typed(a, p, e->text.text, strlen(e->text.text));
        a->text_mod = KMOD_NONE;
        break;
    default:
        break;
    }
}

static void handle_event(App *a, const SDL_Event *e) {
    take_event(a, e);
    if (e->type != a->wake_event && point_at_links(a)) {
        a->need_draw = true;
    }
}

void app_inject_text(App *a, const char *utf8) {
    size_t len = strlen(utf8);
    while (len > 0) {
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_TEXTINPUT;
        e.text.windowID = SDL_GetWindowID(a->window);
        size_t n = len < sizeof e.text.text - 1 ? len : sizeof e.text.text - 1;
        while (n > 1 && n < len && ((unsigned char)utf8[n] & 0xC0) == 0x80) {
            n--; /* do not cut a character in half */
        }
        memcpy(e.text.text, utf8, n);
        SDL_PushEvent(&e);
        utf8 += n;
        len -= n;
    }
}

/* The character a key of the keypad types, as the keyboard reports it
 * beside the key press: its digit or point with Num Lock on and Shift up,
 * and / * - + always. 0 for none. */
static char keypad_text(SDL_Keycode sym, Uint16 mod) {
    bool digits = (mod & KMOD_NUM) && !(mod & KMOD_SHIFT);
    switch (sym) {
    case SDLK_KP_DIVIDE:   return '/';
    case SDLK_KP_MULTIPLY: return '*';
    case SDLK_KP_MINUS:    return '-';
    case SDLK_KP_PLUS:     return '+';
    case SDLK_KP_0:        return digits ? '0' : 0;
    case SDLK_KP_PERIOD:   return digits ? '.' : 0;
    default:
        if (sym >= SDLK_KP_1 && sym <= SDLK_KP_9) {
            return digits ? (char)('1' + (sym - SDLK_KP_1)) : 0;
        }
        return 0;
    }
}

void app_inject_key(App *a, SDL_Keycode sym, Uint16 mod) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_KEYDOWN;
    e.key.windowID = SDL_GetWindowID(a->window);
    e.key.state = SDL_PRESSED;
    e.key.keysym.sym = sym;
    e.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
    e.key.keysym.mod = mod;
    SDL_PushEvent(&e);

    /* A real keyboard also reports the character a key types, unless Ctrl
     * turned it into a control character. */
    if (sym >= 0x20 && sym < 0x7F && !(mod & KMOD_CTRL)) {
        char text[2] = {(char)sym, '\0'};
        if ((mod & KMOD_SHIFT) && sym >= 'a' && sym <= 'z') {
            text[0] = (char)(sym - 'a' + 'A');
        }
        app_inject_text(a, text);
    } else if (keypad_text(sym, mod) && !(mod & KMOD_CTRL)) {
        char text[2] = {keypad_text(sym, mod), '\0'};
        app_inject_text(a, text);
    }

    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
}

void app_inject_wheel(App *a, int notches) {
    /* The wheel is for the pane under the pointer, and a script means the
     * one it is looking at. */
    int x0, x1;
    pane_span(a, app_pane(a), &x0, &x1);
    if (a->mouse_x < x0 || a->mouse_x >= x1) {
        app_inject_mouse(a, 0, 0, CELL_MIDDLE, 0, false, 0);
    }
    for (int i = notches < 0 ? -notches : notches; i > 0; i--) {
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_MOUSEWHEEL;
        e.wheel.windowID = SDL_GetWindowID(a->window);
        e.wheel.y = notches < 0 ? -1 : 1;
        e.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        SDL_PushEvent(&e);
    }
}

/* A place in a cell of the focused pane, in window pixels. */
static void cell_pixels(const App *a, int col, int row, CellSide side, int *x, int *y) {
    const Renderer *r = &a->renderer;
    int within = side == CELL_LEFT ? 0 : side == CELL_RIGHT ? r->cell_w - 1 : r->cell_w / 2;
    int x0, x1;
    pane_span(a, app_pane(a), &x0, &x1);
    *x = x0 + r->pad + col * r->cell_w + within;
    *y = r->top + r->pad + row * r->cell_h + r->cell_h / 2;
}

/* A button goes down or comes up, or with button 0 the pointer only
 * moves, at a place given in window pixels. */
static void push_mouse(App *a, int x, int y, int button, bool down, int clicks) {
    SDL_Event e;
    SDL_zero(e);
    if (button == 0) {
        e.type = SDL_MOUSEMOTION;
        e.motion.windowID = SDL_GetWindowID(a->window);
        e.motion.x = x;
        e.motion.y = y;
    } else {
        e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.windowID = SDL_GetWindowID(a->window);
        e.button.button = (Uint8)button;
        e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.button.clicks = (Uint8)clicks;
        e.button.x = x;
        e.button.y = y;
    }
    SDL_PushEvent(&e);
}

void app_inject_mouse(App *a, int col, int row, CellSide side, int button, bool down, int clicks) {
    int x, y;
    cell_pixels(a, col, row, side, &x, &y);
    push_mouse(a, x, y, button, down, clicks);
}

void app_inject_release(App *a, int button) {
    push_mouse(a, a->mouse_x, a->mouse_y, button, false, 1);
}

void app_inject_leave(App *a) {
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_WINDOWEVENT;
    e.window.windowID = SDL_GetWindowID(a->window);
    e.window.event = SDL_WINDOWEVENT_LEAVE;
    SDL_PushEvent(&e);
}

void app_inject_shift(App *a, bool down) {
    SDL_Event e;
    SDL_zero(e);
    e.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    e.key.windowID = SDL_GetWindowID(a->window);
    e.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    e.key.keysym.sym = SDLK_LSHIFT;
    e.key.keysym.scancode = SDL_SCANCODE_LSHIFT;
    e.key.keysym.mod = down ? KMOD_LSHIFT : KMOD_NONE;
    SDL_PushEvent(&e);
}

void app_inject_shift_click(App *a, int col, int row) {
    const Screen *s = &app_pane(a)->term.screen;
    int64_t line = screen_view_top(s) + row;
    bool backwards = s->selected && (line < s->sel_start.line ||
                                     (line == s->sel_start.line && col < s->sel_start.col));
    app_inject_shift(a, true);
    app_inject_mouse(a, col, row, backwards ? CELL_LEFT : CELL_RIGHT, SDL_BUTTON_LEFT, true, 1);
    app_inject_mouse(a, col, row, backwards ? CELL_LEFT : CELL_RIGHT, SDL_BUTTON_LEFT, false, 1);
    app_inject_shift(a, false);
}

void app_set_clipboard(App *a, const char *text) {
    (void)a;
    SDL_SetClipboardText(text);
}

int app_front_tab(const App *a) {
    for (int i = 0; i < a->tab_count; i++) {
        if (a->tabs[i] == a->tab) {
            return i;
        }
    }
    return 0;
}

void app_inject_tab_click(App *a, int index) {
    int x0, x1;
    render_tab_span(&a->renderer, a->tab_count, index, &x0, &x1);
    push_mouse(a, (x0 + x1) / 2, a->renderer.top / 2, SDL_BUTTON_LEFT, true, 1);
    push_mouse(a, (x0 + x1) / 2, a->renderer.top / 2, SDL_BUTTON_LEFT, false, 1);
}

void app_inject_pane_click(App *a, int index) {
    int x0, x1;
    render_view_span(&a->renderer, a->tab->pane_count, index, &x0, &x1);
    int y = (a->renderer.top + a->renderer.height) / 2;
    push_mouse(a, (x0 + x1) / 2, y, SDL_BUTTON_LEFT, true, 1);
    push_mouse(a, (x0 + x1) / 2, y, SDL_BUTTON_LEFT, false, 1);
}

void app_inject_scrollbar(App *a, int row, bool drag) {
    int x, y, thumb_y, thumb_h, x0, x1;
    cell_pixels(a, 0, row, CELL_MIDDLE, &x, &y);
    pane_span(a, app_pane(a), &x0, &x1);
    x = x1 - a->renderer.bar_w / 2;
    if (drag) {
        render_scrollbar(&a->renderer, &app_pane(a)->term.screen, &thumb_y, &thumb_h);
        push_mouse(a, x, thumb_y + thumb_h / 2, SDL_BUTTON_LEFT, true, 1);
        push_mouse(a, x, y, 0, false, 0);
    } else {
        push_mouse(a, x, y, SDL_BUTTON_LEFT, true, 1);
    }
    push_mouse(a, x, y, SDL_BUTTON_LEFT, false, 1);
}

void app_request_grid(App *a, int cols, int rows) {
    int w, h;
    render_pixels_for_grid(&a->renderer, cols, rows, &w, &h);
    SDL_SetWindowSize(a->window, w * a->tab->pane_count, h);
}

bool app_save_text(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_text(&app_pane(a)->term.screen, f);
    return fclose(f) == 0;
}

bool app_save_scrollback(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    Pane *p = app_pane(a);
    screen_write_scrollback(p->term.alt ? &p->term.other : &p->term.screen, f);
    return fclose(f) == 0;
}

bool app_save_cells(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_cells(&app_pane(a)->term.screen, f);
    return fclose(f) == 0;
}

static bool save_string(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    fputs(text, f);
    return fclose(f) == 0;
}

bool app_save_selection(App *a, const char *path) {
    char *text = select_text(&app_pane(a)->term.screen);
    bool ok = save_string(path, text ? text : "");
    free(text);
    return ok;
}

const char *app_question(const App *a) {
    return a->tab->asking ? a->tab->question[0] : NULL;
}

char *app_link(App *a) {
    const Pane *p = app_pane(a);
    const RenderLink *link = &p->view.link_drawn;
    return link->shown ? url_text(&p->term.screen, link->start, link->end) : NULL;
}

bool app_save_clipboard(App *a, const char *path, bool primary) {
    (void)a;
    char *text = primary ? SDL_GetPrimarySelectionText() : SDL_GetClipboardText();
    bool ok = save_string(path, text ? text : "");
    SDL_free(text);
    return ok;
}

const char *app_window_title(App *a) {
    return SDL_GetWindowTitle(a->window);
}

bool app_save_title(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    fprintf(f, "%s\n", app_window_title(a));
    return fclose(f) == 0;
}

bool app_save_png(App *a, const char *path) {
    draw(a); /* the picture is the frame the window shows */
    return png_write(path, a->renderer.pixels, a->renderer.width, a->renderer.height);
}

/* ---- shell output ---- */

static void read_pane(App *a, Pane *p) {
    /* The first time round after its shell has exited: nothing more will
     * come, so all that is left is read. */
    bool exited = p->pty.exited && !p->shell_gone;
    if (!p->waker_waiting && !exited) {
        return;
    }

    bool drained = !SDL_AtomicGet(&p->pty_open);
    size_t budget = exited ? (size_t)-1 : READ_BUDGET;
    uint8_t buf[16384];
    while (!drained && budget > 0) {
        long n = pty_read(&p->pty, buf, sizeof buf);
        if (n > 0) {
            bool alt = p->term.alt;
            if (p->recorded) {
                session_write_output(&a->record, record_ms(a), buf, (size_t)n);
            }
            term_feed(&p->term, buf, (size_t)n);
            if (p->term.alt != alt) {
                /* The text a drag began on is no longer under the
                 * pointer: the button is as good as up. And a search
                 * has another screen to look through. */
                select_release(&p->selector);
                if (p->search.open) {
                    search_again(&p->search, &p->term.screen);
                }
            }
            /* Output of a pane that is not in front can still change the
             * window: the name on its tab. */
            a->need_draw = true;
            p->last_output = SDL_GetTicks64();
            if (p == app_pane(a)) {
                a->blink_since = p->last_output;
            }
            budget -= (size_t)n < budget ? (size_t)n : budget;
            continue;
        }
        if (n < 0) {
            SDL_AtomicSet(&p->pty_open, 0);
            p->shell_gone = true;
        }
        drained = true;
    }
    if (exited) {
        p->shell_gone = true;
    }
    if (drained && p->waker_waiting) {
        p->waker_waiting = false;
        SDL_SemPost(p->waker_resume);
    }
}

static void read_shells(App *a) {
    Pane *panes[APP_MAX_TABS * TAB_MAX_PANES];
    int count = all_panes(a, panes);
    /* The word that a child has exited is one for all panes, and whoever
     * reads it takes it away, so every shell is looked at. */
    if (a->check_exit) {
        a->check_exit = false;
        for (int i = 0; i < count; i++) {
            pty_check_exit(&panes[i]->pty);
        }
    }
    for (int i = 0; i < count; i++) {
        read_pane(a, panes[i]);
    }
    /* A pane goes when its shell does, and a tab with its last pane. The
     * last pane of all stays, for a script to look at; without a script
     * the window closes with it. */
    for (int i = a->tab_count - 1; i >= 0; i--) {
        Tab *t = a->tabs[i];
        for (int j = t->pane_count - 1; j >= 0; j--) {
            if (!t->panes[j]->shell_gone || (a->tab_count == 1 && t->pane_count == 1)) {
                continue;
            }
            bool tab_goes = t->pane_count == 1;
            close_pane(a, i, j);
            if (tab_goes) {
                break;
            }
        }
    }
    a->shell_gone = a->tab_count == 1 && a->tab->pane_count == 1 && app_pane(a)->shell_gone;
}

/* ---- the event loop ---- */

static void sooner(int *timeout, Uint64 ms) {
    if (*timeout < 0 || ms < (Uint64)*timeout) {
        *timeout = (int)ms;
    }
}

/* A program has asked for a cursor that blinks, and the cursor is in the
 * window to do it. Only then does the loop wake by itself, twice for each
 * blink. */
static bool cursor_blinking(const App *a) {
    int x, y;
    const Screen *s = &app_pane(a)->term.screen;
    return s->cursor_blinks && !app_pane(a)->search.open && !a->tab->asking &&
           screen_view_cursor(s, &x, &y);
}

static int run_loop(App *a) {
    int script_wait = 0;
    int exit_code = 0;
    bool script_ended = false;

    while (!a->quit) {
        Uint64 now = SDL_GetTicks64();
        int timeout = -1; /* sleep until something happens */
        if (a->check_exit) {
            sooner(&timeout, 0);
        }
        Pane *panes[APP_MAX_TABS * TAB_MAX_PANES];
        for (int i = all_panes(a, panes) - 1; i >= 0; i--) {
            const Pane *t = panes[i];
            if (t->waker_waiting) {
                sooner(&timeout, 0); /* more shell output is waiting to be read */
            }
            if (t->pty.pending_len > 0) {
                sooner(&timeout, RETRY_WRITE_MS);
            }
            if (parser_in_string(&t->term.parser)) {
                Uint64 due = t->last_output + STRING_IDLE_MS;
                sooner(&timeout, due > now ? due - now : 0);
            }
        }
        if (a->need_draw) {
            Uint64 due = a->last_present + FRAME_MS;
            sooner(&timeout, due > now ? due - now : 0);
        }
        if (a->script) {
            sooner(&timeout, (Uint64)script_wait);
        }
        if (cursor_blinking(a)) {
            sooner(&timeout, (Uint64)render_blink_wait(now - a->blink_since));
        }

        SDL_Event e;
        if (timeout < 0 ? SDL_WaitEvent(&e) : SDL_WaitEventTimeout(&e, timeout)) {
            do {
                handle_event(a, &e);
            } while (SDL_PollEvent(&e));
        }

        read_shells(a);

        now = SDL_GetTicks64();
        for (int i = all_panes(a, panes) - 1; i >= 0; i--) {
            Pane *t = panes[i];
            pty_flush(&t->pty);
            if (now - t->last_output >= STRING_IDLE_MS && term_give_up_string(&t->term)) {
                if (t->recorded) {
                    session_write_give_up(&a->record, record_ms(a));
                }
                a->need_draw = true;
                t->last_output = now; /* text appeared: a script waiting for quiet starts over */
            }
        }
        bool dark = cursor_blinking(a) && render_blink_dark(now - a->blink_since);
        if (dark != a->renderer.cursor_dark) {
            a->renderer.cursor_dark = dark;
            a->need_draw = true;
        }
        /* The title goes on the window at the pace the window is drawn at
         * (see show_title); a new one came as output, which asks for a
         * draw. Before the script's turn, so that a script waiting for a
         * title finds it. */
        if (a->need_draw && now - a->last_present >= FRAME_MS) {
            show_title(a);
        }
        if (a->script) {
            ScriptStatus st = script_step(a->script, a, now, &script_wait);
            if (st == SCRIPT_FAILED) {
                fprintf(stderr, "miniterm: %s\nThe screen at that moment:\n",
                        script_error(a->script));
                screen_write_text(&app_pane(a)->term.screen, stderr);
                exit_code = 1;
            }
            if (st != SCRIPT_RUNNING) {
                script_ended = true;
                a->quit = true;
            }
        } else if (a->shell_gone) {
            a->quit = true;
        }

        if (a->need_draw && now - a->last_present >= FRAME_MS) {
            draw(a);
            script_wait = 0; /* a script may be waiting for what the window now shows */
        }
    }
    if (a->script && !script_ended) {
        fprintf(stderr, "miniterm: closed before the script ended\n");
        exit_code = 1;
    }
    return exit_code;
}

int app_run(const Options *opt) {
    static App app;
    App *a = &app;
    a->shell = opt->shell;

    if (!font_init()) {
        return 1;
    }
    if (opt->script_path) {
        a->script = script_load(opt->script_path);
        if (!a->script) {
            return 1;
        }
    }

    render_init(&a->renderer, opt->scale);
    int width, height;
    render_pixels_for_grid(&a->renderer, opt->cols, opt->rows, &width, &height);

    /* The first shell is started first, while this process is still
     * simple: no threads and no window system connection for the child to
     * inherit. A command that cannot be run is then reported before any
     * window opens. (The shells of later tabs and panes start with both
     * there; see pty_spawn.) */
    char error[512];
    Pane *first = pane_new(a, opt->command, opt->cols, opt->rows, error, sizeof error);
    if (!first) {
        fprintf(stderr, "miniterm: %s\n", error);
        return 1;
    }
    /* The recording is begun after the shell, which so has no part in the
     * file, and before anything of the shell's is read. */
    if (opt->record_path) {
        if (!session_create(&a->record, opt->record_path, opt->cols, opt->rows)) {
            fprintf(stderr, "miniterm: cannot write %s: %s\n", opt->record_path, strerror(errno));
            pane_free(first);
            return 1;
        }
        a->record_start = SDL_GetTicks64();
        first->recorded = true;
    }
    a->tab = tab_new(first);
    a->tabs[a->tab_count++] = a->tab;

    int exit_code = 1;
    /* SDL assumes it is running a game: it would switch off desktop effects
     * and keep the screen from blanking for as long as the window is open. */
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
    /* It would also put the window's picture on screen through OpenGL where
     * it can, and for that it opens the window, closes it again and opens
     * another: a window that flashes up at start, and that is gone when
     * another program has just found it. Copying the picture is quick
     * enough, and the first window is the one that stays. */
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    /* Before SDL starts: when it shuts down it puts back the X error
     * handler it found, and the last errors are read after that. */
    xerror_ignore_gone_windows();
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "miniterm: cannot start the window system: %s\n", SDL_GetError());
        goto done;
    }
    /* With no display to reach, SDL settles for drawing into memory: a
     * window that nobody can see, with the shell running in it. */
    const char *driver = SDL_GetCurrentVideoDriver();
    if (driver && !getenv("SDL_VIDEODRIVER") &&
        (strcmp(driver, "offscreen") == 0 || strcmp(driver, "dummy") == 0)) {
        fprintf(stderr, "miniterm: cannot open a window: there is no display to open it on "
                        "(DISPLAY is not set, or its display cannot be reached)\n");
        goto done;
    }
    a->window = SDL_CreateWindow(WINDOW_NAME, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                 width, height, SDL_WINDOW_RESIZABLE);
    if (!a->window) {
        fprintf(stderr, "miniterm: cannot open a window: %s\n", SDL_GetError());
        goto done;
    }
    SDL_SetWindowMinimumSize(a->window,
                             2 * a->renderer.pad + 2 * a->renderer.cell_w + a->renderer.bar_w,
                             2 * a->renderer.pad + a->renderer.cell_h);
    SDL_StartTextInput();
    fit_to_window(a);
    a->wake_event = SDL_RegisterEvents(1);
    if (a->wake_event == (Uint32)-1 || !start_waker(first)) {
        fprintf(stderr, "miniterm: cannot start the shell watcher: %s\n", SDL_GetError());
        goto done;
    }

    exit_code = run_loop(a);

done:
    for (int i = 0; i < a->tab_count; i++) {
        tab_free(a->tabs[i]);
    }
    a->tab_count = 0;
    a->tab = NULL;
    if (a->frame) {
        SDL_FreeSurface(a->frame);
    }
    if (a->window) {
        SDL_DestroyWindow(a->window);
    }
    SDL_Quit();
    render_free(&a->renderer);
    script_free(a->script);
    if (!session_close(&a->record)) {
        fprintf(stderr, "miniterm: cannot write %s: %s\n", opt->record_path, strerror(errno));
        exit_code = 1;
    }
    return exit_code;
}

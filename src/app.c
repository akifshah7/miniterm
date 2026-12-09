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
#include "xerror.h"

/* What programs are told they are running in. Only part of what an xterm
 * understands is implemented so far (see term.h): enough for a shell's line
 * editor, and for programs that fill the window, such as vim and less. */
#define TERM_NAME "xterm-256color"

#define FRAME_MS 10            /* shortest time between two window updates */
#define READ_BUDGET (256 * 1024) /* shell output handled before drawing again */
#define RETRY_WRITE_MS 5
/* An unterminated string swallows all output after it. If the shell then
 * falls silent for this long, the string is given up (term_give_up_string).
 * Long enough that a string cut in two by a slow connection survives. */
#define STRING_IDLE_MS 1000
#define WHEEL_LINES 3 /* lines the view moves for one notch of the mouse wheel */

/* ---- the helper thread that watches the shell ---- */

static int waker_main(void *arg) {
    App *a = arg;
    for (;;) {
        struct pollfd fds[3] = {
            {SDL_AtomicGet(&a->pty_open) ? a->pty.fd : -1, POLLIN, 0},
            {a->pty.exit_fd, POLLIN, 0},
            {a->waker_stop[0], POLLIN, 0},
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
        e.type = a->wake_event;
        while (SDL_PushEvent(&e) < 0) {
            SDL_Delay(10); /* the event queue is full; the main loop will drain it */
        }
        SDL_SemWait(a->waker_resume);
    }
}

static bool start_waker(App *a) {
    if (pipe(a->waker_stop) < 0) {
        return false;
    }
    fcntl(a->waker_stop[0], F_SETFD, FD_CLOEXEC);
    fcntl(a->waker_stop[1], F_SETFD, FD_CLOEXEC);
    SDL_AtomicSet(&a->pty_open, 1);
    a->wake_event = SDL_RegisterEvents(1);
    a->waker_resume = SDL_CreateSemaphore(0);
    if (a->wake_event == (Uint32)-1 || !a->waker_resume) {
        return false;
    }
    a->waker = SDL_CreateThread(waker_main, "pty-waker", a);
    return a->waker != NULL;
}

static void stop_waker(App *a) {
    if (a->waker) {
        if (write(a->waker_stop[1], "", 1) < 0) {
            /* cannot happen on an empty pipe */
        }
        SDL_SemPost(a->waker_resume);
        SDL_WaitThread(a->waker, NULL);
        a->waker = NULL;
    }
    if (a->waker_resume) {
        SDL_DestroySemaphore(a->waker_resume);
        a->waker_resume = NULL;
    }
}

/* ---- window and drawing ---- */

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
    int cols, rows;
    render_grid_for_pixels(&a->renderer, w, h, &cols, &rows);
    Screen *s = &a->term.screen;
    if (cols != s->cols || rows != s->rows) {
        term_resize(&a->term, cols, rows);
        pty_resize(&a->pty, cols, rows, cols * a->renderer.cell_w, rows * a->renderer.cell_h);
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

static void draw(App *a) {
    int y0, y1;
    bool changed = render_draw(&a->renderer, &a->term.screen, &y0, &y1);
    if (a->need_present) {
        present(a, 0, a->renderer.height);
    } else if (changed) {
        present(a, y0, y1);
    }
    a->need_draw = false;
    a->need_present = false;
    a->last_present = SDL_GetTicks64();
}

/* ---- input ---- */

/* Moves the view back into the scrollback (lines > 0) or forward again. */
static void scroll_view(App *a, int lines) {
    if (screen_scroll_view(&a->term.screen, lines)) {
        a->need_draw = true;
    }
}

/* What is typed goes to the shell, and the view goes back to where the
 * shell writes: the line being typed on should be in sight. */
static void send_typed(App *a, const char *bytes, size_t len) {
    pty_write(&a->pty, bytes, len);
    a->blink_since = SDL_GetTicks64();
    if (screen_view_bottom(&a->term.screen)) {
        a->need_draw = true;
    }
}

/* A page is the window less one line, which stays in sight to read on
 * from. */
static int page_lines(const App *a) {
    return a->term.screen.rows > 1 ? a->term.screen.rows - 1 : 1;
}

/* Shift with Page Up or Page Down scrolls the view by a page; the shell
 * is not told. */
static bool scroll_key(App *a, SDL_Keycode sym, Uint16 mod) {
    if (!(mod & KMOD_SHIFT) || (mod & (KMOD_CTRL | KMOD_ALT | KMOD_GUI)) ||
        (sym != SDLK_PAGEUP && sym != SDLK_PAGEDOWN)) {
        return false;
    }
    scroll_view(a, sym == SDLK_PAGEUP ? page_lines(a) : -page_lines(a));
    return true;
}

/* ---- the scrollbar ---- */

static bool on_scrollbar(const App *a, int x) {
    return x >= a->renderer.width - a->renderer.bar_w;
}

/* The left button goes down on the scrollbar: on the thumb it takes hold
 * of it, above or below the thumb it scrolls a page that way. */
static void press_scrollbar(App *a, int y) {
    int thumb_y, thumb_h;
    render_scrollbar(&a->renderer, &a->term.screen, &thumb_y, &thumb_h);
    if (y < thumb_y) {
        scroll_view(a, page_lines(a));
    } else if (y >= thumb_y + thumb_h) {
        scroll_view(a, -page_lines(a));
    } else {
        a->bar_drag = true;
        a->bar_grab = y - thumb_y;
    }
}

/* The thumb follows the pointer, and the view follows the thumb. */
static void drag_scrollbar(App *a, int y) {
    const Screen *s = &a->term.screen;
    scroll_view(a, render_scrollbar_view(&a->renderer, s, y - a->bar_grab) - s->view_up);
}

/* ---- the mouse: selecting, copying, pasting ---- */

/* Where in the text the pointer is, from its place in the window. Outside
 * the grid it counts as on the nearest cell. */
static SelectPoint point_at(const App *a, int x, int y) {
    const Renderer *r = &a->renderer;
    const Screen *s = &a->term.screen;
    int px = x > r->pad ? x - r->pad : 0;
    int py = y > r->pad ? y - r->pad : 0;
    int row = py / r->cell_h < s->rows ? py / r->cell_h : s->rows - 1;
    int cell = px / r->cell_w < s->cols ? px / r->cell_w : s->cols - 1;
    int edge = (px + r->cell_w / 2) / r->cell_w;
    return (SelectPoint){screen_view_top(s) + row, cell, edge < s->cols ? edge : s->cols};
}

/* The selection follows the pointer while the left button is down. */
static void drag_selection(App *a) {
    if (a->selector.active) {
        select_move(&a->selector, &a->term.screen, point_at(a, a->mouse_x, a->mouse_y));
        a->need_draw = true;
    }
}

/* As in xterm, selecting and copying are two things. What is selected when
 * the button comes up goes to the primary selection, which the middle
 * button pastes; the clipboard is left alone until Ctrl+Shift+C puts the
 * selection there. With nothing selected neither is changed. */
static void copy_selection(App *a, bool to_clipboard) {
    char *text = select_text(&a->term.screen);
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
static void paste(App *a, bool primary) {
    char *text = primary ? SDL_GetPrimarySelectionText() : SDL_GetClipboardText();
    if (text && *text) {
        size_t len;
        char *bytes = input_paste(text, a->term.bracketed_paste, &len);
        send_typed(a, bytes, len);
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
static bool program_has_mouse(const App *a) {
    bool shift = a->shift_down || (SDL_GetModState() & KMOD_SHIFT);
    return a->term.mouse_mode != MOUSE_OFF && !shift && a->term.screen.view_up == 0;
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
static void tell_mouse(App *a, MouseEvent what, int button) {
    SelectPoint at = point_at(a, a->mouse_x, a->mouse_y);
    int row = (int)(at.line - screen_view_top(&a->term.screen));
    if (what == MOUSE_MOTION && at.cell == a->told_col && row == a->told_row) {
        return;
    }
    a->told_col = at.cell;
    a->told_row = row;
    char bytes[INPUT_MOUSE_MAX];
    Uint16 mod = (Uint16)(SDL_GetModState() & ~KMOD_SHIFT);
    size_t n = input_mouse(what, button, mod, at.cell, row, a->term.mouse_sgr, bytes);
    if (n > 0) {
        pty_write(&a->pty, bytes, n);
    }
}

/* The pointer has moved with the mouse in the program's hands: it is told
 * while one of its buttons is down if it asked for drags, and always if
 * it asked for every movement. */
static void tell_motion(App *a) {
    if (a->told_buttons && a->term.mouse_mode >= MOUSE_DRAGS) {
        int button = a->told_buttons & 1u << MOUSE_LEFT     ? MOUSE_LEFT
                     : a->told_buttons & 1u << MOUSE_MIDDLE ? MOUSE_MIDDLE
                                                            : MOUSE_RIGHT;
        tell_mouse(a, MOUSE_MOTION, button);
    } else if (!a->told_buttons && a->term.mouse_mode == MOUSE_MOVES && program_has_mouse(a) &&
               !on_scrollbar(a, a->mouse_x)) {
        tell_mouse(a, MOUSE_MOTION, MOUSE_NO_BUTTON);
    }
}

/* On the alternate screen there are no kept lines for the wheel to move
 * the view through, and a pager that has not asked for the mouse would
 * get nothing from it. So there each notch is sent as Up or Down keys, as
 * many as the lines a notch moves the view elsewhere, in the form the
 * program asked the arrow keys to have. Shift keeps the wheel for the
 * view, as it does when a program has the mouse. */
static bool wheel_is_arrows(const App *a) {
    bool shift = a->shift_down || (SDL_GetModState() & KMOD_SHIFT);
    return a->term.alt && a->term.alt_scroll && a->term.mouse_mode == MOUSE_OFF && !shift;
}

static void send_wheel_arrows(App *a, int notches) {
    char bytes[INPUT_MAX];
    size_t n = input_key(notches > 0 ? SDLK_UP : SDLK_DOWN, KMOD_NONE, a->term.app_cursor_keys,
                         bytes);
    for (int i = (notches < 0 ? -notches : notches) * WHEEL_LINES; i > 0; i--) {
        send_typed(a, bytes, n);
    }
}

static void handle_event(App *a, const SDL_Event *e) {
    if (e->type == a->wake_event) {
        a->waker_waiting = true;
        a->check_exit = true;
        return;
    }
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
        }
        break;
    case SDL_MOUSEWHEEL: {
        /* Away from the hand is up, which is back in time. */
        int notches = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
        if (program_has_mouse(a) && !a->selector.active) {
            for (int i = notches < 0 ? -notches : notches; i > 0; i--) {
                tell_mouse(a, MOUSE_PRESS, notches > 0 ? MOUSE_WHEEL_UP : MOUSE_WHEEL_DOWN);
            }
            break;
        }
        if (wheel_is_arrows(a) && !a->selector.active) {
            send_wheel_arrows(a, notches);
            break;
        }
        scroll_view(a, notches * WHEEL_LINES);
        drag_selection(a); /* other text is under the pointer now */
        break;
    }
    case SDL_MOUSEBUTTONDOWN:
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        if (e->button.button == SDL_BUTTON_LEFT && on_scrollbar(a, a->mouse_x)) {
            press_scrollbar(a, a->mouse_y);
        } else if (program_has_mouse(a) && !a->selector.active &&
                   report_number(e->button.button) >= 0) {
            a->told_buttons |= 1u << report_number(e->button.button);
            tell_mouse(a, MOUSE_PRESS, report_number(e->button.button));
        } else if (e->button.button == SDL_BUTTON_LEFT) {
            SelectPoint at = point_at(a, a->mouse_x, a->mouse_y);
            if (a->shift_down || (SDL_GetModState() & KMOD_SHIFT)) {
                select_extend(&a->selector, &a->term.screen, at);
            } else {
                select_press(&a->selector, &a->term.screen, at, e->button.clicks);
            }
            a->need_draw = true;
        } else if (e->button.button == SDL_BUTTON_MIDDLE) {
            paste(a, true);
        }
        break;
    case SDL_MOUSEMOTION:
        a->mouse_x = e->motion.x;
        a->mouse_y = e->motion.y;
        if (a->bar_drag) {
            drag_scrollbar(a, a->mouse_y);
        } else if (a->selector.active) {
            drag_selection(a);
        } else {
            tell_motion(a);
        }
        break;
    case SDL_MOUSEBUTTONUP:
        a->mouse_x = e->button.x;
        a->mouse_y = e->button.y;
        if (report_number(e->button.button) >= 0 &&
            (a->told_buttons & 1u << report_number(e->button.button))) {
            /* The program was told of the press, so the release is its
             * too, unless it has stopped asking meanwhile. */
            a->told_buttons &= ~(1u << report_number(e->button.button));
            if (a->term.mouse_mode != MOUSE_OFF) {
                tell_mouse(a, MOUSE_RELEASE, report_number(e->button.button));
            }
        } else if (e->button.button == SDL_BUTTON_LEFT && a->bar_drag) {
            drag_scrollbar(a, a->mouse_y);
            a->bar_drag = false;
        } else if (e->button.button == SDL_BUTTON_LEFT && a->selector.active) {
            drag_selection(a);
            select_release(&a->selector);
            copy_selection(a, false);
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
        /* Keys that are for the terminal and are not sent to the shell:
         * Ctrl+Shift+C is not Ctrl+C. */
        bool copies = shift && ctrl && sym == SDLK_c;
        bool pastes = shift && ((ctrl && sym == SDLK_v) || (!ctrl && sym == SDLK_INSERT));
        if (copies || pastes || scroll_key(a, sym, mod)) {
            if (copies) {
                copy_selection(a, true);
            } else if (pastes) {
                paste(a, false); /* both paste the clipboard */
            }
            a->text_mod = KMOD_NONE;
            a->key_sent = true;
            break;
        }
        char bytes[INPUT_MAX];
        size_t n = input_key(sym, mod, a->term.app_cursor_keys, bytes);
        if (n > 0) {
            send_typed(a, bytes, n);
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
        if (a->text_mod & INPUT_META) {
            send_typed(a, "\x1b", 1); /* Alt+x is sent as ESC x */
        }
        send_typed(a, e->text.text, strlen(e->text.text));
        a->text_mod = KMOD_NONE;
        break;
    default:
        break;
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

static void cell_pixels(const App *a, int col, int row, CellSide side, int *x, int *y) {
    const Renderer *r = &a->renderer;
    int within = side == CELL_LEFT ? 0 : side == CELL_RIGHT ? r->cell_w - 1 : r->cell_w / 2;
    *x = r->pad + col * r->cell_w + within;
    *y = r->pad + row * r->cell_h + r->cell_h / 2;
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
    const Screen *s = &a->term.screen;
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

void app_inject_scrollbar(App *a, int row, bool drag) {
    int x, y, thumb_y, thumb_h;
    cell_pixels(a, 0, row, CELL_MIDDLE, &x, &y);
    x = a->renderer.width - a->renderer.bar_w / 2;
    if (drag) {
        render_scrollbar(&a->renderer, &a->term.screen, &thumb_y, &thumb_h);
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
    SDL_SetWindowSize(a->window, w, h);
}

bool app_save_text(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_text(&a->term.screen, f);
    return fclose(f) == 0;
}

bool app_save_scrollback(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_scrollback(a->term.alt ? &a->term.other : &a->term.screen, f);
    return fclose(f) == 0;
}

bool app_save_cells(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_cells(&a->term.screen, f);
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
    char *text = select_text(&a->term.screen);
    bool ok = save_string(path, text ? text : "");
    free(text);
    return ok;
}

bool app_save_clipboard(App *a, const char *path, bool primary) {
    (void)a;
    char *text = primary ? SDL_GetPrimarySelectionText() : SDL_GetClipboardText();
    bool ok = save_string(path, text ? text : "");
    SDL_free(text);
    return ok;
}

bool app_save_png(App *a, const char *path) {
    draw(a); /* the picture is the frame the window shows */
    return png_write(path, a->renderer.pixels, a->renderer.width, a->renderer.height);
}

/* ---- shell output ---- */

/* The terminal's answer to a question from the program in the window. */
static void reply_to_shell(void *ctx, const char *data, size_t len) {
    App *a = ctx;
    pty_write(&a->pty, data, len);
}

static void read_shell(App *a) {
    bool exited = false;
    if (a->check_exit) {
        a->check_exit = false;
        exited = pty_check_exit(&a->pty);
    }
    if (!a->waker_waiting && !exited) {
        return;
    }

    bool drained = !SDL_AtomicGet(&a->pty_open);
    /* Once the shell is gone nothing more will come: read all that is left. */
    size_t budget = exited ? (size_t)-1 : READ_BUDGET;
    uint8_t buf[16384];
    while (!drained && budget > 0) {
        long n = pty_read(&a->pty, buf, sizeof buf);
        if (n > 0) {
            bool alt = a->term.alt;
            term_feed(&a->term, buf, (size_t)n);
            if (a->term.alt != alt) {
                /* The text a drag began on is no longer under the
                 * pointer: the button is as good as up. */
                select_release(&a->selector);
            }
            a->need_draw = true;
            a->last_output = SDL_GetTicks64();
            a->blink_since = a->last_output;
            budget -= (size_t)n < budget ? (size_t)n : budget;
            continue;
        }
        if (n < 0) {
            SDL_AtomicSet(&a->pty_open, 0);
            a->shell_gone = true;
        }
        drained = true;
    }
    if (exited) {
        a->shell_gone = true;
    }
    if (drained && a->waker_waiting) {
        a->waker_waiting = false;
        SDL_SemPost(a->waker_resume);
    }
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
    return a->term.screen.cursor_blinks && screen_view_cursor(&a->term.screen, &x, &y);
}

static int run_loop(App *a) {
    int script_wait = 0;
    int exit_code = 0;
    bool script_ended = false;

    while (!a->quit) {
        Uint64 now = SDL_GetTicks64();
        int timeout = -1; /* sleep until something happens */
        if (a->waker_waiting) {
            sooner(&timeout, 0); /* more shell output is waiting to be read */
        }
        if (a->pty.pending_len > 0) {
            sooner(&timeout, RETRY_WRITE_MS);
        }
        if (a->need_draw) {
            Uint64 due = a->last_present + FRAME_MS;
            sooner(&timeout, due > now ? due - now : 0);
        }
        if (a->script) {
            sooner(&timeout, (Uint64)script_wait);
        }
        if (parser_in_string(&a->term.parser)) {
            Uint64 due = a->last_output + STRING_IDLE_MS;
            sooner(&timeout, due > now ? due - now : 0);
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

        read_shell(a);
        pty_flush(&a->pty);

        now = SDL_GetTicks64();
        if (now - a->last_output >= STRING_IDLE_MS && term_give_up_string(&a->term)) {
            a->need_draw = true;
            a->last_output = now; /* text appeared: a script waiting for quiet starts over */
        }
        bool dark = cursor_blinking(a) && render_blink_dark(now - a->blink_since);
        if (dark != a->renderer.cursor_dark) {
            a->renderer.cursor_dark = dark;
            a->need_draw = true;
        }
        if (a->script) {
            ScriptStatus st = script_step(a->script, a, now, &script_wait);
            if (st == SCRIPT_FAILED) {
                fprintf(stderr, "miniterm: %s\nThe screen at that moment:\n",
                        script_error(a->script));
                screen_write_text(&a->term.screen, stderr);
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
    a->waker_stop[0] = a->waker_stop[1] = -1;
    a->told_col = a->told_row = -1;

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
    term_init(&a->term, opt->cols, opt->rows);
    a->term.reply = reply_to_shell;
    a->term.reply_ctx = a;
    a->term.default_fg = RENDER_DEFAULT_FG;
    a->term.default_bg = RENDER_DEFAULT_BG;
    int width, height;
    render_pixels_for_grid(&a->renderer, opt->cols, opt->rows, &width, &height);

    /* The shell is started first, while this process is still simple: no
     * threads and no window system connection for the child to inherit. */
    char error[512];
    if (!pty_spawn(&a->pty, opt->command, TERM_NAME, opt->cols, opt->rows,
                   opt->cols * a->renderer.cell_w, opt->rows * a->renderer.cell_h, error,
                   sizeof error)) {
        fprintf(stderr, "miniterm: %s\n", error);
        return 1;
    }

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
    a->window = SDL_CreateWindow("miniterm", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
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
    if (!start_waker(a)) {
        fprintf(stderr, "miniterm: cannot start the shell watcher: %s\n", SDL_GetError());
        goto done;
    }

    exit_code = run_loop(a);

done:
    stop_waker(a);
    pty_close(&a->pty);
    if (a->frame) {
        SDL_FreeSurface(a->frame);
    }
    if (a->window) {
        SDL_DestroyWindow(a->window);
    }
    SDL_Quit();
    term_free(&a->term);
    render_free(&a->renderer);
    script_free(a->script);
    return exit_code;
}

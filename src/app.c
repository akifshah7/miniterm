#include "app.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "font.h"
#include "input.h"
#include "png.h"
#include "script.h"

/* What programs are told they are running in. Only part of what an xterm
 * understands is implemented so far (see term.h): enough for a shell's line
 * editor, which needs to move the cursor up to edit a line that wraps. */
#define TERM_NAME "xterm-256color"

#define FRAME_MS 10            /* shortest time between two window updates */
#define READ_BUDGET (256 * 1024) /* shell output handled before drawing again */
#define RETRY_WRITE_MS 5
/* An unterminated string swallows all output after it. If the shell then
 * falls silent for this long, the string is given up (term_give_up_string).
 * Long enough that a string cut in two by a slow connection survives. */
#define STRING_IDLE_MS 1000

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
    case SDL_KEYDOWN: {
        char bytes[INPUT_MAX];
        size_t n = input_key(e->key.keysym.sym, e->key.keysym.mod, bytes);
        if (n > 0) {
            pty_write(&a->pty, bytes, n);
            a->text_mod = KMOD_NONE;
        } else {
            a->text_mod = e->key.keysym.mod;
        }
        a->key_sent = n > 0;
        break;
    }
    case SDL_KEYUP:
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
            pty_write(&a->pty, "\x1b", 1); /* Alt+x is sent as ESC x */
        }
        pty_write(&a->pty, e->text.text, strlen(e->text.text));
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
    }

    e.type = SDL_KEYUP;
    e.key.state = SDL_RELEASED;
    SDL_PushEvent(&e);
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

bool app_save_cells(App *a, const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) {
        return false;
    }
    screen_write_cells(&a->term.screen, f);
    return fclose(f) == 0;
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
            term_feed(&a->term, buf, (size_t)n);
            a->need_draw = true;
            a->last_output = SDL_GetTicks64();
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
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "miniterm: cannot start the window system: %s\n", SDL_GetError());
        goto done;
    }
    a->window = SDL_CreateWindow("miniterm", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                 width, height, SDL_WINDOW_RESIZABLE);
    if (!a->window) {
        fprintf(stderr, "miniterm: cannot open a window: %s\n", SDL_GetError());
        goto done;
    }
    SDL_SetWindowMinimumSize(a->window, 2 * a->renderer.pad + 2 * a->renderer.cell_w,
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

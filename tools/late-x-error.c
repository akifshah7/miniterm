/*
 * For tests: does an X error that is read while SDL shuts down end the
 * program? It opens a window the way miniterm does, with src/xerror.c set
 * up before SDL is started, closes the window, and then makes a request
 * about a window that does not exist without waiting for the answer. The
 * error for it is on its way when SDL closes the display, which is where
 * the error for a wake-up message that came too late is read as well.
 *
 *     late-x-error            prints "exited normally", exit status 0
 *     late-x-error unguarded  the same without xerror.c: Xlib prints the
 *                             error and exits with status 1. This shows
 *                             that the test can fail.
 *
 * It is this program that is tested, not miniterm: nothing from outside
 * can make miniterm's own late message late for certain.
 */
#include <SDL.h>
#include <SDL_syswm.h>
#include <stdio.h>
#include <string.h>

#include "../src/xerror.h"

int main(int argc, char **argv) {
    SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    if (argc < 2 || strcmp(argv[1], "unguarded") != 0) {
        xerror_ignore_gone_windows();
    }
    if (SDL_Init(SDL_INIT_VIDEO) < 0) {
        fprintf(stderr, "late-x-error: %s\n", SDL_GetError());
        return 2;
    }
    SDL_Window *window = SDL_CreateWindow("late-x-error", 0, 0, 100, 100, 0);
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    if (!window || !SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_X11) {
        fprintf(stderr, "late-x-error: no window on an X display\n");
        return 2;
    }
    SDL_PumpEvents();
    SDL_DestroyWindow(window);
    XMapWindow(info.info.x11.display, 0x7ffff0);
    SDL_Quit();
    puts("exited normally");
    return 0;
}

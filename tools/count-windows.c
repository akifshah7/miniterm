/*
 * Runs a command and lists the windows it opened on the display and closed
 * again, for tests:
 *
 *     count-windows COMMAND [ARGS...]
 *
 * Every top-level window that comes while the command runs is a line
 * "opened N WIDTHxHEIGHT", N counting them from 1, and "closed N" when it
 * goes, in the order the display saw them. The exit status is 0 when the
 * command exited with status 0.
 */
#include <X11/Xlib.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_WINDOWS 64

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: count-windows COMMAND [ARGS...]\n");
        return 2;
    }
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "count-windows: cannot open the display\n");
        return 1;
    }
    /* Asked for before the command starts, so that nothing is missed. */
    XSelectInput(display, DefaultRootWindow(display), SubstructureNotifyMask);
    XSync(display, False);

    pid_t child = fork();
    if (child < 0) {
        perror("count-windows: fork");
        return 1;
    }
    if (child == 0) {
        execvp(argv[1], argv + 1);
        perror(argv[1]);
        _exit(127);
    }
    int status = 0;
    if (waitpid(child, &status, 0) < 0) {
        perror("count-windows: waitpid");
        return 1;
    }

    /* The command is gone, and its windows with it. After this round trip
     * everything the display had to say about them is in the queue. */
    XSync(display, False);
    Window seen[MAX_WINDOWS];
    int count = 0;
    while (XPending(display) > 0) {
        XEvent e;
        XNextEvent(display, &e);
        if (e.type == CreateNotify && count < MAX_WINDOWS) {
            seen[count++] = e.xcreatewindow.window;
            printf("opened %d %dx%d\n", count, e.xcreatewindow.width, e.xcreatewindow.height);
        } else if (e.type == DestroyNotify) {
            for (int i = 0; i < count; i++) {
                if (seen[i] == e.xdestroywindow.window) {
                    printf("closed %d\n", i + 1);
                }
            }
        }
    }
    XCloseDisplay(display);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 0 : 1;
}

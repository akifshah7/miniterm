/*
 * Prints what a window is called on the display, for tests: the two
 * properties a window's title is kept in, as any other program reads them.
 *
 *     window-title WINDOW-ID        (as printed by "xdotool search")
 *
 * Two lines: WM_NAME, the property from before Unicode that older
 * programs read, and _NET_WM_NAME, the UTF-8 one window managers read
 * today. Each is the name of the property, a blank and its bytes as they
 * are; "(not set)" stands for a property the window does not have. Exit
 * status 1 when the display or the window cannot be reached.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>

static int window_gone(Display *display, XErrorEvent *error) {
    (void)display;
    (void)error;
    fprintf(stderr, "window-title: there is no such window\n");
    exit(1);
}

static void print_property(Display *display, Window window, const char *name) {
    Atom type;
    int format;
    unsigned long count, left;
    unsigned char *bytes = NULL;
    printf("%s ", name);
    if (XGetWindowProperty(display, window, XInternAtom(display, name, False), 0, 1 << 16, False,
                           AnyPropertyType, &type, &format, &count, &left,
                           &bytes) != Success || type == None || format != 8) {
        printf("(not set)\n");
    } else {
        fwrite(bytes, 1, count, stdout);
        putchar('\n');
    }
    if (bytes) {
        XFree(bytes);
    }
}

int main(int argc, char **argv) {
    char *end;
    unsigned long id = argc == 2 ? strtoul(argv[1], &end, 0) : 0;
    if (argc != 2 || end == argv[1] || *end != '\0') {
        fprintf(stderr, "usage: window-title WINDOW-ID\n");
        return 2;
    }
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "window-title: cannot reach the display\n");
        return 1;
    }
    XSetErrorHandler(window_gone);
    print_property(display, (Window)id, "WM_NAME");
    print_property(display, (Window)id, "_NET_WM_NAME");
    XCloseDisplay(display);
    return 0;
}

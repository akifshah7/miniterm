/*
 * Sends a window the WM_DELETE_WINDOW client message (ICCCM 4.2.8.1).
 *
 * This is the message a window manager sends to a program when the user
 * clicks the close button it draws on the window's frame. Sending it from
 * here tests how the program reacts to that message and nothing more: there
 * is no window manager, no button and no click involved, so it says nothing
 * about how miniterm behaves under a real window manager.
 *
 * Like a window manager, it only sends the message to a window that lists
 * WM_DELETE_WINDOW in its WM_PROTOCOLS property.
 *
 *     send-wm-delete WINDOW-ID        (as printed by "xdotool search")
 */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "usage: send-wm-delete WINDOW-ID\n");
        return 2;
    }
    Window window = (Window)strtoul(argv[1], NULL, 0);
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "send-wm-delete: cannot open the display\n");
        return 1;
    }
    Atom protocols = XInternAtom(display, "WM_PROTOCOLS", False);
    Atom delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);

    Atom *offered = NULL;
    int count = 0;
    Bool listed = False;
    if (XGetWMProtocols(display, window, &offered, &count)) {
        for (int i = 0; i < count; i++) {
            listed = listed || offered[i] == delete_window;
        }
        XFree(offered);
    }
    if (!listed) {
        fprintf(stderr, "send-wm-delete: the window does not take part in WM_DELETE_WINDOW;\n"
                        "a window manager would cut its connection instead\n");
        return 1;
    }

    XEvent event = {0};
    event.xclient.type = ClientMessage;
    event.xclient.window = window;
    event.xclient.message_type = protocols;
    event.xclient.format = 32;
    event.xclient.data.l[0] = (long)delete_window;
    event.xclient.data.l[1] = CurrentTime;
    XSendEvent(display, window, False, NoEventMask, &event);
    XSync(display, False);
    XCloseDisplay(display);
    return 0;
}

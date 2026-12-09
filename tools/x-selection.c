/*
 * Reads or owns an X selection, for tests: the other program at the far
 * end of a copy or a paste.
 *
 *     x-selection get primary|clipboard
 *         prints the text the selection's owner gives for it; exit status
 *         1 when there is no owner or no answer within three seconds
 *     x-selection own primary|clipboard TEXT
 *         becomes the owner, prints "owned" and gives TEXT to whoever
 *         asks, until another program takes the selection over
 *     x-selection leave primary|clipboard
 *         asks the owner for the text and is gone before the answer can
 *         arrive, as a program does that is closed in the middle of a
 *         paste; exit status 1 when there is no owner
 *
 * Text is UTF-8 throughout (the UTF8_STRING target); long texts that need
 * the INCR protocol are not handled.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>

static int usage(void) {
    fprintf(stderr, "usage: x-selection get primary|clipboard\n"
                    "       x-selection own primary|clipboard TEXT\n"
                    "       x-selection leave primary|clipboard\n");
    return 2;
}

/* Waits for an event of one kind, at most three seconds. */
static int wait_for(Display *display, int type, XEvent *event) {
    for (;;) {
        while (XPending(display)) {
            XNextEvent(display, event);
            if (event->type == type) {
                return 1;
            }
        }
        fd_set fds;
        struct timeval limit = {3, 0};
        FD_ZERO(&fds);
        FD_SET(ConnectionNumber(display), &fds);
        if (select(ConnectionNumber(display) + 1, &fds, NULL, NULL, &limit) <= 0) {
            return 0;
        }
    }
}

static int get(Display *display, Window window, Atom selection) {
    Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
    Atom property = XInternAtom(display, "X_SELECTION_TEST", False);
    if (XGetSelectionOwner(display, selection) == None) {
        fprintf(stderr, "x-selection: the selection has no owner\n");
        return 1;
    }
    XConvertSelection(display, selection, utf8, property, window, CurrentTime);
    XEvent event;
    if (!wait_for(display, SelectionNotify, &event) || event.xselection.property == None) {
        fprintf(stderr, "x-selection: the owner gave no text\n");
        return 1;
    }
    Atom type;
    int format;
    unsigned long count, left;
    unsigned char *data = NULL;
    if (XGetWindowProperty(display, window, property, 0, 1 << 20, True, AnyPropertyType, &type,
                           &format, &count, &left, &data) != Success || !data) {
        fprintf(stderr, "x-selection: the text could not be read\n");
        return 1;
    }
    fwrite(data, 1, count, stdout);
    XFree(data);
    return 0;
}

/* The display is held while the question is asked and the window that
 * asked is destroyed: it takes requests from nobody else meanwhile, so
 * whatever the owner does about the question, it does to a window that no
 * longer exists. */
static int leave(Display *display, Window window, Atom selection) {
    Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
    Atom property = XInternAtom(display, "X_SELECTION_TEST", False);
    if (XGetSelectionOwner(display, selection) == None) {
        fprintf(stderr, "x-selection: the selection has no owner\n");
        return 1;
    }
    XGrabServer(display);
    XConvertSelection(display, selection, utf8, property, window, CurrentTime);
    XDestroyWindow(display, window);
    XUngrabServer(display);
    XSync(display, False);
    return 0;
}

static int own(Display *display, Window window, Atom selection, const char *text) {
    Atom utf8 = XInternAtom(display, "UTF8_STRING", False);
    Atom targets = XInternAtom(display, "TARGETS", False);
    XSetSelectionOwner(display, selection, window, CurrentTime);
    if (XGetSelectionOwner(display, selection) != window) {
        fprintf(stderr, "x-selection: could not become the owner\n");
        return 1;
    }
    puts("owned");
    fflush(stdout);
    for (;;) {
        XEvent event;
        XNextEvent(display, &event);
        if (event.type == SelectionClear) {
            return 0;
        }
        if (event.type != SelectionRequest) {
            continue;
        }
        const XSelectionRequestEvent *request = &event.xselectionrequest;
        XEvent answer = {0};
        answer.xselection.type = SelectionNotify;
        answer.xselection.requestor = request->requestor;
        answer.xselection.selection = request->selection;
        answer.xselection.target = request->target;
        answer.xselection.time = request->time;
        answer.xselection.property = request->property != None ? request->property : request->target;
        if (request->target == targets) {
            Atom list[] = {targets, utf8, XA_STRING};
            XChangeProperty(display, request->requestor, answer.xselection.property, XA_ATOM, 32,
                            PropModeReplace, (unsigned char *)list, 3);
        } else if (request->target == utf8 || request->target == XA_STRING) {
            XChangeProperty(display, request->requestor, answer.xselection.property,
                            request->target, 8, PropModeReplace, (const unsigned char *)text,
                            (int)strlen(text));
        } else {
            answer.xselection.property = None; /* a kind of data we do not have */
        }
        XSendEvent(display, request->requestor, False, 0, &answer);
        XFlush(display);
    }
}

int main(int argc, char **argv) {
    if (argc < 3 || (strcmp(argv[2], "primary") != 0 && strcmp(argv[2], "clipboard") != 0)) {
        return usage();
    }
    int owning = strcmp(argv[1], "own") == 0;
    int leaving = strcmp(argv[1], "leave") == 0;
    if ((!owning && ((!leaving && strcmp(argv[1], "get") != 0) || argc != 3)) ||
        (owning && argc != 4)) {
        return usage();
    }
    Display *display = XOpenDisplay(NULL);
    if (!display) {
        fprintf(stderr, "x-selection: cannot open the display\n");
        return 1;
    }
    Window window = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 1, 1, 0, 0, 0);
    Atom selection = strcmp(argv[2], "primary") == 0 ? XA_PRIMARY
                                                      : XInternAtom(display, "CLIPBOARD", False);
    int status = owning    ? own(display, window, selection, argv[3])
                 : leaving ? leave(display, window, selection)
                           : get(display, window, selection);
    XCloseDisplay(display);
    return status;
}

#include "xerror.h"

#include <X11/Xlib.h>

/*
 * A program on an X display talks about windows that are not its own, and
 * about its own from more than one connection, and the display takes the
 * requests in whatever order they reach it. So a request can name a window
 * that was closed a moment before:
 *
 *   - Another program asks for the selection and is closed before it has
 *     the answer. SDL writes the answer to that program's window.
 *   - For every event that is queued while the main loop sleeps, SDL sends
 *     miniterm's window a wake-up message on a second connection. The
 *     event that makes miniterm close its window is one of them, so the
 *     display may get the message after the window is gone.
 *
 * Either way the display answers with a BadWindow error, and Xlib's way
 * with errors is to print them and end the program with status 1. Nothing
 * is lost when a message for a window that is gone goes nowhere.
 *
 * The second kind of error is read while SDL shuts down, after SDL has put
 * back the error handler it found when it started. So this one has to be
 * there before SDL starts.
 */

static XErrorHandler other_errors;

static int on_error(Display *display, XErrorEvent *error) {
    if (error->error_code == BadWindow) {
        return 0;
    }
    return other_errors ? other_errors(display, error) : 0;
}

void xerror_ignore_gone_windows(void) {
    XErrorHandler before = XSetErrorHandler(on_error);
    if (before != on_error) {
        other_errors = before;
    }
}

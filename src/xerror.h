#ifndef MINITERM_XERROR_H
#define MINITERM_XERROR_H

/* Call before the window system is started. From then on the X display's
 * complaints about windows that no longer exist are ignored; without this
 * the first of them ends the program. Any other X error is left to whoever
 * handled it before. Changes nothing on other window systems. */
void xerror_ignore_gone_windows(void);

#endif

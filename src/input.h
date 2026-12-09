#ifndef MINITERM_INPUT_H
#define MINITERM_INPUT_H

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

#define INPUT_MAX 8

/* The modifier that works as Meta and puts ESC in front of what a key sends.
 * Only the left Alt key: on many keyboard layouts the right one is AltGr,
 * which types characters such as @ and must not be touched. */
#define INPUT_META KMOD_LALT

/* The bytes a key press sends to the shell, for keys that are not plain
 * text: Enter, Backspace, Tab, Escape, the arrow and editing keys, and Ctrl
 * combinations. Returns the byte count; 0 means the key sends nothing by
 * itself (typed text arrives as a separate text event).
 *
 * With app_cursor (the program has set DECCKM, as full-screen programs do)
 * the arrow keys, Home and End send ESC O and a letter instead of ESC [
 * and the letter. less and top understand only the form they asked for.
 *
 * With Shift, Alt (the Meta one) or Ctrl held, the arrow and editing keys
 * carry the modifier as xterm writes it, m = 1 plus 1 for Shift, 2 for Alt
 * and 4 for Ctrl: ESC [ 1 ; m and the letter for the arrows, Home and
 * End, in this form whatever app_cursor says, and ESC [ n ; m ~ for
 * Insert, Delete, Page Up and Page Down. (The app takes Shift+PageUp,
 * Shift+PageDown and Shift+Insert for itself before asking here.)
 *
 * The keypad follows Num Lock, as on any PC keyboard. With Num Lock on
 * its digits and its point are typed text. With it off they are the keys
 * printed under the digits: 7 Home, 8 Up, 9 Page Up, 4 Left, 6 Right, 1 End,
 * 2 Down, 3 Page Down, 0 Insert, the point Delete, and each sends what
 * that key sends, and so they do with Num Lock on while Shift is held.
 * Shift is therefore not a modifier on the keypad; Ctrl and Alt are.
 * The 5 has no second meaning that programs agree on, and sends nothing
 * with Num Lock off. The keypad's / * - + are typed text and its Enter is
 * Enter, always: xterm has other codes for these five when a program has
 * asked for the application keypad (DECKPAM), but of vim, less and top,
 * which all ask for it, only vim knows the codes for / * - +, and top
 * does not know the one for Enter.
 *
 * F1 to F12 send what xterm sends and the xterm-256color description
 * promises: ESC O P, Q, R, S for F1 to F4, and ESC [ n ~ with n = 15, 17,
 * 18, 19, 20, 21, 23, 24 for F5 to F12. With a modifier, the same m:
 * ESC [ 1 ; m P and ESC [ n ; m ~. */
size_t input_key(SDL_Keycode sym, Uint16 mod, bool app_cursor, char out[INPUT_MAX]);

/* What the mouse did, for a program that has asked to be told. */
typedef enum { MOUSE_PRESS, MOUSE_RELEASE, MOUSE_MOTION } MouseEvent;
/* Which button: these are the numbers xterm reports them by. The wheel is
 * two buttons that are only ever pressed, one press for each notch. */
enum {
    MOUSE_LEFT = 0,
    MOUSE_MIDDLE = 1,
    MOUSE_RIGHT = 2,
    MOUSE_NO_BUTTON = 3, /* the pointer moves with no button down */
    MOUSE_WHEEL_UP = 64,
    MOUSE_WHEEL_DOWN = 65
};
#define INPUT_MOUSE_MAX 32

/* The bytes that tell a program about the mouse, as xterm sends them. col
 * and row are the cell under the pointer, counted from 0; they are sent
 * counted from 1. To the button's number are added 4 for Shift, 8 for Alt
 * (the Meta one), 16 for Ctrl, and 32 when the pointer has moved.
 *
 * With sgr (mode 1006) that number, the column and the row are written
 * out: ESC [ < b ; col ; row and M, or m when the button comes up.
 * Without, it is ESC [ M and three bytes, each 32 more than its number,
 * and a button coming up is button 3, whichever it was. A byte cannot
 * hold a column or row past 223, so there this form sends nothing and
 * the count is 0. */
size_t input_mouse(MouseEvent what, int button, Uint16 mod, int col, int row, bool sgr,
                   char out[INPUT_MOUSE_MAX]);

/* The bytes that pasting a text sends, for the caller to free; *len is how
 * many. The end of a line is sent as the Enter key sends it, CR. Control
 * characters other than tab are left out, so that pasted text cannot act as
 * key presses or carry escape sequences. With bracketed, the text goes
 * between ESC [ 200 ~ and ESC [ 201 ~: the program has asked to be told
 * what is pasted and what is typed. */
char *input_paste(const char *utf8, bool bracketed, size_t *len);

#endif

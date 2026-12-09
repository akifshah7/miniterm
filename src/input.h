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
 * The keypad follows Num Lock, as on any PC keyboard. With Num Lock on
 * its digits and its point are typed text. With it off they are the keys
 * printed under the digits: 7 Home, 8 Up, 9 Page Up, 4 Left, 6 Right, 1 End,
 * 2 Down, 3 Page Down, 0 Insert, the point Delete, and each sends what
 * that key sends, and so they do with Num Lock on while Shift is held.
 * The 5 has no second meaning that programs agree on, and sends nothing
 * with Num Lock off. The keypad's / * - + are typed text and its Enter is
 * Enter, always: xterm has other codes for these five when a program has
 * asked for the application keypad (DECKPAM), but of vim, less and top,
 * which all ask for it, only vim knows the codes for / * - +, and top
 * does not know the one for Enter. */
size_t input_key(SDL_Keycode sym, Uint16 mod, bool app_cursor, char out[INPUT_MAX]);

/* The bytes that pasting a text sends, for the caller to free; *len is how
 * many. The end of a line is sent as the Enter key sends it, CR. Control
 * characters other than tab are left out, so that pasted text cannot act as
 * key presses or carry escape sequences. With bracketed, the text goes
 * between ESC [ 200 ~ and ESC [ 201 ~: the program has asked to be told
 * what is pasted and what is typed. */
char *input_paste(const char *utf8, bool bracketed, size_t *len);

#endif

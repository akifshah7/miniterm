#ifndef MINITERM_INPUT_H
#define MINITERM_INPUT_H

#include <SDL.h>
#include <stddef.h>

#define INPUT_MAX 8

/* The modifier that works as Meta and puts ESC in front of what a key sends.
 * Only the left Alt key: on many keyboard layouts the right one is AltGr,
 * which types characters such as @ and must not be touched. */
#define INPUT_META KMOD_LALT

/* The bytes a key press sends to the shell, for keys that are not plain
 * text: Enter, Backspace, Tab, Escape, the arrow and editing keys, and Ctrl
 * combinations. Returns the byte count; 0 means the key sends nothing by
 * itself (typed text arrives as a separate text event). */
size_t input_key(SDL_Keycode sym, Uint16 mod, char out[INPUT_MAX]);

#endif

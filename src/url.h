#ifndef MINITERM_URL_H
#define MINITERM_URL_H

#include <stdbool.h>
#include <stdint.h>

#include "screen.h"

/* Web addresses in a Screen's text: whether a cell is part of one, and
 * where that one begins and ends. Like select.c it knows lines and cells
 * and nothing of the mouse or of pixels. */

/* The longest run of characters an address is looked for in. The run a
 * cell stands in is read whole every time the address there is asked
 * for, which is with every movement of the pointer, and one line can be
 * as long as the whole scrollback. */
#define URL_MAX 2048

/* The address that the cell in column col of a numbered line is part of:
 * *start is its first cell and *end the edge after its last, as a
 * selection has them. False when the cell is part of none, and then
 * neither is touched.
 *
 * An address begins with http://, https://, ftp:// or file://, in
 * capitals or small letters, that does not follow on from a letter or a
 * digit, and has something after that. It goes on for as long as there
 * are characters an address can be written with: letters and digits of
 * ASCII and -._~:/?#[]@!$&'()*+,;=% . So a blank ends it, and so do
 * quotes, angle brackets and every character outside ASCII, of which a
 * letter with a combining mark on it is one. Then what
 * stands at its end and is more likely to belong to the sentence around
 * it is taken off again: any of .,;:!?' and a closing bracket, round or
 * square, that has no opening one in the address.
 *
 * A line that ran over the right edge is read with the rows it ran on
 * into as the one line it is (screen_runs_on), so an address may begin
 * in one row and end in another. Where a run of more than URL_MAX
 * address characters stands, no address is found. */
bool url_at(const Screen *s, int64_t line, int col, Pos *start, Pos *end);

/* The text from a first cell up to the edge after a last one, as url_at
 * gave them, as UTF-8. The caller frees it. */
char *url_text(const Screen *s, Pos start, Pos end);

#endif

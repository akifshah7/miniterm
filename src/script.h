#ifndef MINITERM_SCRIPT_H
#define MINITERM_SCRIPT_H

#include <SDL.h>
#include <stdbool.h>

#include "app.h"

/*
 * Script mode: a text file drives the terminal instead of a person. One
 * command per line; '#' starts a comment line.
 *
 *   type TEXT          type TEXT as if on the keyboard
 *   line TEXT          type TEXT, then press Enter
 *   key NAME...        press keys: Enter Tab Backspace Escape Space Up Down
 *                      Left Right Home End Insert Delete PageUp PageDown, or
 *                      a character; prefix with ctrl+ alt+ shift+
 *   wait MS            do nothing for MS milliseconds; for when the time
 *                      itself is the point, not for letting a program get
 *                      ready: wait for what it shows with expect
 *   settle MS          wait until the shell has printed nothing for MS
 *   expect TEXT        wait until TEXT is somewhere on the screen
 *   expect-row TEXT    wait until one screen row is exactly TEXT
 *   expect-cursor ROW COL  wait until the cursor is there, counted from 1
 *   resize COLS ROWS   resize the window and wait until that is in effect
 *   text FILE          save the screen as text
 *   cells FILE         save the colours and attributes of every cell, as
 *                      text (the format is described in screen.h)
 *   png FILE           save the screen as a picture
 *   wait-exit          wait until the shell has exited
 *   timeout MS         how long the waits after this line may take (5000)
 *   repeat N COMMAND   the same as writing COMMAND on N lines
 *
 * A wait that runs out of time fails the script, and so does a wait for
 * the screen when the shell has exited. The message names the script's
 * line, how long it waited and for what (the text of an expect), and the
 * screen as it was is printed below it. When the last line is done the
 * program exits.
 */

typedef enum { SCRIPT_RUNNING, SCRIPT_DONE, SCRIPT_FAILED } ScriptStatus;

/* Returns NULL after printing what is wrong with the file. */
Script *script_load(const char *path);
void script_free(Script *s);

/* Runs the current step. Call it once per pass of the event loop, after
 * events and shell output have been handled. *wait_ms is how long the
 * caller may sleep before calling again; any event should cut the sleep
 * short. On SCRIPT_FAILED, script_error() says why. */
ScriptStatus script_step(Script *s, App *a, Uint64 now, int *wait_ms);
const char *script_error(const Script *s);

#endif

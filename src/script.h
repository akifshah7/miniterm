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
 *                      Left Right Home End Insert Delete PageUp PageDown,
 *                      F1 to F12, or a character; prefix with ctrl+ alt+
 *                      shift+
 *                      (shift+PageUp and shift+PageDown scroll the view;
 *                      ctrl+shift+t opens a tab, and ctrl+Tab and
 *                      ctrl+shift+Tab go to the next and the previous;
 *                      ctrl+shift+w closes the tab in front, or asks
 *                      first (see expect-question);
 *                      ctrl+shift+e splits the tab in two panes, and
 *                      alt+Left and alt+Right go from one to the other;
 *                      ctrl+shift+f opens the search box, which then
 *                      takes what is typed, Enter, shift+Enter, Up, Down
 *                      and Backspace until Escape closes it. The hit is
 *                      the selection, and the view goes where it is).
 *                      The keypad's keys are KP0 to KP9, KPPoint, KPEnter,
 *                      KPDivide, KPMultiply, KPMinus and KPPlus, pressed
 *                      with Num Lock off; prefix with numlock+ for on
 *   wheel-up N         turn the mouse wheel N notches away from the hand,
 *   wheel-down N       which scrolls back, or towards it
 *   click ROW COL      click the left mouse button on a cell, counted from 1
 *   double-click ROW COL   twice, which selects the word there
 *   triple-click ROW COL   three times, which selects the line
 *   drag ROW COL ROW COL   press the left button on the first cell, move to
 *                      the second and let go: both cells and what is
 *                      between them are selected, in either direction
 *   shift-drag ROW COL ROW COL   the same with Shift held, which selects
 *                      also when the program has asked for the mouse
 *   drag-start ROW COL ROW COL   the same as drag, but the button stays
 *                      down
 *   drag-end           let it go where the pointer is
 *   shift-click ROW COL    click the left button with Shift held, which
 *                      carries the selection on to that cell and takes
 *                      it in
 *   middle-click ROW COL   click the middle button, which pastes
 *                      (shift+Insert and ctrl+shift+v paste the clipboard,
 *                      ctrl+shift+c copies the selection to it)
 *   right-click ROW COL    click the right button, which does nothing
 *                      unless the program in the window has asked for
 *                      the mouse
 *   move ROW COL       move the pointer to the middle of a cell
 *                      (when the program has asked for the mouse, all of
 *                      the above go to it and select and paste nothing;
 *                      shift-click still selects)
 *                      A web address under the pointer is underlined
 *                      for as long as the pointer is over it
 *   move-out           move the pointer out of the window
 *   set-clipboard TEXT put TEXT on the clipboard, as another program that
 *                      copies it would; \n \t \e \\ and \xHH in TEXT are
 *                      newline, tab, escape, backslash and any character
 *   scrollbar-click ROW    click the left button on the scrollbar, level
 *                      with the middle of row ROW of the window
 *   scrollbar-drag ROW     take the scrollbar's thumb by its middle, move
 *                      it level with the middle of row ROW and let go; row
 *                      0, or one past the last, moves it as far as it goes
 *   tab-click N        click the left button on tab N of the tab bar,
 *                      counted from 1, which brings it to the front
 *   pane-click N       click the left button in the middle of pane N of
 *                      the tab in front, counted from 1 at the left,
 *                      which gives it the focus
 *   wait MS            do nothing for MS milliseconds; for when the time
 *                      itself is the point, not for letting a program get
 *                      ready: wait for what it shows with expect
 *   settle MS          wait until the shell has printed nothing for MS
 *   expect TEXT        wait until TEXT is somewhere on the screen; a line
 *                      that wraps at the right edge is read as the one
 *                      line it is, so TEXT may run on into the next row
 *   expect-row TEXT    wait until one screen row is exactly TEXT
 *   expect-cursor ROW COL  wait until the cursor is there, counted from 1
 *   expect-cursor-shape SHAPE  wait until the cursor is a block, an
 *                      underline or a bar that does not blink, or with
 *                      "blinking " in front one that does
 *   expect-cursor-dark wait until a cursor that blinks is in the half of
 *   expect-cursor-lit  its time in which it is not drawn, or is drawn
 *   expect-scrolled N  wait until the view is N lines above where the
 *                      shell writes; 0 is not scrolled back at all
 *   expect-title TEXT  wait until the window's title is exactly TEXT. The
 *                      title is the one the window was last given: a
 *                      program's (OSC 0 or 2), or "miniterm" when the
 *                      program has set none or an empty one
 *   expect-tabs N      wait until the window has N tabs
 *   expect-tab N       wait until tab N, counted from 1, is the one in
 *                      front
 *   expect-tab-name N TEXT  wait until tab N is called exactly TEXT: the
 *                      title its program set, or else the command it
 *                      runs. That is the name in the tab bar, in front
 *                      or not
 *   expect-panes N     wait until the tab in front has N panes
 *   expect-pane N      wait until pane N of it, counted from 1 at the
 *                      left, is the focused one
 *   expect-link TEXT   wait until the window has been drawn with what
 *                      has happened so far, and the web address that is
 *                      underlined in the focused pane, because the
 *                      pointer is over it, is exactly TEXT;
 *                      "expect-link none" waits until none is
 *   expect-question TEXT  wait until the window has been drawn with what
 *                      has happened so far, and the tab in front asks
 *                      exactly TEXT before it is closed, in the longest
 *                      of its wordings (Ctrl+Shift+W with something
 *                      running; y closes the tab, n and Escape keep it);
 *                      "expect-question none" waits until it asks nothing
 *   resize COLS ROWS   resize the window so that the focused pane has
 *                      this grid, and wait until that is in effect
 *   text FILE          save the screen as text. "The screen" in all these
 *                      commands is the focused pane of the tab in front:
 *                      where the keyboard goes. Rows and columns are
 *                      counted in it, the mouse commands point into it
 *                      and the wheel is turned over it. It shows older
 *                      lines when its view has been scrolled back
 *   cells FILE         save the colours and attributes of every cell, as
 *                      text (the format is described in screen.h)
 *   scrollback FILE    save the lines that have scrolled off the top of
 *                      the shell's screen and are kept, all of them, the
 *                      oldest first, however the view is scrolled
 *   png FILE           save the window as a picture: the tab bar and
 *                      every pane of the tab in front
 *   selection FILE     save the selected text; nothing selected is an
 *                      empty file
 *   clipboard FILE     save the text of the clipboard
 *   primary FILE       save the text of the primary selection, which the
 *                      middle button pastes
 *   title FILE         save the window's title, as one line
 *   wait-exit          wait until the shell has exited: the last one,
 *                      when there are tabs or panes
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

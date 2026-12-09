#ifndef MINITERM_REPLAY_H
#define MINITERM_REPLAY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "term.h"

/* A recorded session (session.h) run again with no window, no shell and no
 * clock: a terminal of the size the recording began with is given what the
 * recorded one was given, in the same order, as fast as it can be read.
 * Nothing answers the questions the output asks; the program's next
 * output, which the answers led to, is in the recording already. */

/* Where a replay is to stop, if not at the end of the recording. The two
 * go together or alone:
 *
 *   timed    Before the first record that is later than until_ms: the
 *            terminal is as the recorded one was at that moment.
 *   counted  After `bytes` more bytes of output, counted from the stop
 *            by time, or from the start of the recording when there is
 *            none: in the middle of a record, if that is where the last
 *            of them is. So the terminal can be had as it was when a
 *            program had drawn half of something, which the window never
 *            showed if the rest came in the same read. A size or a
 *            given-up string that the recording has before the last of
 *            the bytes is given too; one that follows it is not.
 *
 * Bytes are counted as the program wrote them, so a stop can fall inside
 * an escape sequence or a character: the terminal is then as after a read
 * that ended there, with the sequence still to come. */
typedef struct {
    bool timed;
    uint64_t until_ms;
    bool counted;
    uint64_t bytes;
} ReplayStop;

/* Where a replay ended. */
typedef struct {
    bool stopped;        /* where it was asked to, with the recording going on
                          * or not; false: the recording ended first */
    uint64_t last_ms;    /* the time of the last record the terminal was given,
                          * or given a part of */
    uint64_t bytes_left; /* of a counted stop: bytes that the recording did
                          * not have */
} ReplayEnd;

typedef enum {
    REPLAY_WHOLE,  /* the terminal is as the recorded one was at the stop, or
                    * at the end */
    REPLAY_CUT,    /* the file ended inside a record: the terminal is as far
                    * as the file goes, and error says so */
    REPLAY_FAILED  /* there is no terminal; error says why */
} ReplayResult;

/* Replays the records up to the stop, or all of them when stop is NULL.
 * Unless it fails, t is a terminal for the caller to free, and *end, if
 * not NULL, says where it ended. What comes after the stop is not read:
 * a file that is cut short or damaged further on is REPLAY_WHOLE. error is
 * a sentence without "miniterm: " in front. */
ReplayResult replay_file(const char *path, const ReplayStop *stop, Term *t, ReplayEnd *end,
                         char *error, size_t error_cap);

/* miniterm --replay FILE [--until SECONDS] [--bytes N]: prints the screen
 * the recording ends with, or had at the stop, as the script command
 * "text" saves it, one line for every row. Returns the exit status: 0, or
 * 1 with a message when the file cannot be replayed or ends inside a
 * record (the screen as far as it goes is still printed). When the
 * recording ends before the stop, the screen is the last one and a line
 * says how far the recording goes; that is not a failure. */
int replay_run(const char *path, const ReplayStop *stop);

#endif

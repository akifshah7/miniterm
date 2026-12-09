#ifndef MINITERM_SESSION_H
#define MINITERM_SESSION_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/*
 * A session file: everything one terminal was given, in the order it got
 * it, so that the same terminal can be made again later without a window
 * or a shell. That is what its program printed, the sizes it had, and the
 * moments an unfinished string was given up (term_give_up_string), which
 * depend on the clock and not on the bytes. What was typed is not in it.
 *
 *     miniterm session 1
 *     size 0 80 24
 *     out 37 152
 *     <152 bytes as they came, then a newline>
 *     size 2210 100 30
 *     give-up 9120
 *
 * The first line names the format and its version. Every record begins
 * with a line of its own: the kind, the milliseconds since the recording
 * began, and what the kind needs. "size" has the columns and rows, and the
 * first record is always one. "out" has a number of bytes, which follow
 * the line untouched, with a newline after them that is not part of them.
 */

#define SESSION_MAX_GRID 1000         /* columns or rows, as -g allows */
#define SESSION_MAX_OUTPUT (1 << 20)  /* bytes in one "out" record */

typedef struct {
    FILE *f;
    int error; /* errno of the first write that failed; 0 while all is well */
} SessionWriter;

/* Starts a recording of a terminal of the given size, in place of whatever
 * the file held. The file closes by itself in a program that is started
 * later. Returns false with errno set. */
bool session_create(SessionWriter *w, const char *path, int cols, int rows);
/* Each record is on its way to the file when the call returns, so a
 * recording whose program is killed is whole as far as it got. After a
 * write has failed these do nothing. */
void session_write_output(SessionWriter *w, uint64_t ms, const uint8_t *data, size_t len);
void session_write_size(SessionWriter *w, uint64_t ms, int cols, int rows);
void session_write_give_up(SessionWriter *w, uint64_t ms);
/* Returns false, with errno set, if any of it could not be written. */
bool session_close(SessionWriter *w);

typedef enum { SESSION_OUTPUT, SESSION_SIZE, SESSION_GIVE_UP } SessionKind;

typedef struct {
    SessionKind kind;
    uint64_t ms;
    int cols, rows;      /* SESSION_SIZE */
    const uint8_t *data; /* SESSION_OUTPUT: good until the next read */
    size_t len;
} SessionRecord;

typedef enum {
    SESSION_RECORD, /* here is the next record */
    SESSION_END,    /* the file ended after a whole record */
    SESSION_CUT,    /* the file ended inside a record */
    SESSION_BAD     /* this is not a record; error says what is there */
} SessionStatus;

typedef struct {
    FILE *f;
    const char *path; /* the caller's, for the messages */
    uint8_t *buf;
    long records;     /* whole records read so far */
    char error[512];  /* why session_open failed or a record is bad */
} SessionReader;

/* Opens a session file and reads its first line. Returns false with the
 * reason in r->error. path must stay good while the reader is in use. */
bool session_open(SessionReader *r, const char *path);
/* Reads the next record. With SESSION_CUT, a record of output that the
 * file ended in holds the bytes that are there (len is 0 when there are
 * none, and for a record of another kind). */
SessionStatus session_read(SessionReader *r, SessionRecord *rec);
void session_reader_close(SessionReader *r);

#endif

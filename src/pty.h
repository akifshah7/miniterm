#ifndef MINITERM_PTY_H
#define MINITERM_PTY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

/* A child process on a pseudo-terminal. */
typedef struct {
    int fd;      /* master side, non-blocking */
    int exit_fd; /* becomes readable when a child process has exited: any
                  * child, and the same descriptor for every Pty */
    pid_t pid;
    bool exited;
    int status;  /* from waitpid, once exited */

    /* Input the kernel would not take yet. */
    char *pending;
    size_t pending_len, pending_cap;
} Pty;

/* Starts argv on a new pseudo-terminal of the given size, with TERM set to
 * term. Returns only once the command is running; if it cannot be started,
 * returns false with the reason in error. It may be called while other
 * threads run: the child does nothing between being copied and running the
 * command that could wait for one of them. Every descriptor this module
 * opens closes by itself in the command; so must the caller's, and the
 * libraries'. */
bool pty_spawn(Pty *p, char *const argv[], const char *term, int cols, int rows,
               int width_px, int height_px, char *error, size_t error_cap);

/* Tells the kernel, and through it the foreground program, the new size. */
void pty_resize(Pty *p, int cols, int rows, int width_px, int height_px);

/* Reads output from the child. Returns the byte count, 0 when there is
 * nothing to read right now, -1 when the other side is closed for good. */
long pty_read(Pty *p, uint8_t *buf, size_t cap);

/* Queues input for the child and sends as much as the kernel accepts. */
void pty_write(Pty *p, const char *data, size_t len);
/* Retries queued input. Returns true while some is still waiting. */
bool pty_flush(Pty *p);

/* Call when exit_fd is readable. Returns true once the child has exited.
 * It reads exit_fd empty, so with several children it has to be called
 * for each of them, whichever one the word was about. */
bool pty_check_exit(Pty *p);

/* Hangs up on the child, makes sure it is gone, and releases everything. */
void pty_close(Pty *p);

#endif

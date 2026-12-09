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

/* How long a program's name can be here, with its end. The kernel keeps
 * 15 characters of one. */
#define PTY_NAME_MAX 16

/* The name of the program the child runs now, which is another than it
 * was started as once it has replaced itself (`exec vim`). False when
 * that cannot be known: the child has exited, or there is no /proc. */
bool pty_name(const Pty *p, char name[PTY_NAME_MAX]);

/* What else runs on the child's terminal: how many processes there are
 * in its session besides the child itself. For a shell those are its
 * jobs, the one in front, those in the background and the stopped ones.
 * With one or more, name is that of the one the keyboard goes to, or of
 * the oldest when the keyboard goes to the child. Without /proc, all
 * that is known is whether the keyboard goes to another process than the
 * child: 1 then, with an empty name. */
int pty_others(const Pty *p, char name[PTY_NAME_MAX]);

/* Hangs up on the child, makes sure it is gone, and releases everything. */
void pty_close(Pty *p);

#endif

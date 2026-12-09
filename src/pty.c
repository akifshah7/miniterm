#include "pty.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include "util.h"

#define PENDING_LIMIT (1u << 20)

static int sigchld_pipe[2] = {-1, -1};

static void on_sigchld(int sig) {
    (void)sig;
    int saved = errno;
    if (write(sigchld_pipe[1], "", 1) < 0) {
        /* The pipe is full, so a wake-up is already on its way. */
    }
    errno = saved;
}

/* Close-on-exec always, non-blocking on request. */
static bool set_flags(int fd, bool nonblock) {
    int fl = fcntl(fd, F_GETFL);
    if (nonblock && (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) < 0)) {
        return false;
    }
    return fcntl(fd, F_SETFD, FD_CLOEXEC) == 0;
}

static bool watch_children(void) {
    if (sigchld_pipe[0] >= 0) {
        return true;
    }
    if (pipe(sigchld_pipe) < 0) {
        return false;
    }
    if (!set_flags(sigchld_pipe[0], true) || !set_flags(sigchld_pipe[1], true)) {
        return false;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_sigchld;
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&sa.sa_mask);
    return sigaction(SIGCHLD, &sa, NULL) == 0;
}

static void set_winsize(int fd, int cols, int rows, int width_px, int height_px) {
    struct winsize ws;
    memset(&ws, 0, sizeof ws);
    ws.ws_col = (unsigned short)cols;
    ws.ws_row = (unsigned short)rows;
    ws.ws_xpixel = (unsigned short)width_px;
    ws.ws_ypixel = (unsigned short)height_px;
    ioctl(fd, TIOCSWINSZ, &ws);
}

/* What the child tells the parent when it cannot get as far as running the
 * command: the step that failed and errno. */
typedef struct {
    int step;
    int error;
} SpawnFailure;

enum { STEP_TERMINAL, STEP_EXEC };

static void child_fail(int report_fd, int step) {
    SpawnFailure f = {step, errno};
    if (write(report_fd, &f, sizeof f) < 0) {
        /* The parent is gone; there is nobody to tell. */
    }
    _exit(127);
}

static void child_main(const char *slave_name, char *const argv[], const char *term,
                       int report_fd) {
    static const int reset[] = {SIGCHLD, SIGHUP, SIGINT, SIGQUIT, SIGTERM, SIGALRM, SIGPIPE};
    for (size_t i = 0; i < sizeof reset / sizeof reset[0]; i++) {
        signal(reset[i], SIG_DFL);
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);

    /* A new session, with the pseudo-terminal as its controlling terminal. */
    setsid();
    int slave = open(slave_name, O_RDWR);
    if (slave < 0 || ioctl(slave, TIOCSCTTY, 0) < 0) {
        child_fail(report_fd, STEP_TERMINAL);
    }
    dup2(slave, 0);
    dup2(slave, 1);
    dup2(slave, 2);
    if (slave > 2) {
        close(slave);
    }

    /* What is typed is UTF-8, and the kernel has to know: in a program
     * that leaves editing the line to it, Backspace then takes the whole
     * character off the line. Otherwise it takes the last byte, and the
     * rest of the character stays in what the program reads. */
    struct termios modes;
    if (tcgetattr(0, &modes) == 0) {
        modes.c_iflag |= IUTF8;
        tcsetattr(0, TCSANOW, &modes);
    }

    setenv("TERM", term, 1);
    unsetenv("COLUMNS");
    unsetenv("LINES");
    unsetenv("TERMCAP");

    execvp(argv[0], argv); /* closes report_fd, which is how the parent sees success */
    child_fail(report_fd, STEP_EXEC);
}

bool pty_spawn(Pty *p, char *const argv[], const char *term, int cols, int rows,
               int width_px, int height_px, char *error, size_t error_cap) {
    memset(p, 0, sizeof *p);
    p->fd = p->exit_fd = -1;
    int report[2] = {-1, -1};
    char *slave_name = NULL;

    int master = posix_openpt(O_RDWR | O_NOCTTY);
    if (master < 0 || grantpt(master) < 0 || unlockpt(master) < 0) {
        snprintf(error, error_cap, "cannot open a pseudo-terminal: %s", strerror(errno));
        goto fail;
    }
    const char *name = ptsname(master);
    if (!name || !set_flags(master, true) || !watch_children() || pipe(report) < 0 ||
        !set_flags(report[0], false) || !set_flags(report[1], false)) {
        snprintf(error, error_cap, "cannot set up the pseudo-terminal: %s", strerror(errno));
        goto fail;
    }
    slave_name = xstrdup(name);
    set_winsize(master, cols, rows, width_px, height_px);

    pid_t pid = fork();
    if (pid < 0) {
        snprintf(error, error_cap, "cannot start another process: %s", strerror(errno));
        goto fail;
    }
    if (pid == 0) {
        close(master);
        close(report[0]);
        child_main(slave_name, argv, term, report[1]);
    }
    free(slave_name);
    slave_name = NULL;

    /* Wait for the child to either run the command or say why it cannot. */
    close(report[1]);
    report[1] = -1;
    SpawnFailure failure;
    ssize_t got;
    do {
        got = read(report[0], &failure, sizeof failure);
    } while (got < 0 && errno == EINTR);
    if (got == (ssize_t)sizeof failure) {
        waitpid(pid, NULL, 0);
        if (failure.step == STEP_EXEC) {
            snprintf(error, error_cap, "cannot run %s: %s", argv[0], strerror(failure.error));
        } else {
            snprintf(error, error_cap, "cannot give the command a terminal: %s",
                     strerror(failure.error));
        }
        goto fail;
    }
    close(report[0]);

    p->fd = master;
    p->exit_fd = sigchld_pipe[0];
    p->pid = pid;
    return true;

fail:
    free(slave_name);
    for (int i = 0; i < 2; i++) {
        if (report[i] >= 0) {
            close(report[i]);
        }
    }
    if (master >= 0) {
        close(master);
    }
    return false;
}

void pty_resize(Pty *p, int cols, int rows, int width_px, int height_px) {
    if (p->fd >= 0) {
        set_winsize(p->fd, cols, rows, width_px, height_px);
    }
}

long pty_read(Pty *p, uint8_t *buf, size_t cap) {
    for (;;) {
        ssize_t n = read(p->fd, buf, cap);
        if (n > 0) {
            return (long)n;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return 0;
        }
        return -1; /* EIO: every program on the other side has closed it */
    }
}

bool pty_flush(Pty *p) {
    if (p->pending_len == 0) {
        return false;
    }
    size_t done = 0;
    while (done < p->pending_len) {
        ssize_t n = write(p->fd, p->pending + done, p->pending_len - done);
        if (n > 0) {
            done += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else {
            done = p->pending_len; /* nobody is left to read it */
        }
    }
    p->pending_len -= done;
    memmove(p->pending, p->pending + done, p->pending_len);
    return p->pending_len > 0;
}

void pty_write(Pty *p, const char *data, size_t len) {
    if (p->fd < 0 || p->pending_len + len > PENDING_LIMIT) {
        return;
    }
    if (p->pending_len + len > p->pending_cap) {
        p->pending_cap = (p->pending_len + len) * 2;
        p->pending = xrealloc(p->pending, p->pending_cap);
    }
    memcpy(p->pending + p->pending_len, data, len);
    p->pending_len += len;
    pty_flush(p);
}

bool pty_check_exit(Pty *p) {
    char drain[64];
    while (read(p->exit_fd, drain, sizeof drain) > 0) {
    }
    if (!p->exited && p->pid > 0 && waitpid(p->pid, &p->status, WNOHANG) == p->pid) {
        p->exited = true;
    }
    return p->exited;
}

void pty_close(Pty *p) {
    if (p->fd >= 0) {
        close(p->fd); /* the kernel sends SIGHUP to whatever runs on the terminal */
        p->fd = -1;
    }
    if (p->pid > 0 && !p->exited) {
        kill(p->pid, SIGHUP);
        const struct timespec step = {0, 10 * 1000 * 1000};
        for (int i = 0; i < 50 && !pty_check_exit(p); i++) {
            nanosleep(&step, NULL);
        }
        if (!p->exited) {
            kill(p->pid, SIGKILL);
            waitpid(p->pid, &p->status, 0);
            p->exited = true;
        }
    }
    free(p->pending);
    p->pending = NULL;
    p->pending_len = p->pending_cap = 0;
}

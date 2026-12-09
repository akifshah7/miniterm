#include "pty.h"

#include <ctype.h>
#include <dirent.h>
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

extern char **environ;

/* The environment the command gets: this program's, with TERM set and
 * without the variables that would tell it a size or a terminal
 * description of some other terminal. Made before the child exists and
 * for the caller to free; the strings in it are not copies, except the
 * first, which is TERM. */
static char **child_environment(const char *term) {
    static const char *const dropped[] = {"TERM=", "COLUMNS=", "LINES=", "TERMCAP="};
    size_t count = 0;
    while (environ && environ[count]) {
        count++;
    }
    char **env = xmalloc((count + 2) * sizeof *env);
    size_t n = 0;
    env[n] = xmalloc(strlen(term) + sizeof "TERM=");
    sprintf(env[n++], "TERM=%s", term);
    for (size_t i = 0; i < count; i++) {
        bool keep = true;
        for (size_t d = 0; d < sizeof dropped / sizeof dropped[0]; d++) {
            if (strncmp(environ[i], dropped[d], strlen(dropped[d])) == 0) {
                keep = false;
            }
        }
        if (keep) {
            env[n++] = environ[i];
        }
    }
    env[n] = NULL;
    return env;
}

/* The child's side. This process may have had other threads when it was
 * copied, any of which may have been in the middle of allocating memory,
 * so nothing here allocates: what the child needs was made ready before. */
static void child_main(const char *slave_name, char *const argv[], char **env, int report_fd) {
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

    environ = env;
    execvp(argv[0], argv); /* closes report_fd, which is how the parent sees success */
    child_fail(report_fd, STEP_EXEC);
}

bool pty_spawn(Pty *p, char *const argv[], const char *term, int cols, int rows,
               int width_px, int height_px, char *error, size_t error_cap) {
    memset(p, 0, sizeof *p);
    p->fd = p->exit_fd = -1;
    int report[2] = {-1, -1};
    char *slave_name = NULL;
    char **env = NULL;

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
    env = child_environment(term);
    set_winsize(master, cols, rows, width_px, height_px);

    pid_t pid = fork();
    if (pid < 0) {
        snprintf(error, error_cap, "cannot start another process: %s", strerror(errno));
        goto fail;
    }
    if (pid == 0) {
        close(master);
        close(report[0]);
        child_main(slave_name, argv, env, report[1]);
    }
    free(slave_name);
    slave_name = NULL;
    free(env[0]);
    free(env);
    env = NULL;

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
    if (env) {
        free(env[0]);
        free(env);
    }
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

/* What /proc/PID/stat says of a process. */
typedef struct {
    char name[PTY_NAME_MAX];
    char state;
    long group, session;
    long front; /* the group its terminal's keyboard goes to */
} Process;

static bool read_process(long pid, Process *out) {
    char path[64], text[512];
    snprintf(path, sizeof path, "/proc/%ld/stat", pid);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return false;
    }
    ssize_t n = read(fd, text, sizeof text - 1);
    close(fd);
    if (n <= 0) {
        return false;
    }
    text[n] = '\0';
    /* "PID (NAME) STATE PARENT GROUP SESSION TERMINAL FRONT ...". The
     * name can have blanks and brackets of its own: it ends at the last
     * closing bracket. */
    char *name = strchr(text, '(');
    char *end = strrchr(text, ')');
    long parent, terminal;
    if (!name || !end || end < name ||
        sscanf(end + 1, " %c %ld %ld %ld %ld %ld", &out->state, &parent, &out->group,
               &out->session, &terminal, &out->front) != 6) {
        return false;
    }
    *end = '\0';
    snprintf(out->name, sizeof out->name, "%s", name + 1);
    return true;
}

bool pty_name(const Pty *p, char name[PTY_NAME_MAX]) {
    Process child;
    if (p->exited || p->pid <= 0 || !read_process(p->pid, &child) || child.state == 'Z') {
        return false;
    }
    memcpy(name, child.name, PTY_NAME_MAX);
    return true;
}

int pty_others(const Pty *p, char name[PTY_NAME_MAX]) {
    name[0] = '\0';
    if (p->exited || p->pid <= 0) {
        return 0;
    }
    DIR *all = opendir("/proc");
    if (!all) {
        pid_t front = p->fd >= 0 ? tcgetpgrp(p->fd) : -1;
        return front > 0 && front != p->pid;
    }
    int count = 0;
    long named = 0;       /* whose name it is */
    bool in_front = false; /* and that the keyboard goes to it */
    struct dirent *entry;
    while ((entry = readdir(all)) != NULL) {
        if (!isdigit((unsigned char)entry->d_name[0])) {
            continue;
        }
        long pid = atol(entry->d_name);
        Process other;
        /* The child is its session's leader (pty_spawn), so the session
         * has the child's number. One that has exited and waits to be
         * asked about runs no more. */
        if (pid == p->pid || !read_process(pid, &other) || other.session != p->pid ||
            other.state == 'Z') {
            continue;
        }
        count++;
        bool front = pid == other.front;
        if (named == 0 || (front && !in_front) || (front == in_front && pid < named)) {
            named = pid;
            in_front = front;
            memcpy(name, other.name, PTY_NAME_MAX);
        }
    }
    closedir(all);
    return count;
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

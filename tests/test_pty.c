#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <time.h>

#include "pty.h"
#include "test.h"

static char seen[4096];
static size_t seen_len;

static long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

/* Collects the child's output until text shows up in it. Gives up after a
 * few seconds or when the child has closed the terminal. */
static bool wait_for(Pty *p, const char *text) {
    long deadline = now_ms() + 5000;
    while (!strstr(seen, text)) {
        long left = deadline - now_ms();
        if (left <= 0) {
            return false;
        }
        struct pollfd fd = {p->fd, POLLIN, 0};
        poll(&fd, 1, (int)left);
        long n = pty_read(p, (uint8_t *)seen + seen_len, sizeof seen - 1 - seen_len);
        if (n < 0) {
            return strstr(seen, text) != NULL;
        }
        seen_len += (size_t)n;
        seen[seen_len] = '\0';
    }
    return true;
}

static bool wait_for_exit(Pty *p) {
    long deadline = now_ms() + 5000;
    while (!pty_check_exit(p)) {
        long left = deadline - now_ms();
        if (left <= 0) {
            return false;
        }
        struct pollfd fd = {p->exit_fd, POLLIN, 0};
        poll(&fd, 1, (int)left);
    }
    return true;
}

static bool start(Pty *p, const char *script) {
    char *argv[] = {"/bin/sh", "-c", (char *)script, NULL};
    seen_len = 0;
    seen[0] = '\0';
    char error[256];
    return pty_spawn(p, argv, "dumb", 80, 24, 640, 384, error, sizeof error);
}

/* Far more input than the kernel will hold, written in one go while the
 * child is not reading yet. Nothing may be lost, and nothing may block: the
 * rest has to wait in our queue while the echo keeps being read. */
static void test_backlog(void) {
    enum { LINES = 4000, LINE = 80 };
    static char input[LINES * LINE + 1];
    for (int i = 0; i < LINES * LINE; i++) {
        input[i] = i % LINE == LINE - 1 ? '\n' : (char)('a' + i % 26);
    }
    input[LINES * LINE] = 0x04; /* Ctrl+D at the start of a line: end of input */

    Pty p;
    CHECK(start(&p, "sleep 1; echo bytes=$(wc -c)"));
    pty_write(&p, input, sizeof input);
    CHECK(p.pending_len > 0); /* otherwise this test is not testing the queue */

    char tail[64] = "";
    size_t tail_len = 0;
    long deadline = now_ms() + 20000;
    bool found = false;
    while (!found && now_ms() < deadline) {
        struct pollfd fd = {p.fd, (short)(POLLIN | (p.pending_len ? POLLOUT : 0)), 0};
        poll(&fd, 1, 100);
        pty_flush(&p);
        uint8_t buf[4096];
        long n;
        while (!found && (n = pty_read(&p, buf, sizeof buf)) > 0) {
            for (long i = 0; i < n; i++) {
                /* keep the last bytes of the output */
                if (tail_len == sizeof tail - 1) {
                    memmove(tail, tail + 1, --tail_len);
                }
                tail[tail_len++] = (char)buf[i];
                tail[tail_len] = '\0';
                found = found || strstr(tail, "bytes=320000\r\n") != NULL;
            }
        }
        if (n < 0) {
            break;
        }
    }
    CHECK(found);
    CHECK(p.pending_len == 0);
    CHECK(wait_for_exit(&p));
    pty_close(&p);
}

/* What runs on the terminal: the child's name, and the processes of its
 * session besides it. */
static void test_names(void) {
    Pty p;
    char name[PTY_NAME_MAX];

    /* A shell that waits for a line, with nothing else started. */
    CHECK(start(&p, "echo ready; read word; echo got=$word"));
    CHECK(wait_for(&p, "ready"));
    CHECK(pty_name(&p, name) && strcmp(name, "sh") == 0);
    strcpy(name, "x");
    CHECK(pty_others(&p, name) == 0 && name[0] == '\0');
    pty_write(&p, "abc\r", 4);
    CHECK(wait_for_exit(&p));
    /* Once it has exited there is nothing to name. */
    CHECK(!pty_name(&p, name) && pty_others(&p, name) == 0);
    pty_close(&p);

    /* The same with one program behind it and one that it waits for. The
     * keyboard goes to the shell's own group here, which is all three,
     * so the name is the older one's. */
    CHECK(start(&p, "sleep 31 & echo ready; cat; wait"));
    CHECK(wait_for(&p, "ready"));
    long deadline = now_ms() + 5000;
    while (pty_others(&p, name) < 2 && now_ms() < deadline) {
        poll(NULL, 0, 10);
    }
    CHECK(pty_others(&p, name) == 2 && strcmp(name, "sleep") == 0);
    CHECK(pty_name(&p, name) && strcmp(name, "sh") == 0);
    pty_close(&p);

    /* A child that has replaced itself is called what it is now. */
    CHECK(start(&p, "echo ready; exec cat"));
    CHECK(wait_for(&p, "ready"));
    deadline = now_ms() + 5000;
    while (!(pty_name(&p, name) && strcmp(name, "cat") == 0) && now_ms() < deadline) {
        poll(NULL, 0, 10);
    }
    CHECK(pty_name(&p, name) && strcmp(name, "cat") == 0);
    CHECK(pty_others(&p, name) == 0);
    pty_close(&p);
}

void test_pty(void) {
    Pty p;

    test_backlog();
    test_names();

    /* The child sees a terminal of the size we said, and our TERM. */
    CHECK(start(&p, "test -t 0 && test -t 1 && stty size && echo term=$TERM; exit 7"));
    CHECK(wait_for(&p, "term=dumb"));
    CHECK(strstr(seen, "24 80\r\n") != NULL);
    CHECK(wait_for_exit(&p));
    CHECK(WIFEXITED(p.status) && WEXITSTATUS(p.status) == 7);
    pty_close(&p);

    /* What we write arrives as keyboard input, and the terminal turns our
     * carriage return into the newline that ends the line. */
    CHECK(start(&p, "read word; echo got=$word"));
    pty_write(&p, "abc\r", 4);
    CHECK(wait_for(&p, "got=abc"));
    CHECK(wait_for_exit(&p));
    pty_close(&p);

    /* The terminal is told that input is UTF-8. Backspace (DEL) then rubs
     * out a whole character of two or three bytes: of "a", an e with an
     * accent, the euro sign and "x" with two of them after the euro sign,
     * the program reads a and x and no stray byte. */
    CHECK(start(&p, "stty -a | tr ' ;' '\\n\\n' | grep utf8; echo modes=$?"));
    CHECK(wait_for(&p, "modes=0"));
    CHECK(strstr(seen, "iutf8") != NULL && strstr(seen, "-iutf8") == NULL);
    CHECK(wait_for_exit(&p));
    pty_close(&p);
    CHECK(start(&p, "read word; printf '%s' \"$word\" | od -An -to1 | tr -d ' '; echo end"));
    pty_write(&p, "a\xc3\xa9\xe2\x82\xac\x7f\x7fx\r", 10);
    CHECK(wait_for(&p, "end"));
    CHECK(strstr(seen, "141170\r\n") != NULL); /* a and x, in octal as od writes them */
    CHECK(wait_for_exit(&p));
    pty_close(&p);

    /* A resize reaches the program in the foreground as SIGWINCH, and the
     * new size is there for it to read. */
    CHECK(start(&p, "trap 'stty size; exit 0' WINCH; echo ready; while :; do sleep 0.05; done"));
    CHECK(wait_for(&p, "ready"));
    pty_resize(&p, 100, 30, 800, 480);
    CHECK(wait_for(&p, "30 100"));
    CHECK(wait_for_exit(&p));
    pty_close(&p);

    /* Ctrl+C typed at the terminal interrupts the program. */
    CHECK(start(&p, "echo ready; exec sleep 30"));
    CHECK(wait_for(&p, "ready"));
    pty_write(&p, "\x03", 1);
    CHECK(wait_for_exit(&p));
    CHECK(WIFSIGNALED(p.status) && WTERMSIG(p.status) == SIGINT);
    pty_close(&p);

    /* Closing our side hangs up on a program that is still running. */
    CHECK(start(&p, "echo ready; exec sleep 30"));
    CHECK(wait_for(&p, "ready"));
    pid_t pid = p.pid;
    pty_close(&p);
    CHECK(p.exited && WIFSIGNALED(p.status) && WTERMSIG(p.status) == SIGHUP);
    CHECK(kill(pid, 0) < 0); /* gone and reaped */

    /* A command that cannot be run fails the spawn itself, with the reason,
     * and leaves nothing behind to clean up. */
    char error[256] = "";
    char *missing[] = {"/no/such/program", NULL};
    CHECK(!pty_spawn(&p, missing, "dumb", 80, 24, 0, 0, error, sizeof error));
    CHECK_STR(error, "cannot run /no/such/program: No such file or directory");
    CHECK(p.fd == -1 && p.pid == 0);

    char *not_a_program[] = {"/etc", NULL};
    CHECK(!pty_spawn(&p, not_a_program, "dumb", 80, 24, 0, 0, error, sizeof error));
    CHECK_STR(error, "cannot run /etc: Permission denied");
}

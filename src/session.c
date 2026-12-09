#include "session.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "util.h"

#define FIRST_LINE "miniterm session "
#define VERSION 1

/* ---- writing ---- */

static void end_record(SessionWriter *w) {
    if (ferror(w->f) || fflush(w->f) != 0) {
        w->error = errno ? errno : EIO;
    }
}

bool session_create(SessionWriter *w, const char *path, int cols, int rows) {
    w->error = 0;
    w->f = NULL;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) {
        return false;
    }
    w->f = fdopen(fd, "wb");
    if (!w->f) {
        int saved = errno;
        close(fd);
        errno = saved;
        return false;
    }
    fprintf(w->f, FIRST_LINE "%d\n", VERSION);
    session_write_size(w, 0, cols, rows);
    if (w->error) {
        int saved = w->error;
        fclose(w->f);
        w->f = NULL;
        errno = saved;
        return false;
    }
    return true;
}

void session_write_output(SessionWriter *w, uint64_t ms, const uint8_t *data, size_t len) {
    while (len > 0 && !w->error) {
        size_t n = len < SESSION_MAX_OUTPUT ? len : SESSION_MAX_OUTPUT;
        fprintf(w->f, "out %" PRIu64 " %zu\n", ms, n);
        fwrite(data, 1, n, w->f);
        fputc('\n', w->f);
        end_record(w);
        data += n;
        len -= n;
    }
}

void session_write_size(SessionWriter *w, uint64_t ms, int cols, int rows) {
    if (!w->error) {
        fprintf(w->f, "size %" PRIu64 " %d %d\n", ms, cols, rows);
        end_record(w);
    }
}

void session_write_give_up(SessionWriter *w, uint64_t ms) {
    if (!w->error) {
        fprintf(w->f, "give-up %" PRIu64 "\n", ms);
        end_record(w);
    }
}

bool session_close(SessionWriter *w) {
    if (!w->f) {
        return true;
    }
    if (fclose(w->f) != 0 && !w->error) {
        w->error = errno ? errno : EIO;
    }
    w->f = NULL;
    errno = w->error;
    return w->error == 0;
}

/* ---- reading ---- */

typedef enum { LINE_WHOLE, LINE_NONE, LINE_CUT, LINE_LONG } LineStatus;

/* Reads a line into buf without its newline. LINE_NONE: the file ended
 * before it began. LINE_CUT: the file ended before its newline. */
static LineStatus read_line(FILE *f, char *buf, size_t cap) {
    size_t len = 0;
    for (;;) {
        int c = getc(f);
        if (c == EOF) {
            buf[len] = '\0';
            return len == 0 ? LINE_NONE : LINE_CUT;
        }
        if (c == '\n') {
            buf[len] = '\0';
            return LINE_WHOLE;
        }
        if (len + 1 >= cap) {
            buf[len] = '\0';
            return LINE_LONG;
        }
        buf[len++] = (char)c;
    }
}

/* The next number of a record's line: digits only, after one space. */
static bool take_number(const char **at, uint64_t max, uint64_t *value) {
    const char *p = *at;
    if (*p != ' ' || p[1] < '0' || p[1] > '9') {
        return false;
    }
    uint64_t v = 0;
    for (p++; *p >= '0' && *p <= '9'; p++) {
        unsigned digit = (unsigned)(*p - '0');
        if (v > (max - digit) / 10) {
            return false;
        }
        v = v * 10 + digit;
    }
    *value = v;
    *at = p;
    return true;
}

bool session_open(SessionReader *r, const char *path) {
    memset(r, 0, sizeof *r);
    r->f = fopen(path, "rb");
    if (!r->f) {
        snprintf(r->error, sizeof r->error, "cannot read %s: %s", path, strerror(errno));
        return false;
    }
    r->path = path;
    char line[64];
    LineStatus st = read_line(r->f, line, sizeof line);
    const char *version = line + strlen(FIRST_LINE);
    if (st == LINE_NONE && ferror(r->f)) {
        snprintf(r->error, sizeof r->error, "cannot read %s: %s", path, strerror(errno));
    } else if (st != LINE_WHOLE || strncmp(line, FIRST_LINE, strlen(FIRST_LINE)) != 0 ||
               *version == '\0' || strspn(version, "0123456789") != strlen(version)) {
        snprintf(r->error, sizeof r->error,
                 "%s is not a session recorded with --record (it does not begin with "
                 "\"" FIRST_LINE "%d\")",
                 path, VERSION);
    } else if (strtol(version, NULL, 10) != VERSION) {
        snprintf(r->error, sizeof r->error,
                 "%s was recorded in session format %s; this miniterm reads format %d", path,
                 version, VERSION);
    } else {
        r->buf = xmalloc(SESSION_MAX_OUTPUT);
        return true;
    }
    fclose(r->f);
    r->f = NULL;
    return false;
}

static SessionStatus bad_record(SessionReader *r, const char *line) {
    /* The line may be anything; show a little of it, and only what prints. */
    char shown[32];
    size_t n = 0;
    for (; line[n] && n + 1 < sizeof shown; n++) {
        shown[n] = line[n] >= 0x20 && line[n] < 0x7f ? line[n] : '?';
    }
    shown[n] = '\0';
    snprintf(r->error, sizeof r->error,
             "%s: record %ld is not one this miniterm knows: \"%s\"%s", r->path,
             r->records + 1, shown, line[n] ? "..." : "");
    return SESSION_BAD;
}

SessionStatus session_read(SessionReader *r, SessionRecord *rec) {
    char line[64];
    memset(rec, 0, sizeof *rec);
    LineStatus st = read_line(r->f, line, sizeof line);
    if (st == LINE_NONE) {
        return SESSION_END;
    }
    if (st == LINE_CUT) {
        return SESSION_CUT;
    }
    if (st == LINE_LONG) {
        return bad_record(r, line);
    }

    const char *at = line;
    uint64_t a = 0, b = 0;
    if (strncmp(line, "out ", 4) == 0) {
        at += 3;
        if (!take_number(&at, UINT64_MAX, &rec->ms) ||
            !take_number(&at, SESSION_MAX_OUTPUT, &a) || *at != '\0') {
            return bad_record(r, line);
        }
        rec->kind = SESSION_OUTPUT;
        rec->data = r->buf;
        rec->len = fread(r->buf, 1, (size_t)a, r->f);
        if (rec->len < (size_t)a) {
            return SESSION_CUT;
        }
        int c = getc(r->f);
        if (c == EOF) {
            return SESSION_CUT;
        }
        if (c != '\n') {
            rec->len = 0;
            return bad_record(r, line);
        }
    } else if (strncmp(line, "size ", 5) == 0) {
        at += 4;
        if (!take_number(&at, UINT64_MAX, &rec->ms) ||
            !take_number(&at, SESSION_MAX_GRID, &a) ||
            !take_number(&at, SESSION_MAX_GRID, &b) || *at != '\0' || a < 1 || b < 1) {
            return bad_record(r, line);
        }
        rec->kind = SESSION_SIZE;
        rec->cols = (int)a;
        rec->rows = (int)b;
    } else if (strncmp(line, "give-up ", 8) == 0) {
        at += 7;
        if (!take_number(&at, UINT64_MAX, &rec->ms) || *at != '\0') {
            return bad_record(r, line);
        }
        rec->kind = SESSION_GIVE_UP;
    } else {
        return bad_record(r, line);
    }
    r->records++;
    return SESSION_RECORD;
}

void session_reader_close(SessionReader *r) {
    if (r->f) {
        fclose(r->f);
        r->f = NULL;
    }
    free(r->buf);
    r->buf = NULL;
}

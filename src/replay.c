#include "replay.h"

#include <inttypes.h>
#include <stdio.h>

#include "session.h"

ReplayResult replay_file(const char *path, const ReplayStop *stop, Term *t, ReplayEnd *end,
                         char *error, size_t error_cap) {
    static const ReplayStop nowhere = {false, 0, false, 0};
    SessionReader r;
    SessionRecord rec;
    ReplayEnd at = {false, 0, 0};
    if (!stop) {
        stop = &nowhere;
    }
    if (!session_open(&r, path)) {
        snprintf(error, error_cap, "%s", r.error);
        return REPLAY_FAILED;
    }
    SessionStatus st = session_read(&r, &rec);
    if (st == SESSION_BAD) {
        snprintf(error, error_cap, "%s", r.error);
    } else if (st != SESSION_RECORD) {
        snprintf(error, error_cap, "%s ends before the size of its terminal: nothing was "
                                   "recorded",
                 path);
    } else if (rec.kind != SESSION_SIZE) {
        snprintf(error, error_cap, "%s: the first record is not the size of the terminal", path);
    }
    if (st != SESSION_RECORD || rec.kind != SESSION_SIZE) {
        session_reader_close(&r);
        return REPLAY_FAILED;
    }

    term_init(t, rec.cols, rec.rows);
    /* Counting begins at the stop by time, or here when there is none. */
    bool counting = stop->counted && !stop->timed;
    uint64_t left = stop->counted ? stop->bytes : 0;
    for (;;) {
        if (counting && left == 0) {
            at.stopped = true;
            break;
        }
        st = session_read(&r, &rec);
        if (st != SESSION_RECORD && st != SESSION_CUT) {
            break;
        }
        /* A record the file ends in has its time if its own line is whole;
         * if not, there is no telling when it was, and the file is cut
         * short where the replay got to. */
        if (!counting && stop->timed && rec.ms > stop->until_ms) {
            if (left == 0) {
                at.stopped = true;
                break;
            }
            counting = true;
        }
        if (st == SESSION_RECORD || rec.len > 0) {
            at.last_ms = rec.ms;
        }
        switch (rec.kind) {
        case SESSION_OUTPUT: {
            size_t give = counting && rec.len > left ? (size_t)left : rec.len;
            if (give > 0) {
                term_feed(t, rec.data, give);
            }
            if (counting) {
                left -= give;
            }
            break;
        }
        case SESSION_SIZE:
            if (st == SESSION_RECORD) {
                term_resize(t, rec.cols, rec.rows);
            }
            break;
        case SESSION_GIVE_UP:
            if (st == SESSION_RECORD) {
                term_give_up_string(t);
            }
            break;
        }
        if (counting && left == 0) {
            /* The last of the bytes: what is left of this record, and
             * whether the file has all of it, is not looked at. */
            at.stopped = true;
            break;
        }
        if (st == SESSION_CUT) {
            break;
        }
    }
    at.bytes_left = left;
    ReplayResult result = REPLAY_WHOLE;
    if (end) {
        *end = at;
    }
    if (at.stopped) {
        /* Whatever the file is like from here on was not asked for. */
    } else if (st == SESSION_CUT) {
        snprintf(error, error_cap,
                 "%s ends in the middle of record %ld: the recording was cut short, and the "
                 "screen is as far as it goes",
                 path, r.records + 1);
        result = REPLAY_CUT;
    } else if (st == SESSION_BAD) {
        snprintf(error, error_cap, "%s", r.error);
        term_free(t);
        result = REPLAY_FAILED;
    }
    session_reader_close(&r);
    return result;
}

/* "12.500": a time as --until takes it. */
static const char *seconds(uint64_t ms, char buf[32]) {
    snprintf(buf, 32, "%" PRIu64 ".%03d", ms / 1000, (int)(ms % 1000));
    return buf;
}

int replay_run(const char *path, const ReplayStop *stop) {
    Term t;
    ReplayEnd end;
    char error[640], buf[32];
    ReplayResult result = replay_file(path, stop, &t, &end, error, sizeof error);
    if (result != REPLAY_FAILED) {
        screen_write_text(&t.screen, stdout);
        term_free(&t);
        if (fflush(stdout) != 0) {
            perror("miniterm: cannot print the screen");
            return 1;
        }
    }
    if (result != REPLAY_WHOLE) {
        fprintf(stderr, "miniterm: %s\n", error);
        return 1;
    }
    /* The recording ended before the stop: the screen is the last one,
     * and whoever is closing in on a moment is told how far it goes. */
    if (stop && !end.stopped) {
        uint64_t had = stop->counted ? stop->bytes - end.bytes_left : 0;
        const char *last = "this is its last screen";
        if (stop->counted && had > 0 && stop->timed) {
            fprintf(stderr, "miniterm: %s has only %" PRIu64 " bytes of output after %s "
                            "seconds: %s\n",
                    path, had, seconds(stop->until_ms, buf), last);
        } else if (stop->counted && had > 0) {
            fprintf(stderr, "miniterm: %s has only %" PRIu64 " bytes of output: %s\n", path, had,
                    last);
        } else if (stop->counted && !stop->timed) {
            fprintf(stderr, "miniterm: %s has no output: %s\n", path, last);
        } else if ((stop->counted && stop->bytes > 0) || stop->until_ms > end.last_ms) {
            fprintf(stderr, "miniterm: %s has nothing after %s seconds: %s\n", path,
                    seconds(end.last_ms, buf), last);
        }
    }
    return 0;
}

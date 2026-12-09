#include <errno.h>
#include <stdlib.h>

#include "replay.h"
#include "session.h"
#include "test.h"
#include "util.h"

/*
 * Recording and replaying, without a window: a terminal is given output,
 * sizes and given-up strings while the same is written to a session file,
 * and the file, replayed, must leave a second terminal in exactly the
 * state of the first (test_term_state). Then the file is cut short at
 * every byte, and files that are not recordings are turned away.
 */

#define PATH "scratch/unit-test.session"

typedef struct {
    SessionKind kind;
    const char *data; /* SESSION_OUTPUT */
    size_t len;
    int cols, rows;   /* SESSION_SIZE */
} Step;

#define OUT(text) {SESSION_OUTPUT, text, sizeof text - 1, 0, 0}
#define SIZE(cols, rows) {SESSION_SIZE, NULL, 0, cols, rows}
#define GIVE_UP {SESSION_GIVE_UP, NULL, 0, 0, 0}

/* A session with everything in it that a recording can hold, and output
 * chosen to be awkward for the file: lines that look like records, the
 * bytes 0 and 255, a newline at each end, an escape sequence and a
 * character that are cut in two by the reads. */
static const Step session[] = {
    OUT("$ one\r\ntwo\r\n"),
    OUT("\nout 3 4\r\nsize 0 5 5\r\ngive-up 1\r\n"),
    OUT("a\0b\xff\xfe" "c\r\n"),
    OUT("\x1b[3"),
    OUT("1;44mred on blue\x1b[0m caf\xc3"),
    OUT("\xa9\r\n"),
    SIZE(12, 4),
    OUT("a line that is longer than the twelve columns and wraps\r\n"),
    OUT("1\r\n2\r\n3\r\n4\r\n5\r\n\x1b[2;3r\x1b[7mrev\x1b[s"),
    /* A title that never ends swallows what follows until it is given up. */
    OUT("\x1b]0;a title that never en"),
    OUT("ds, swallowed"),
    GIVE_UP,
    OUT("shown\n"),
    SIZE(30, 6),
    OUT("\x1b]2;kept title\x07\x1b[22;0t\x1b[?1049h\x1b[2J\x1b[3;5Hon the other screen"),
    SIZE(25, 5),
    OUT("\x1b[1;1H\xe4\xb8\xad\xe6\x96\x87 e\xcc\x81\n"),
};
#define STEPS (sizeof session / sizeof session[0])
#define FIRST_COLS 20
#define FIRST_ROWS 5

static void apply(Term *t, const Step *step, size_t len) {
    switch (step->kind) {
    case SESSION_OUTPUT:
        term_feed(t, (const uint8_t *)step->data, len);
        break;
    case SESSION_SIZE:
        term_resize(t, step->cols, step->rows);
        break;
    case SESSION_GIVE_UP:
        term_give_up_string(t);
        break;
    }
}

/* The state of a terminal that was given the first `whole` steps and then
 * the first `partial` bytes of the next one's output. */
static char *state_after_steps(size_t whole, size_t partial) {
    Term t;
    term_init(&t, FIRST_COLS, FIRST_ROWS);
    for (size_t i = 0; i < whole; i++) {
        apply(&t, &session[i], session[i].len);
    }
    if (partial > 0) {
        apply(&t, &session[whole], partial);
    }
    char *state = test_term_state(&t);
    term_free(&t);
    return state;
}

static char *read_whole(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    *len = 0;
    if (!f) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    char *data = xmalloc((size_t)size + 1);
    *len = fread(data, 1, (size_t)size, f);
    fclose(f);
    return data;
}

static void write_whole(const char *path, const char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f) {
        fwrite(data, 1, len, f);
        fclose(f);
    }
}

/* Replays a file and returns the terminal's state, or NULL if there is
 * no terminal. */
static char *replayed_to(const char *path, const ReplayStop *stop, ReplayResult *result,
                         ReplayEnd *end, char *error, size_t error_cap) {
    Term t;
    error[0] = '\0';
    *result = replay_file(path, stop, &t, end, error, error_cap);
    if (*result == REPLAY_FAILED) {
        return NULL;
    }
    char *state = test_term_state(&t);
    term_free(&t);
    return state;
}

static char *replayed(const char *path, ReplayResult *result, char *error, size_t error_cap) {
    return replayed_to(path, NULL, result, NULL, error, error_cap);
}

static char *replayed_until(const char *path, uint64_t until_ms, ReplayResult *result,
                            ReplayEnd *end, char *error, size_t error_cap) {
    ReplayStop stop = {true, until_ms, false, 0};
    return replayed_to(path, &stop, result, end, error, error_cap);
}

/* The state of a terminal that was given the first `whole` steps and then
 * went on for `bytes` bytes of output: every step up to the last of those
 * bytes, the output it is in as far as it, and no step after it. *left is
 * how many of the bytes the session did not have. */
static char *state_after_bytes(size_t whole, uint64_t bytes, uint64_t *left) {
    Term t;
    term_init(&t, FIRST_COLS, FIRST_ROWS);
    for (size_t i = 0; i < whole; i++) {
        apply(&t, &session[i], session[i].len);
    }
    for (size_t i = whole; i < STEPS && bytes > 0; i++) {
        size_t give = session[i].len < bytes ? session[i].len : (size_t)bytes;
        apply(&t, &session[i], give);
        bytes -= give;
    }
    *left = bytes;
    char *state = test_term_state(&t);
    term_free(&t);
    return state;
}

/* Step i is recorded at this many milliseconds. */
static uint64_t step_ms(size_t i) {
    return 10 * (i + 1);
}

/* Writes the session; ends[i] is the length of the file after step i, and
 * *first the length before step 0. */
static void record_session(size_t *first, size_t ends[STEPS]) {
    SessionWriter w;
    CHECK(session_create(&w, PATH, FIRST_COLS, FIRST_ROWS));
    *first = (size_t)ftell(w.f);
    for (size_t i = 0; i < STEPS; i++) {
        const Step *step = &session[i];
        uint64_t ms = step_ms(i);
        switch (step->kind) {
        case SESSION_OUTPUT:
            session_write_output(&w, ms, (const uint8_t *)step->data, step->len);
            break;
        case SESSION_SIZE:
            session_write_size(&w, ms, step->cols, step->rows);
            break;
        case SESSION_GIVE_UP:
            session_write_give_up(&w, ms);
            break;
        }
        ends[i] = (size_t)ftell(w.f);
    }
    CHECK(session_close(&w));
}

/* The file gives back what was written, record by record. */
static void reads_back(void) {
    SessionReader r;
    SessionRecord rec;
    CHECK(session_open(&r, PATH));
    CHECK(session_read(&r, &rec) == SESSION_RECORD && rec.kind == SESSION_SIZE && rec.ms == 0 &&
          rec.cols == FIRST_COLS && rec.rows == FIRST_ROWS);
    for (size_t i = 0; i < STEPS; i++) {
        const Step *step = &session[i];
        CHECK(session_read(&r, &rec) == SESSION_RECORD);
        CHECK(rec.kind == step->kind && rec.ms == step_ms(i));
        if (step->kind == SESSION_OUTPUT) {
            CHECK(rec.len == step->len && memcmp(rec.data, step->data, step->len) == 0);
        } else if (step->kind == SESSION_SIZE) {
            CHECK(rec.cols == step->cols && rec.rows == step->rows);
        }
    }
    CHECK(session_read(&r, &rec) == SESSION_END);
    CHECK(r.records == (long)STEPS + 1);
    session_reader_close(&r);
}

/* More output at once than a record holds is written as two. */
static void splits_long_output(void) {
    size_t len = SESSION_MAX_OUTPUT + 5;
    uint8_t *big = xmalloc(len);
    for (size_t i = 0; i < len; i++) {
        big[i] = (uint8_t)(i * 7 + i / 251);
    }
    SessionWriter w;
    CHECK(session_create(&w, PATH, 3, 2));
    session_write_output(&w, 4, big, len);
    CHECK(session_close(&w));

    SessionReader r;
    SessionRecord rec;
    CHECK(session_open(&r, PATH));
    CHECK(session_read(&r, &rec) == SESSION_RECORD && rec.kind == SESSION_SIZE);
    CHECK(session_read(&r, &rec) == SESSION_RECORD && rec.kind == SESSION_OUTPUT &&
          rec.len == SESSION_MAX_OUTPUT && memcmp(rec.data, big, rec.len) == 0);
    CHECK(session_read(&r, &rec) == SESSION_RECORD && rec.kind == SESSION_OUTPUT &&
          rec.len == 5 && memcmp(rec.data, big + SESSION_MAX_OUTPUT, 5) == 0);
    CHECK(session_read(&r, &rec) == SESSION_END);
    session_reader_close(&r);
    free(big);
}

/* Stopped part way, the replay has given the terminal the records up to
 * that time and no other: at the time of each record that record is the
 * last, and a millisecond before it the one before. */
static void stops_part_way(void) {
    int wrong_state = 0, wrong_end = 0;
    for (size_t i = 0; i < STEPS; i++) {
        for (int before = 0; before < 2; before++) {
            ReplayResult result;
            ReplayEnd end;
            char error[640];
            char *got = replayed_until(PATH, step_ms(i) - (uint64_t)before, &result, &end, error,
                                       sizeof error);
            size_t given = before ? i : i + 1;
            char *want = state_after_steps(given, 0);
            if (!got || strcmp(got, want) != 0) {
                if (wrong_state++ == 0) {
                    fprintf(stderr, "stopped at %d ms, the replay ends in:\n%s",
                            (int)step_ms(i) - before, got ? got : "(nothing)\n");
                }
            }
            /* Stopped, unless the record that was reached is the last. */
            wrong_end += result != REPLAY_WHOLE || end.stopped != (given < STEPS) ||
                         end.last_ms != (given == 0 ? 0 : step_ms(given - 1));
            free(got);
            free(want);
        }
    }
    CHECK(wrong_state == 0);
    CHECK(wrong_end == 0);

    /* At no time at all there is the terminal as it began, and long after
     * the last record the one the recording ends with. */
    ReplayResult result;
    ReplayEnd end;
    char error[640];
    char *got = replayed_until(PATH, 0, &result, &end, error, sizeof error);
    char *want = state_after_steps(0, 0);
    CHECK(result == REPLAY_WHOLE && end.stopped && end.last_ms == 0);
    CHECK(got != NULL && strcmp(got, want) == 0);
    free(got);
    free(want);
    got = replayed_until(PATH, 1000000, &result, &end, error, sizeof error);
    want = state_after_steps(STEPS, 0);
    CHECK(result == REPLAY_WHOLE && !end.stopped && end.last_ms == step_ms(STEPS - 1));
    CHECK(got != NULL && strcmp(got, want) == 0);
    free(got);
    free(want);
}

/* Stopped after a number of bytes of output, the terminal has been given
 * those and no more: every count from none to past the last byte, from
 * the start of the recording and from a stop by time before each of the
 * records. Most of these stops are inside a record, and some inside an
 * escape sequence or a character. */
static void stops_after_bytes(void) {
    uint64_t total = 0;
    for (size_t i = 0; i < STEPS; i++) {
        total += session[i].len;
    }
    int wrong_state = 0, wrong_end = 0, stops = 0;
    for (size_t whole = 0; whole <= STEPS; whole++) {
        for (uint64_t bytes = 0; bytes <= total + 2; bytes++) {
            /* Step `whole` is the first that is later than this. */
            ReplayStop stop = {whole > 0, whole > 0 ? step_ms(whole - 1) : 0, true, bytes};
            ReplayResult result;
            ReplayEnd end;
            char error[640];
            uint64_t left;
            char *got = replayed_to(PATH, &stop, &result, &end, error, sizeof error);
            char *want = state_after_bytes(whole, bytes, &left);
            if (!got || strcmp(got, want) != 0) {
                if (wrong_state++ == 0) {
                    fprintf(stderr, "%d bytes after step %d, the replay ends in:\n%s",
                            (int)bytes, (int)whole, got ? got : "(nothing)\n");
                }
            }
            /* It stopped where it was asked to unless the bytes ran out,
             * or there was no record left to stop before. */
            bool ran_out = left > 0 || (bytes == 0 && whole == STEPS);
            wrong_end += result != REPLAY_WHOLE || end.stopped == ran_out ||
                         end.bytes_left != left;
            free(got);
            free(want);
            stops++;
        }
    }
    CHECK(wrong_state == 0);
    CHECK(wrong_end == 0);
    CHECK(stops > 5000);
    printf("     a session of %d records, %d bytes of output: stopped after every number of\n"
           "     bytes from each of %d places, %d stops; %d ended in another state than a\n"
           "     terminal given just that much.\n",
           (int)STEPS, (int)total, (int)STEPS + 1, stops, wrong_state);
}

/* A replay that stops before the place where a file is cut short, or
 * where it has something that is no record, does not get there, and has
 * nothing to say about it. */
static void stops_before_damage(const char *file, size_t len, const size_t ends[STEPS]) {
    ReplayResult result;
    ReplayEnd end;
    char error[640];
    char *want = state_after_steps(3, 0);

    /* Cut inside the output of step 5 and inside the line of step 6. */
    size_t cuts[2] = {ends[5] - 2, ends[5] + 3};
    for (int i = 0; i < 2; i++) {
        write_whole(PATH, file, cuts[i]);
        char *got = replayed_until(PATH, step_ms(2), &result, &end, error, sizeof error);
        CHECK(result == REPLAY_WHOLE && end.stopped && got && strcmp(got, want) == 0);
        free(got);
        /* Asked to go on to the cut, it says so. */
        got = replayed_until(PATH, step_ms(6), &result, &end, error, sizeof error);
        CHECK(result == REPLAY_CUT && !end.stopped && strstr(error, "cut short") != NULL);
        free(got);
    }

    /* The file ends two bytes into the output of step 5, which comes
     * after that of step 4. A stop that needs no more bytes than are
     * there does not mind; one byte more and it does. */
    write_whole(PATH, file, ends[5] - 2);
    uint64_t there = session[4].len + 2;
    for (uint64_t bytes = there - 2; bytes <= there + 1; bytes++) {
        ReplayStop stop = {true, step_ms(3), true, bytes};
        uint64_t left;
        char *got = replayed_to(PATH, &stop, &result, &end, error, sizeof error);
        char *state = state_after_bytes(4, bytes < there ? bytes : there, &left);
        CHECK(got != NULL && strcmp(got, state) == 0);
        CHECK(result == (bytes <= there ? REPLAY_WHOLE : REPLAY_CUT));
        CHECK(end.stopped == (bytes <= there));
        free(got);
        free(state);
    }

    /* Something that is no record where step 4 was. */
    char *damaged = xmalloc(len + 1);
    memcpy(damaged, file, len);
    memcpy(damaged + ends[3], "xxx", 3);
    write_whole(PATH, damaged, len);
    char *got = replayed_until(PATH, step_ms(2), &result, &end, error, sizeof error);
    CHECK(result == REPLAY_WHOLE && end.stopped && got && strcmp(got, want) == 0);
    free(got);
    got = replayed_until(PATH, step_ms(4), &result, &end, error, sizeof error);
    CHECK(result == REPLAY_FAILED && got == NULL && strstr(error, "record 6 is not one") != NULL);
    free(got);
    /* The last byte before it is no further than a stop by bytes goes. */
    ReplayStop stop = {true, step_ms(2), true, session[3].len};
    got = replayed_to(PATH, &stop, &result, &end, error, sizeof error);
    CHECK(result == REPLAY_WHOLE && end.stopped && got != NULL);
    free(got);
    stop.bytes++;
    got = replayed_to(PATH, &stop, &result, &end, error, sizeof error);
    CHECK(result == REPLAY_FAILED && got == NULL);
    free(got);
    free(damaged);
    free(want);
}

/* Cut short after every byte, the file replays as far as it goes: the
 * records that are whole, and of a record of output the bytes that are
 * there. Only a cut between two records passes for a whole recording. */
static void cut_at_every_byte(const char *file, size_t len, size_t first,
                              const size_t ends[STEPS]) {
    int wrong_result = 0, wrong_state = 0, no_message = 0;
    for (size_t cut = 0; cut < len; cut++) {
        write_whole(PATH, file, cut);
        ReplayResult result;
        char error[640];
        char *got = replayed(PATH, &result, error, sizeof error);

        if (cut < first) {
            /* Not even the size of the terminal. */
            wrong_result += result != REPLAY_FAILED;
            no_message += error[0] == '\0';
            free(got);
            continue;
        }
        size_t whole = 0;
        while (whole < STEPS && ends[whole] <= cut) {
            whole++;
        }
        size_t start = whole == 0 ? first : ends[whole - 1];
        size_t partial = 0;
        if (cut > start && session[whole].kind == SESSION_OUTPUT) {
            /* The bytes of the output are the last of the record but for
             * the newline that ends it. */
            size_t data = ends[whole] - 1 - session[whole].len;
            partial = cut > data ? cut - data : 0;
            if (partial > session[whole].len) {
                partial = session[whole].len;
            }
        }
        char *want = state_after_steps(whole, partial);
        wrong_result += result != (cut == start ? REPLAY_WHOLE : REPLAY_CUT);
        no_message += result == REPLAY_CUT && !strstr(error, "cut short");
        if (!got || strcmp(got, want) != 0) {
            if (wrong_state++ == 0) {
                fprintf(stderr, "cut after byte %zu of %zu, the replay ends in:\n%s", cut, len,
                        got ? got : "(nothing)\n");
            }
        }
        free(got);
        free(want);
    }
    CHECK(wrong_result == 0);
    CHECK(wrong_state == 0);
    CHECK(no_message == 0);
}

/* Files that are not recordings, or not whole ones: no terminal, and a
 * message with this in it. */
static void turned_away(const char *contents, size_t len, const char *message) {
    write_whole(PATH, contents, len);
    ReplayResult result;
    char error[640];
    char *got = replayed(PATH, &result, error, sizeof error);
    checks_run++;
    if (result != REPLAY_FAILED || !strstr(error, message)) {
        checks_failed++;
        fprintf(stderr, "%s: a file that should be turned away with \"%s\" gave: %s\n",
                __FILE__, message, result == REPLAY_FAILED ? error : "a terminal");
    }
    free(got);
}
#define AWAY(contents, message) turned_away(contents, sizeof contents - 1, message)
#define HEAD "miniterm session 1\nsize 0 80 24\n"

void test_session(void) {
    size_t first, ends[STEPS], len;
    record_session(&first, ends);
    reads_back();

    /* Replayed, the file leaves a terminal as the one that was given the
     * same things directly. */
    char *live = state_after_steps(STEPS, 0);
    ReplayResult result;
    char error[640];
    char *again = replayed(PATH, &result, error, sizeof error);
    CHECK(result == REPLAY_WHOLE);
    CHECK(again != NULL && strcmp(again, live) == 0);
    /* The session did what it is there for: the string was given up, the
     * terminal ended on its other screen, at the last of four sizes. */
    CHECK(strstr(live, "shown") != NULL && strstr(live, "swallowed") == NULL);
    CHECK(strstr(live, "alternate 1 ") != NULL && strstr(live, "on the other screen") != NULL);
    CHECK(strstr(live, "title \"kept title\" put away 1:") != NULL);
    free(again);
    free(live);
    stops_part_way();
    stops_after_bytes();

    char *file = read_whole(PATH, &len);
    CHECK(file != NULL && len == ends[STEPS - 1]);
    if (file) {
        cut_at_every_byte(file, len, first, ends);
        stops_before_damage(file, len, ends);
    }
    free(file);

    splits_long_output();

    AWAY("", "is not a session recorded with --record");
    AWAY("hello\n", "is not a session recorded with --record");
    AWAY("miniterm session 1", "is not a session recorded with --record");
    AWAY("miniterm session one\nsize 0 80 24\n", "is not a session recorded with --record");
    AWAY("miniterm session 2\nsize 0 80 24\n",
         "was recorded in session format 2; this miniterm reads format 1");
    AWAY("miniterm session 1\n", "ends before the size of its terminal");
    AWAY("miniterm session 1\nout 0 1\nx\n", "the first record is not the size");
    AWAY("miniterm session 1\nsize 0 0 24\n", "record 1 is not one this miniterm knows");
    AWAY("miniterm session 1\nsize 0 80 1001\n", "record 1 is not one");
    AWAY("miniterm session 1\nsize 0 80\n", "record 1 is not one");
    AWAY(HEAD "size 5 80 24 7\n", "record 2 is not one this miniterm knows: \"size 5 80 24 7\"");
    AWAY(HEAD "size  5 80 24\n", "record 2 is not one");
    AWAY(HEAD "size 5 -80 24\n", "record 2 is not one");
    AWAY(HEAD "paint 5 3\n", "record 2 is not one this miniterm knows: \"paint 5 3\"");
    AWAY(HEAD "out 5 x\n", "record 2 is not one");
    AWAY(HEAD "out 5 1048577\n", "record 2 is not one");
    AWAY(HEAD "out 5 99999999999999999999999\n", "record 2 is not one");
    AWAY(HEAD "out 5 3\nabcd\n", "record 2 is not one");
    AWAY(HEAD "out 5 3\nabc\ngive-up 9 9\n", "record 3 is not one");
    AWAY(HEAD "give-up\n", "record 2 is not one");
    AWAY(HEAD "\x1b[31mnot a record\n", "\"?[31mnot a record\"");
    AWAY(HEAD "a line that goes on and on and on and on and on and on and on and on\n",
         "record 2 is not one this miniterm knows: \"a line that goes on and on and \"...");
    remove(PATH);

    Term t;
    CHECK(replay_file("scratch/no-such.session", NULL, &t, NULL, error, sizeof error) ==
          REPLAY_FAILED);
    CHECK(strstr(error, "cannot read scratch/no-such.session: No such file") != NULL);

    SessionWriter w;
    errno = 0;
    CHECK(!session_create(&w, "scratch/no-such-folder/x.session", 80, 24) && errno == ENOENT);
    CHECK(session_close(&w));
    /* A disk that is full. */
    errno = 0;
    CHECK(!session_create(&w, "/dev/full", 80, 24) && errno == ENOSPC);
}

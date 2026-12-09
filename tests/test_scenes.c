#include <glob.h>
#include <stdlib.h>

#include "term.h"
#include "test.h"
#include "util.h"

/*
 * The scenes of the codes-* scripts again, without a window. The fixture
 * that sends them to the terminal in the scripts (tests/e2e/fixtures/codes.sh)
 * can also write the same bytes to a pipe. For every scene:
 *
 *   - fed whole, the screen must be the one the script saved from the real
 *     window (the .expected files);
 *   - fed one byte at a time, and cut in two at every offset, the terminal
 *     must end in exactly the same state as when fed whole: every cell with
 *     its colours and attributes, the cursor, the scroll region, the saved
 *     cursor, the colours and attributes in force, the character REP
 *     would repeat, and the window's title with those put away;
 *   - where the script saves the window's title, that must be the title the
 *     terminal ends with.
 *
 * So wherever the shell's output happens to be cut into reads, each scene
 * comes out the same.
 */

#define MAX_SCENES 64

typedef struct {
    char label[128];      /* the row the script waits for */
    char text_stem[128];  /* codes-GROUP-NAME, of the screen text it saves */
    char cells_stem[128]; /* the same for the dump of the cells, if any */
    char title_stem[128]; /* and for the window's title, if it saves that */
} ScriptScene;

static char *read_stream(FILE *in, size_t *len) {
    size_t size = 4096;
    char *data = xmalloc(size);
    *len = 0;
    for (;;) {
        size_t n = fread(data + *len, 1, size - *len - 1, in);
        if (n == 0) {
            break;
        }
        *len += n;
        if (size - *len < 2) {
            size *= 2;
            data = xrealloc(data, size);
        }
    }
    data[*len] = '\0';
    return data;
}

static char *read_file(const char *path, size_t *len) {
    FILE *in = fopen(path, "rb");
    if (!in) {
        *len = 0;
        return NULL;
    }
    char *data = read_stream(in, len);
    fclose(in);
    return data;
}

/* "scratch/e2e/NAME.txt" -> "NAME" */
static void stem_of(const char *path, char *stem, size_t size) {
    const char *slash = strrchr(path, '/');
    snprintf(stem, size, "%s", slash ? slash + 1 : path);
    char *dot = strrchr(stem, '.');
    if (dot) {
        *dot = '\0';
    }
}

/* Reads what a script says about its window, its group of scenes and what
 * it saves for each. Returns the number of scenes. */
static int read_script(const char *path, int *cols, int *rows, char *group, size_t group_size,
                       ScriptScene *scenes) {
    size_t len;
    char *text = read_file(path, &len);
    int count = 0;
    *cols = 40;
    *rows = 10;
    group[0] = '\0';
    for (char *line = strtok(text, "\n"); line; line = strtok(NULL, "\n")) {
        static const char run[] = "line sh tests/e2e/fixtures/codes.sh ";
        if (sscanf(line, "# window: %dx%d", cols, rows) == 2) {
            continue;
        }
        if (strncmp(line, run, sizeof run - 1) == 0) {
            snprintf(group, group_size, "%s", line + sizeof run - 1);
        } else if (strncmp(line, "expect-row ", 11) == 0 && strcmp(line + 11, "$") != 0 &&
                   count < MAX_SCENES) {
            memset(&scenes[count], 0, sizeof scenes[count]);
            snprintf(scenes[count].label, sizeof scenes[count].label, "%s", line + 11);
            count++;
        } else if (strncmp(line, "text ", 5) == 0 && count > 0) {
            stem_of(line + 5, scenes[count - 1].text_stem, sizeof scenes[count - 1].text_stem);
        } else if (strncmp(line, "cells ", 6) == 0 && count > 0) {
            stem_of(line + 6, scenes[count - 1].cells_stem, sizeof scenes[count - 1].cells_stem);
        } else if (strncmp(line, "title ", 6) == 0 && count > 0) {
            stem_of(line + 6, scenes[count - 1].title_stem, sizeof scenes[count - 1].title_stem);
        }
    }
    free(text);
    return count;
}

/* Everything about a terminal that later output could depend on. */
char *test_term_state(const Term *t) {
    const Screen *s = &t->screen;
    char *buf = NULL;
    size_t len = 0;
    FILE *out = open_memstream(&buf, &len);
    fprintf(out, "cursor %d,%d wrap %d addressed %d region %d-%d saved %d,%d wrap %d skipped %lu\n",
            s->cx, s->cy, s->wrap_pending, s->addressed, s->top, s->bottom, s->saved_cx,
            s->saved_cy, s->saved_wrap_pending, t->skipped_sequences);
    fprintf(out, "last printed %04x repeat %d\n", (unsigned)(t->can_repeat ? t->last_printed : 0),
            t->can_repeat);
    fprintf(out, "pen %08x %08x %02x saved %08x %08x %02x\n", (unsigned)s->pen.fg,
            (unsigned)s->pen.bg, (unsigned)s->pen.attrs, (unsigned)s->saved_pen.fg,
            (unsigned)s->saved_pen.bg, (unsigned)s->saved_pen.attrs);
    fprintf(out, "sets %d %d in use %d saved %d %d in use %d\n", s->charsets.g[0],
            s->charsets.g[1], s->charsets.in_use, s->saved_charsets.g[0], s->saved_charsets.g[1],
            s->saved_charsets.in_use);
    for (int y = 0; y < s->rows; y++) {
        fprintf(out, "%d", s->lines[y].wrapped);
    }
    fputc('\n', out);
    /* What scrolled off the top: the cells of every kept line. */
    for (int i = 0; i < s->scrollback_count; i++) {
        const SavedLine *kept = screen_kept_line(s, i);
        fprintf(out, "kept %d wrapped %d:", i, kept->wrapped);
        for (int x = 0; x < kept->len; x++) {
            const Cell *c = &kept->cells[x];
            fprintf(out, " %x/%x/%x/%x", (unsigned)c->ch, (unsigned)c->style.fg,
                    (unsigned)c->style.bg, (unsigned)c->style.attrs);
            for (int i = 0; i < CELL_MARKS; i++) {
                fprintf(out, "+%x", (unsigned)c->marks[i]);
            }
        }
        fputc('\n', out);
    }
    screen_write_text(s, out);
    /* Blank cells are told apart by their background here, which the text
     * does not show. */
    screen_write_cells(s, out);
    /* Which screen that was, the one put aside, and the modes. */
    fprintf(out, "alternate %d cursor hidden %d application cursor keys %d paste %d\n", t->alt,
            s->cursor_hidden, t->app_cursor_keys, t->bracketed_paste);
    fprintf(out, "other saved %d,%d sets %d %d in use %d kept %d\n", t->other.saved_cx,
            t->other.saved_cy, t->other.saved_charsets.g[0], t->other.saved_charsets.g[1],
            t->other.saved_charsets.in_use, t->other.scrollback_count);
    screen_write_cells(&t->other, out);
    fprintf(out, "title \"%s\" put away %d:", t->title, t->saved_title_count);
    for (int i = 0; i < t->saved_title_count; i++) {
        fprintf(out, " \"%s\"", t->saved_titles[i]);
    }
    fputc('\n', out);
    fclose(out);
    return buf;
}

/* The state after the bytes arrived in pieces of the given length; *feeds
 * is how many pieces that made. */
static char *state_after(const uint8_t *bytes, size_t len, size_t piece, int cols, int rows,
                         size_t *feeds) {
    Term t;
    term_init(&t, cols, rows);
    *feeds = 0;
    for (size_t at = 0; at < len; at += piece) {
        term_feed(&t, bytes + at, len - at < piece ? len - at : piece);
        (*feeds)++;
    }
    char *result = test_term_state(&t);
    term_free(&t);
    return result;
}

/* What screen_write_text or another writer puts out must be the file. */
static bool same_as_file(const Term *t, void (*write)(const Screen *, FILE *), const char *stem) {
    char path[256], *saved = NULL, *expected;
    size_t saved_len = 0, expected_len;
    FILE *out = open_memstream(&saved, &saved_len);
    write(&t->screen, out);
    fclose(out);
    snprintf(path, sizeof path, "tests/e2e/%s.expected", stem);
    expected = read_file(path, &expected_len);
    bool same = expected && expected_len == saved_len && memcmp(expected, saved, saved_len) == 0;
    if (!same) {
        fprintf(stderr, "%s is not what the terminal shows when fed the scene:\n%s", path, saved);
    }
    free(saved);
    free(expected);
    return same;
}

/* The title a script saves is the window's, which goes by the program's
 * own name while the terminal has no title for it. */
static bool title_as_file(const Term *t, const char *stem) {
    char path[256], title[TERM_TITLE_MAX + 1];
    size_t expected_len;
    snprintf(title, sizeof title, "%s\n", t->title[0] ? t->title : "miniterm");
    snprintf(path, sizeof path, "tests/e2e/%s.expected", stem);
    char *expected = read_file(path, &expected_len);
    bool same = expected && strcmp(expected, title) == 0;
    if (!same) {
        fprintf(stderr, "%s is not the title the terminal has when fed the scene: %s", path,
                title);
    }
    free(expected);
    return same;
}

static int scenes_run, scenes_with_cells, scenes_with_title;
/* Totals over all scenes, for the report. */
static size_t total_bytes, total_single_feeds, total_cuts, total_piece_lengths, total_differ;

static void run_scene(const char *group, const char *name, const uint8_t *bytes, size_t len,
                      int cols, int rows, const ScriptScene *scene) {
    Term t;
    term_init(&t, cols, rows);
    term_feed(&t, bytes, len);
    char *whole = test_term_state(&t);

    /* The script waits for the scene's name on a row of its own, so the
     * name is the start of that row. */
    CHECK(strncmp(scene->label, name, strlen(name)) == 0);
    CHECK(scene->text_stem[0] != '\0');
    CHECK(same_as_file(&t, screen_write_text, scene->text_stem));
    if (scene->cells_stem[0] != '\0') {
        CHECK(same_as_file(&t, screen_write_cells, scene->cells_stem));
        scenes_with_cells++;
    }
    if (scene->title_stem[0] != '\0') {
        CHECK(title_as_file(&t, scene->title_stem));
        scenes_with_title++;
    }
    term_free(&t);

    size_t single_feeds, feeds, cuts = 0, piece_lengths = 0;
    int differ = 0;
    char *single = state_after(bytes, len, 1, cols, rows, &single_feeds);
    if (strcmp(single, whole) != 0 && differ++ == 0) {
        fprintf(stderr, "scene \"%s\" differs when fed one byte at a time:\n%s", name, single);
    }
    free(single);
    CHECK(single_feeds == len);

    for (size_t cut = 1; cut < len; cut++) {
        Term two;
        term_init(&two, cols, rows);
        term_feed(&two, bytes, cut);
        term_feed(&two, bytes + cut, len - cut);
        char *split = test_term_state(&two);
        term_free(&two);
        if (strcmp(split, whole) != 0 && differ++ == 0) {
            fprintf(stderr, "scene \"%s\" differs when cut after byte %zu of %zu:\n%s", name, cut,
                    len, split);
        }
        free(split);
        cuts++;

        /* And in pieces of this length, for cuts in several places at once. */
        char *pieces = state_after(bytes, len, cut, cols, rows, &feeds);
        if (strcmp(pieces, whole) != 0 && differ++ == 0) {
            fprintf(stderr, "scene \"%s\" differs in pieces of %zu bytes:\n%s", name, cut, pieces);
        }
        free(pieces);
        piece_lengths++;
    }
    CHECK(differ == 0);
    /* A cut after every byte but the last, and every length of piece. */
    CHECK(len > 1 && cuts == len - 1 && piece_lengths == len - 1);
    free(whole);

    if (verbose) {
        if (scenes_run == 0) {
            printf("     %-8s %-22s %5s %12s %10s %13s %7s\n", "group", "scene", "bytes",
                   "byte by byte", "cut in two", "piece lengths", "differ");
        }
        printf("     %-8s %-22s %5zu %12zu %10zu %13zu %7d\n", group, name, len, single_feeds, cuts,
               piece_lengths, differ);
    }
    scenes_run++;
    total_bytes += len;
    total_single_feeds += single_feeds;
    total_cuts += cuts;
    total_piece_lengths += piece_lengths;
    total_differ += (size_t)differ;
}

static void run_script(const char *path) {
    static ScriptScene scenes[MAX_SCENES];
    char group[64], command[256];
    int cols, rows;
    int count = read_script(path, &cols, &rows, group, sizeof group, scenes);
    CHECK(count > 0 && group[0] != '\0');

    snprintf(command, sizeof command, "sh tests/e2e/fixtures/codes.sh %s bytes", group);
    FILE *in = popen(command, "r");
    CHECK(in != NULL);
    if (!in) {
        return;
    }
    size_t len;
    char *data = read_stream(in, &len);
    CHECK(pclose(in) == 0);

    /* name NUL bytes NUL, over and over */
    int found = 0;
    for (size_t at = 0; at < len;) {
        const char *name = data + at;
        at += strlen(name) + 1;
        const uint8_t *bytes = (const uint8_t *)data + at;
        size_t bytes_len = at < len ? strlen(data + at) : 0;
        at += bytes_len + 1;
        if (found < count) {
            run_scene(group, name, bytes, bytes_len, cols, rows, &scenes[found]);
        }
        found++;
    }
    /* Every scene the fixture has is one the script saves, and the other
     * way round. */
    if (found != count) {
        fprintf(stderr, "%s saves %d scenes, the fixture sends %d\n", path, count, found);
    }
    CHECK(found == count);
    free(data);
}

void test_scenes(void) {
    glob_t scripts;
    CHECK(glob("tests/e2e/codes-*.script", 0, NULL, &scripts) == 0);
    for (size_t i = 0; i < scripts.gl_pathc; i++) {
        run_script(scripts.gl_pathv[i]);
    }
    CHECK(scripts.gl_pathc >= 14);
    CHECK(scenes_run >= 83);
    CHECK(scenes_with_cells >= 15);
    CHECK(scenes_with_title >= 6);
    globfree(&scripts);
    printf("     %d scenes, %zu bytes: fed whole and compared with the saved screen; one byte at a\n"
           "     time (%zu feeds); cut in two at each of %zu places; in pieces of each of %zu\n"
           "     lengths. %zu of these runs ended differently from the whole feed.%s\n",
           scenes_run, total_bytes, total_single_feeds, total_cuts, total_piece_lengths,
           total_differ, verbose ? "" : " (-v lists the scenes)");
}

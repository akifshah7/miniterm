#ifndef MINITERM_TEST_H
#define MINITERM_TEST_H

#include <stdio.h>
#include <string.h>

#include "term.h"

extern int checks_run, checks_failed;
extern int verbose; /* the -v option: suites may print what they went through */

#define CHECK(cond)                                                              \
    do {                                                                         \
        checks_run++;                                                            \
        if (!(cond)) {                                                           \
            checks_failed++;                                                     \
            fprintf(stderr, "%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond);   \
        }                                                                        \
    } while (0)

#define CHECK_STR(actual, expected)                                              \
    do {                                                                         \
        const char *a_ = (actual), *e_ = (expected);                             \
        checks_run++;                                                            \
        if (strcmp(a_, e_) != 0) {                                               \
            checks_failed++;                                                     \
            fprintf(stderr, "%s:%d: FAILED: %s\n  expected: \"%s\"\n  actual:   \"%s\"\n", \
                    __FILE__, __LINE__, #actual, e_, a_);                        \
        }                                                                        \
    } while (0)

void test_parser(void);
void test_screen(void);
void test_term(void);
void test_select(void);
void test_search(void);
void test_url(void);
void test_scenes(void);
void test_font(void);
void test_boxes(void);
void test_wide(void);
void test_marks(void);
void test_render(void);
void test_png(void);
void test_input(void);
void test_pty(void);
void test_session(void);

/* Everything about a terminal that later output could depend on, as text
 * for the caller to free: two terminals with the same text are in the same
 * state (test_scenes.c). */
char *test_term_state(const Term *t);

#endif

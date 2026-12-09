#include "test.h"

int checks_run, checks_failed;
int verbose;

int main(int argc, char **argv) {
    verbose = argc > 1 && strcmp(argv[1], "-v") == 0;
    static const struct {
        const char *name;
        void (*run)(void);
    } suites[] = {
        {"parser", test_parser}, {"screen", test_screen}, {"term", test_term},
        {"scenes", test_scenes}, {"select", test_select}, {"search", test_search},
        {"url", test_url},       {"font", test_font},     {"boxes", test_boxes},
        {"wide", test_wide},     {"marks", test_marks},   {"render", test_render},
        {"png", test_png},       {"input", test_input},   {"pty", test_pty},
        {"session", test_session},
    };
    for (size_t i = 0; i < sizeof suites / sizeof suites[0]; i++) {
        int before = checks_failed;
        suites[i].run();
        printf("%-4s %s\n", checks_failed == before ? "ok" : "FAIL", suites[i].name);
    }
    printf("%d checks, %d failed\n", checks_run, checks_failed);
    return checks_failed ? 1 : 0;
}

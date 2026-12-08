#include "test.h"

int checks_run, checks_failed;

int main(void) {
    static const struct {
        const char *name;
        void (*run)(void);
    } suites[] = {
        {"parser", test_parser}, {"screen", test_screen}, {"term", test_term},
        {"font", test_font},     {"render", test_render}, {"png", test_png},
        {"input", test_input},   {"pty", test_pty},
    };
    for (size_t i = 0; i < sizeof suites / sizeof suites[0]; i++) {
        int before = checks_failed;
        suites[i].run();
        printf("%-4s %s\n", checks_failed == before ? "ok" : "FAIL", suites[i].name);
    }
    printf("%d checks, %d failed\n", checks_run, checks_failed);
    return checks_failed ? 1 : 0;
}

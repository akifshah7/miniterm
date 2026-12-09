/* Writes src/width_table.h: which characters take two cells and which take
 * none, as the C library on this machine has it. Shells and line editors
 * ask the C library (wcwidth) how far a character moves the cursor, and
 * miniterm has to agree with them, so the table is taken from there and
 * not from a list of its own.
 *
 *     make width-table
 *
 * The unit tests compare the table with the C library character by
 * character (tests/test_width.c); when they differ after an upgrade of the
 * C library, this makes them agree again. */
#include <gnu/libc-version.h>
#include <locale.h>
#include <stdio.h>
#include <wchar.h>

static void ranges(const char *name, int width) {
    int count = 0, start = -1;
    printf("static const Range %s[] = {", name);
    for (int cp = 0x20; cp <= 0x110000; cp++) {
        /* Characters the C library does not know (-1) count as one cell,
         * which is what a line editor makes of them too. */
        int w = cp == 0x110000 ? -2 : wcwidth((wchar_t)cp);
        if (w == width && start < 0) {
            start = cp;
        } else if (w != width && start >= 0) {
            printf("%s{0x%04X, 0x%04X},", count % 4 == 0 ? "\n    " : " ", (unsigned)start,
                   (unsigned)cp - 1);
            count++;
            start = -1;
        }
    }
    printf("\n};\n");
}

int main(void) {
    const char *locale = setlocale(LC_CTYPE, "C.UTF-8");
    if (!locale) {
        locale = setlocale(LC_CTYPE, "en_US.UTF-8");
    }
    if (!locale || wcwidth(0x4E2D) != 2) {
        fprintf(stderr, "width-table: no UTF-8 locale to ask the C library in\n");
        return 1;
    }
    printf("/* Made by tools/width-table.c (make width-table) from wcwidth() of the GNU C\n"
           " * library %s. Do not edit. Each pair is the first and last character of a\n"
           " * run. */\n\n",
           gnu_get_libc_version());
    printf("/* Two cells: East Asian wide and fullwidth characters, most emoji. */\n");
    ranges("wide", 2);
    printf("\n/* No cell: combining marks, joiners and other characters that only change\n"
           " * their neighbours. */\n");
    ranges("zero", 0);
    return 0;
}

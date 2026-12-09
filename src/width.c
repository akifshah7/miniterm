#include "width.h"

#include <stddef.h>

typedef struct {
    uint32_t first, last;
} Range;

#include "width_table.h"

static int in_ranges(uint32_t cp, const Range *ranges, size_t count) {
    size_t low = 0, high = count;
    while (low < high) {
        size_t mid = (low + high) / 2;
        if (cp > ranges[mid].last) {
            low = mid + 1;
        } else if (cp < ranges[mid].first) {
            high = mid;
        } else {
            return 1;
        }
    }
    return 0;
}

int char_width(uint32_t cp) {
    /* Nothing before the combining marks at U+0300 is wide or takes no
     * cell, and that is nearly all text there is. */
    if (cp < 0x300) {
        return 1;
    }
    if (in_ranges(cp, wide, sizeof wide / sizeof wide[0])) {
        return 2;
    }
    return in_ranges(cp, zero, sizeof zero / sizeof zero[0]) ? 0 : 1;
}

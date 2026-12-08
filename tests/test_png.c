#include <stdlib.h>
#include <zlib.h>

#include "png.h"
#include "test.h"

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* Writes a tiny picture and reads the file back by hand. */
void test_png(void) {
    const char *path = "scratch/unit-test.png";
    const uint32_t pixels[6] = {0xFF0000, 0x00FF00, 0x0000FF, 0x102030, 0x000000, 0xFFFFFF};
    CHECK(png_write(path, pixels, 3, 2));

    uint8_t file[256];
    FILE *f = fopen(path, "rb");
    CHECK(f != NULL);
    if (!f) {
        return;
    }
    size_t len = fread(file, 1, sizeof file, f);
    fclose(f);
    remove(path);

    CHECK(len > 57 && memcmp(file, "\x89PNG\r\n\x1a\n", 8) == 0);
    /* IHDR: length, type, 13 bytes, CRC. */
    CHECK(be32(file + 8) == 13 && memcmp(file + 12, "IHDR", 4) == 0);
    CHECK(be32(file + 16) == 3 && be32(file + 20) == 2);
    CHECK(file[24] == 8 && file[25] == 2);
    CHECK(be32(file + 29) == crc32(0, file + 12, 17));
    /* IDAT: the pixels, deflated, one filter byte per row. */
    uint32_t idat_len = be32(file + 33);
    CHECK(memcmp(file + 37, "IDAT", 4) == 0 && 41 + idat_len + 4 + 12 == len);
    uint8_t raw[64];
    uLongf raw_len = sizeof raw;
    CHECK(uncompress(raw, &raw_len, file + 41, idat_len) == Z_OK && raw_len == 20);
    const uint8_t expected[20] = {0, 0xFF, 0, 0, 0, 0xFF, 0, 0, 0, 0xFF,
                                  0, 0x10, 0x20, 0x30, 0, 0, 0, 0xFF, 0xFF, 0xFF};
    CHECK(memcmp(raw, expected, sizeof expected) == 0);
    CHECK(be32(file + 41 + idat_len) == crc32(0, file + 37, 4 + idat_len));
    CHECK(memcmp(file + len - 8, "IEND", 4) == 0);

    CHECK(!png_write("scratch/no-such-folder/x.png", pixels, 3, 2));
}

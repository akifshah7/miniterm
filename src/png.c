#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "util.h"

static void put_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static bool write_chunk(FILE *f, const char type[4], const uint8_t *data, size_t len) {
    uint8_t word[4];
    put_u32(word, (uint32_t)len);
    uLong crc = crc32(0L, (const Bytef *)type, 4);
    if (len > 0) {
        crc = crc32(crc, data, (uInt)len);
    }
    bool ok = fwrite(word, 1, 4, f) == 4 && fwrite(type, 1, 4, f) == 4 &&
              (len == 0 || fwrite(data, 1, len, f) == len);
    put_u32(word, (uint32_t)crc);
    return ok && fwrite(word, 1, 4, f) == 4;
}

bool png_write(const char *path, const uint32_t *pixels, int width, int height) {
    static const uint8_t signature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};

    /* Each scanline is a filter byte (0: none) followed by RGB triples. */
    size_t stride = 1 + (size_t)width * 3;
    size_t raw_len = stride * (size_t)height;
    uint8_t *raw = xmalloc(raw_len);
    for (int y = 0; y < height; y++) {
        uint8_t *out = raw + stride * (size_t)y;
        const uint32_t *in = pixels + (size_t)width * (size_t)y;
        *out++ = 0;
        for (int x = 0; x < width; x++) {
            *out++ = (uint8_t)(in[x] >> 16);
            *out++ = (uint8_t)(in[x] >> 8);
            *out++ = (uint8_t)in[x];
        }
    }

    uLongf packed_len = compressBound((uLong)raw_len);
    uint8_t *packed = xmalloc(packed_len);
    bool ok = compress2(packed, &packed_len, raw, (uLong)raw_len, 6) == Z_OK;
    free(raw);

    FILE *f = ok ? fopen(path, "wb") : NULL;
    if (!f) {
        free(packed);
        return false;
    }
    uint8_t header[13];
    put_u32(header, (uint32_t)width);
    put_u32(header + 4, (uint32_t)height);
    header[8] = 8;  /* bits per channel */
    header[9] = 2;  /* colour type: RGB */
    header[10] = 0; /* compression: deflate */
    header[11] = 0; /* filter method */
    header[12] = 0; /* not interlaced */
    ok = fwrite(signature, 1, sizeof signature, f) == sizeof signature &&
         write_chunk(f, "IHDR", header, sizeof header) &&
         write_chunk(f, "IDAT", packed, packed_len) &&
         write_chunk(f, "IEND", NULL, 0);
    free(packed);
    if (fclose(f) != 0) {
        ok = false;
    }
    return ok;
}

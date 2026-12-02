#define _POSIX_C_SOURCE 200809L
#include "internal.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint32_t be32(const uint8_t *src)
{
    uint32_t value;
    memcpy(&value, src, sizeof(value));
    return SDL_Swap32BE(value);
}

#define CHECK(x) do { if (!(x)) return __LINE__; } while (0)

static int check_png(const uint8_t *png, size_t size)
{
    const uint8_t ihdr[] = {0,0,0,2, 0,0,0,2, 8,6,0,0,0};
    const uint8_t scanlines[] = {0, 1,2,3,255, 40,50,60,255, 0, 70,80,90,255, 100,110,120,255};
    uint8_t stream[128];
    size_t used = 0;
    CHECK(size >= 8 && !memcmp(png, "\x89PNG\r\n\x1a\n", 8));
    for (size_t pos = 8; pos < size;) {
        CHECK(size - pos >= 12);
        uint32_t n = be32(png + pos);
        const uint8_t *tag = png + pos + 4, *data = tag + 4;
        CHECK(n <= size - pos - 12);
        CHECK(SDL_crc32(0, tag, 4u + (size_t)n) == be32(data + n));
        if (pos == 8) {
            CHECK(!memcmp(tag, "IHDR", 4) && n == sizeof(ihdr) && !memcmp(data, ihdr, n));
        } else if (!memcmp(tag, "IDAT", 4)) {
            CHECK(n <= sizeof(stream) - used);
            memcpy(stream + used, data, n);
            used += n;
        } else {
            CHECK(!memcmp(tag, "IEND", 4) && n == 0 && size - pos == 12);
        }
        pos += n + 12u;
    }
    CHECK(!memcmp(png + size - 8, "IEND", 4));
    CHECK(used >= 6 && stream[0] == 0x78 && stream[1] == 0x01);
    CHECK(be32(stream + used - 4) == UINT32_C(0x2f8c06d3)); /* Adler-32 of scanlines */
    size_t pos = 2, raw = 0;
    bool final;
    do {
        CHECK(used - 4 - pos >= 5 && stream[pos] <= 1);
        final = stream[pos] != 0;
        unsigned n = stream[pos + 1] | ((unsigned)stream[pos + 2] << 8);
        unsigned complement = stream[pos + 3] | ((unsigned)stream[pos + 4] << 8);
        pos += 5;
        CHECK(n + complement == 65535 && n <= used - 4 - pos && n <= sizeof(scanlines) - raw);
        CHECK(!memcmp(stream + pos, scanlines + raw, n));
        pos += n;
        raw += n;
    } while (!final);
    CHECK(pos == used - 4 && raw == sizeof(scanlines));
    return 0;
}

int test_capture(void)
{
    const uint8_t bgra[] = {3,2,1,0, 60,50,40,0, 9,9,9,9, 90,80,70,0, 120,110,100,0, 9,9,9,9};
    char path[] = "/tmp/nitrostack-capture-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    size_t size = 0;
    bool wrote = close(fd) == 0 && ns_write_capture(path, bgra, 2, 2, 12, true);
    uint8_t *png = wrote ? SDL_LoadFile(path, &size) : NULL;
    bool removed = SDL_RemovePath(path);
    int result = png && removed ? check_png(png, size) : __LINE__;
    SDL_free(png);
    return result;
}

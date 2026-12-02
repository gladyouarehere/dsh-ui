#include "internal.h"

#include <string.h>

static bool chunk(SDL_IOStream *out, const char tag[4], const uint8_t *data, uint32_t len)
{
    uint32_t crc = SDL_crc32(0, tag, 4);
    return SDL_WriteU32BE(out, len) && SDL_WriteIO(out, tag, 4) == 4 &&
           (!len || SDL_WriteIO(out, data, len) == len) &&
           SDL_WriteU32BE(out, SDL_crc32(crc, data, len));
}

/* Each IDAT carries one stored deflate block; only the first block in each
   scanline includes its filter byte. The zlib stream spans all IDAT chunks. */
static bool image_data(SDL_IOStream *out, const uint8_t *pixels, uint32_t width,
                       uint32_t height, uint32_t pitch, bool bgra)
{
    const uint8_t zlib_header[] = {0x78, 0x01};
    uint8_t block[5 + UINT16_MAX];
    uint64_t a = 1, b = 0;
    if (!chunk(out, "IDAT", zlib_header, sizeof(zlib_header))) return false;
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t *src = pixels + (size_t)y * pitch;
        for (uint32_t x = 0; x < width;) {
            uint32_t count = SDL_min(width - x, (UINT16_MAX - 1u) / 4u);
            uint16_t len = (uint16_t)(4 * count + (x == 0));
            block[0] = (uint8_t)(y + 1 == height && x + count == width);
            block[1] = (uint8_t)len;
            block[2] = (uint8_t)(len >> 8);
            block[3] = (uint8_t)~block[1];
            block[4] = (uint8_t)~block[2];
            uint8_t *dst = block + 5;
            if (x == 0) *dst++ = 0;
            for (uint32_t i = 0; i < count; ++i, src += 4, dst += 4) {
                dst[0] = src[bgra ? 2 : 0];
                dst[1] = src[1];
                dst[2] = src[bgra ? 0 : 2];
                dst[3] = 255; /* The composed SDR window is opaque. */
            }
            for (size_t i = 5; i < (size_t)len + 5; ++i) {
                a += block[i];
                b += a;
            }
            a %= 65521;
            b %= 65521;
            if (!chunk(out, "IDAT", block, 5u + len)) return false;
            x += count;
        }
    }
    uint32_t adler = SDL_Swap32BE((uint32_t)((b << 16) | a));
    return chunk(out, "IDAT", (const uint8_t *)&adler, sizeof(adler));
}

bool ns_write_capture(const char *path, const uint8_t *pixels, uint32_t width,
                      uint32_t height, uint32_t pitch, bool bgra)
{
    SDL_assert(width && height && width <= pitch / 4);
    const uint8_t signature[] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    uint8_t ihdr[13] = { [8] = 8, [9] = 6 }; /* 8-bit RGBA, non-interlaced */
    uint32_t w = SDL_Swap32BE(width), h = SDL_Swap32BE(height);
    memcpy(ihdr, &w, sizeof(w));
    memcpy(ihdr + 4, &h, sizeof(h));
    SDL_IOStream *out = SDL_IOFromFile(path, "wb");
    if (!out) return false;
    bool ok = SDL_WriteIO(out, signature, sizeof(signature)) == sizeof(signature) &&
              chunk(out, "IHDR", ihdr, sizeof(ihdr)) &&
              image_data(out, pixels, width, height, pitch, bgra) &&
              chunk(out, "IEND", NULL, 0);
    return SDL_CloseIO(out) && ok;
}

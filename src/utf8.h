#ifndef NS_UTF8_H
#define NS_UTF8_H
#include <stddef.h>
#include <stdint.h>

/* Byte width at a scalar boundary in already validated text. */
static inline unsigned ns_utf8_width(uint8_t lead)
{
    return lead < 0x80 ? 1 : lead < 0xe0 ? 2 : lead < 0xf0 ? 3 : 4;
}

/* Decode one scalar without reading beyond the length or accepting overlong encodings. */
static inline uint32_t ns_utf8_next(const uint8_t **text, size_t *len)
{
    const uint8_t *s = *text;
    uint32_t cp = s[0];
    unsigned n = 1;
    if (cp >= 0x80) {
        if (cp < 0xc2 || cp > 0xf4) return UINT32_MAX;
        n = ns_utf8_width(s[0]);
        if (*len < n) return UINT32_MAX;
        cp &= 0x7f >> n;
        for (unsigned i = 1; i < n; ++i) {
            if ((s[i] & 0xc0) != 0x80) return UINT32_MAX;
            cp = (cp << 6) | (s[i] & 0x3f);
        }
        if ((n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
            (cp >= 0xd800 && cp <= 0xdfff) || cp > 0x10ffff) return UINT32_MAX;
    }
    *text += n;
    *len -= n;
    return cp;
}
#endif

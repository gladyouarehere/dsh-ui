#include "widgets/draw.h"

uint32_t ns_word_byte(uint8_t c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

uint32_t ns_word_at(const uint8_t *t, size_t len, size_t at, size_t *start, size_t *end)
{
    if (!t || at >= len || !ns_word_byte(t[at])) return 0;
    size_t a = at, b = at;
    while (a > 0 && ns_word_byte(t[a - 1])) --a;
    while (b < len && ns_word_byte(t[b])) ++b;
    if (start) *start = a;
    if (end) *end = b;
    return 1;
}

size_t ns_word_find(const uint8_t *t, size_t len, const uint8_t *w, size_t n, size_t from)
{
    if (!t || !w || !n || n > len || from > len - n) return SIZE_MAX;
    for (size_t at = from; at <= len - n; ++at) {
        if (memcmp(t + at, w, n)) continue;
        if ((at == 0 || !ns_word_byte(t[at - 1])) && (at + n == len || !ns_word_byte(t[at + n]))) return at;
    }
    return SIZE_MAX;
}

uint32_t ns_caret_visible(uint64_t since, uint64_t *next)
{
    if (since >= NS_CARET_SETTLE_NS) {
        if (next) *next = 0;
        return 1;
    }
    if (next) *next = NS_CARET_BLINK_NS - since % NS_CARET_BLINK_NS;
    return (since / NS_CARET_BLINK_NS) % 2 == 0;
}

float ns_jump_flash_alpha(uint64_t since)
{
    /* editor jumpFlashAlpha: hold the first quarter, then ease out. */
    float t = since >= NS_JUMP_FLASH_NS ? 1 : (float)since / (float)NS_JUMP_FLASH_NS;
    if (t <= 0.25f) return 1;
    float fade = (t - 0.25f) / 0.75f;
    return (1 - fade) * (1 - fade);
}

void ns_hover_word_clear(ns_hover_word *h)
{
    if (h) *h = (ns_hover_word){0};
}

void ns_hover_word_point(ns_hover_word *h, const uint8_t *t, size_t len, size_t at, uint64_t now)
{
    size_t a, b;
    if (!h || !ns_word_at(t, len, at, &a, &b) || b - a > sizeof h->word) return;
    if (h->len == b - a && memcmp(h->word, t + a, b - a) == 0) return; /* same word: keep */
    memcpy(h->word, t + a, b - a);
    h->len = (uint32_t)(b - a);
    h->since_ns = now;
    h->lit_len = 0; /* the previous highlight ends when the pointer reaches another word */
}

uint32_t ns_hover_word_lit(ns_hover_word *h, uint64_t now, const uint8_t **word, size_t *len, uint64_t *wake)
{
    if (wake) *wake = 0;
    if (!h) return 0;
    if (h->len && (h->lit_len != h->len || memcmp(h->lit_word, h->word, h->len))) {
        if (now >= h->since_ns + NS_HOVER_DELAY_NS) {
            memcpy(h->lit_word, h->word, h->len);
            h->lit_len = h->len;
        } else if (wake) *wake = h->since_ns + NS_HOVER_DELAY_NS;
    }
    if (!h->lit_len) return 0;
    if (word) *word = h->lit_word;
    if (len) *len = h->lit_len;
    return 1;
}

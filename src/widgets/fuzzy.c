#include "widgets/draw.h"

/* Port of editor/fuzzy.zig: the fzf scoring model, allocation-free. */
enum { MATCH = 16, BOUNDARY = 8, CAMEL = 7, CONSECUTIVE = 8, FIRST = 12, CASE = 2,
       GAP_START = -3, GAP_EXTEND = -1, BASENAME = 24, MAX_SCORED = 512 };
#define UNREACHABLE (INT32_MIN / 4)

static uint8_t lower(uint8_t c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static bool is_lower(uint8_t c) { return c >= 'a' && c <= 'z'; }
static bool is_upper(uint8_t c) { return c >= 'A' && c <= 'Z'; }
static bool is_space(uint8_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f'; }
static bool separator(uint8_t c) { return SDL_strchr("/\\_-. :@", c) && c; }

static int32_t bonus(const uint8_t *t, size_t i)
{
    if (i == 0) return FIRST;
    if (separator(t[i - 1])) return BOUNDARY;
    if (is_lower(t[i - 1]) && is_upper(t[i])) return CAMEL;
    return 0;
}

static size_t next_q(bool ws, const uint8_t *q, size_t n, size_t i)
{
    if (ws) while (i < n && is_space(q[i])) ++i;
    return i;
}

static bool subsequence(bool ws, const uint8_t *q, size_t qn, const uint8_t *c, size_t cn)
{
    size_t qi = next_q(ws, q, qn, 0);
    if (qi >= qn) return true;
    for (size_t i = 0; i < cn; ++i)
        if (lower(c[i]) == lower(q[qi]) && (qi = next_q(ws, q, qn, qi + 1)) >= qn) return true;
    return false;
}

static bool run(bool ws, const uint8_t *q, size_t qn, const uint8_t *c, size_t cn, int32_t *out)
{
    if (!subsequence(ws, q, qn, c, cn)) return false;
    size_t n = SDL_min(cn, (size_t)MAX_SCORED);
    int32_t prev[MAX_SCORED], cur[MAX_SCORED];
    size_t qi = next_q(ws, q, qn, 0), ordinal = 0;
    if (qi >= qn) { *out = 0; return true; }
    for (;;) {
        uint8_t qc = lower(q[qi]);
        int32_t best = UNREACHABLE, gap = 0;
        for (size_t j = 0; j < n; ++j) {
            if (j > 0) {
                int32_t prior = ordinal == 0 ? 0 : prev[j - 1];
                if (prior > UNREACHABLE && prior + gap > best) best = prior + gap;
                gap = gap == 0 ? GAP_START : SDL_max(gap + GAP_EXTEND, -16);
            } else if (ordinal != 0) {
                cur[j] = UNREACHABLE;
                continue;
            }
            if (lower(c[j]) != qc) { cur[j] = UNREACHABLE; continue; }
            int32_t cell = ordinal == 0 && j == 0 ? 0 : best;
            if (ordinal == 0 && j > 0 && cell < 0) cell = 0;
            if (cell <= UNREACHABLE) { cur[j] = UNREACHABLE; continue; }
            int32_t exact = c[j] == q[qi] ? CASE : 0;
            cell += MATCH + bonus(c, j) + exact;
            if (ordinal > 0 && j > 0 && prev[j - 1] > UNREACHABLE) {
                int32_t linked = prev[j - 1] + MATCH + CONSECUTIVE + bonus(c, j) + exact;
                if (linked > cell) cell = linked;
            }
            cur[j] = cell;
            gap = 0;
        }
        memcpy(prev, cur, n * sizeof *prev);
        ++ordinal;
        qi = next_q(ws, q, qn, qi + 1);
        if (qi >= qn) break;
    }
    int32_t best = UNREACHABLE;
    for (size_t j = 0; j < n; ++j) best = SDL_max(best, prev[j]);
    if (best <= UNREACHABLE) return false;
    *out = best;
    return true;
}

uint32_t ns_fuzzy_score(const uint8_t *q, size_t qn, const uint8_t *c, size_t cn, uint32_t ws, int32_t *score)
{
    int32_t whole, name, best;
    if ((qn && !q) || (cn && !c)) return 0;
    if (next_q(ws, q, qn, 0) >= qn) { if (score) *score = 0; return 1; }
    int32_t penalty = (int32_t)SDL_min(cn, (size_t)255) / 8;
    size_t cut = cn;
    while (cut > 0 && c[cut - 1] != '/') --cut;
    bool w = run(ws, q, qn, c, cn, &whole), b = run(ws, q, qn, c + cut, cn - cut, &name);
    if (!w && !b) return 0;
    best = w && b ? SDL_max(whole, name + BASENAME) : w ? whole : name + BASENAME;
    if (score) *score = best - penalty;
    return 1;
}

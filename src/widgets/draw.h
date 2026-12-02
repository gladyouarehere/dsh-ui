#ifndef NS_WIDGETS_DRAW_H
#define NS_WIDGETS_DRAW_H
#include "internal.h"
#include "utf8.h"
#include <math.h>
#include <string.h>

/* Internal drawing helpers shared by widgets. Rects arrive in logical px and
 * are scaled to drawable px here, so every widget uses one convention. */
typedef struct { ns_app *app; float s; } ns_pen;

static inline ns_color ns_tok(uint32_t token)
{
    ns_color c = {0};
    ns_theme_color(token, &c);
    return c;
}
static inline bool ns_in(const ns_rect *r, float x, float y)
{
    return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}
static inline ns_rect ns_px(const ns_pen *p, ns_rect r)
{
    return (ns_rect){r.x * p->s, r.y * p->s, r.w * p->s, r.h * p->s};
}
static inline bool ns_fill(const ns_pen *p, ns_rect r, ns_color c)
{
    if (r.w <= 0 || r.h <= 0) return true;
    r = ns_px(p, r);
    return ns_quad(p->app, &r, &c) == NS_OK;
}
static inline bool ns_fill_tok(const ns_pen *p, ns_rect r, uint32_t token)
{
    return ns_fill(p, r, ns_tok(token));
}
/* Six disjoint strip pairs approximate a 6 px (drawable) corner, as tree_style.zig. */
static inline bool ns_rounded(const ns_pen *p, ns_rect r, ns_color c)
{
    r = ns_px(p, r);
    if (r.w <= 0 || r.h <= 0) return true;
    float radius = SDL_min(6.0f, SDL_min(r.w, r.h) * 0.5f), step = radius / 6;
    for (int i = 0; i < 6; ++i) {
        float y = i * step, dy = radius - y - step * 0.5f;
        float inset = radius - SDL_sqrtf(radius * radius - dy * dy);
        ns_rect a = {r.x + inset, r.y + y, r.w - 2 * inset, step};
        ns_rect b = {r.x + inset, r.y + r.h - y - step, r.w - 2 * inset, step};
        if (ns_quad(p->app, &a, &c) != NS_OK || ns_quad(p->app, &b, &c) != NS_OK) return false;
    }
    ns_rect mid = {r.x, r.y + radius, r.w, r.h - 2 * radius};
    return mid.h <= 0 || ns_quad(p->app, &mid, &c) == NS_OK;
}
/* Outline width is in drawable px. */
static inline bool ns_outline(const ns_pen *p, ns_rect r, float width, ns_color c)
{
    r = ns_px(p, r);
    if (r.w <= 2 * width || r.h <= 2 * width) return true;
    const ns_rect sides[] = {
        {r.x, r.y, r.w, width}, {r.x, r.y + r.h - width, r.w, width},
        {r.x, r.y + width, width, r.h - 2 * width}, {r.x + r.w - width, r.y + width, width, r.h - 2 * width},
    };
    for (int i = 0; i < 4; ++i) if (ns_quad(p->app, &sides[i], &c) != NS_OK) return false;
    return true;
}
static inline float ns_width(const ns_app *app, const uint8_t *s, size_t n, float em)
{
    float w = 0;
    if (n) ns_text_measure(app, s, n, em, &w);
    return w;
}
/* Longest UTF-8 prefix of s that fits max_w at em (logical px). */
static inline size_t ns_fit_prefix(const ns_app *app, const uint8_t *s, size_t n, float em, float max_w)
{
    size_t lo = 0;
    for (size_t i = 1; i <= n; ++i) {
        if (i < n && (s[i] & 0xc0) == 0x80) continue;
        if (ns_width(app, s, i, em) > max_w) break;
        lo = i;
    }
    return lo;
}
/* Single line at logical (x, baseline), clipped with an ellipsis to max_w. */
static inline bool ns_label(const ns_pen *p, float x, float baseline, const uint8_t *s, size_t n,
                            float em, float max_w, ns_color c)
{
    if (max_w <= 0) return true;
    size_t keep = n;
    bool dots = false;
    if (ns_width(p->app, s, n, em) > max_w) {
        keep = ns_fit_prefix(p->app, s, n, em, max_w - ns_width(p->app, (const uint8_t *)"…", 3, em));
        dots = true;
    }
    if (keep && ns_text_run(p->app, x * p->s, baseline * p->s, s, keep, em * p->s, &c) != NS_OK)
        return false;
    if (!dots) return true;
    float at = x + ns_width(p->app, s, keep, em);
    return ns_text_run(p->app, at * p->s, baseline * p->s, (const uint8_t *)"…", 3, em * p->s, &c) == NS_OK;
}
static inline bool ns_pen_ok(const ns_app *app, float scale)
{
    return app && app->in_frame && isfinite(scale) && scale > 0;
}
#define NS_TRY(x) do { if (!(x)) return NS_ERROR; } while (0)
#endif

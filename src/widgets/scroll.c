#include "widgets/draw.h"

void ns_scroll_init(ns_scroll *s)
{
    if (!s) return;
    *s = (ns_scroll){0};
    ns_spring_init(&s->spring, 0, NS_SPRING_DEFAULT_HZ);
}

static float maximum(const ns_scroll *s) { return SDL_max(0.0f, s->extent - SDL_max(0.0f, s->view)); }

static void clamp(ns_scroll *s)
{
    float hi = maximum(s), t = s->spring.target;
    s->spring.target = t < 0 ? 0 : t > hi ? hi : t;
    if (s->spring.value < 0 || s->spring.value > hi) ns_spring_snap(&s->spring, s->spring.value < 0 ? 0 : hi);
}

void ns_scroll_set_extent(ns_scroll *s, float content, float view)
{
    if (!s || !isfinite(content) || !isfinite(view)) return;
    s->extent = content;
    s->view = view;
    clamp(s);
}

uint32_t ns_scroll_event(ns_scroll *s, const ns_rect *r, const ns_event *e, float row)
{
    if (!s || !r || !e || e->type != NS_WHEEL || e->action == NS_ACTION_ZOOM_WHEEL || !ns_in(r, e->x, e->y))
        return NS_SCROLL_NONE;
    float d = s->horizontal ? e->dx : e->dy;
    if (!isfinite(d) || !d || !isfinite(row)) return NS_SCROLL_NONE;
    bool notch = SDL_fabsf(d) >= 0.95f && SDL_fabsf(d - SDL_roundf(d)) < 0.01f;
    s->spring.angular_frequency = 2 * SDL_PI_F * (notch ? 7.0f : 12.0f);
    s->spring.target = SDL_max(0.0f, s->spring.target - d * row * 3);
    clamp(s);
    return NS_SCROLL_MOVED;
}

static void retarget_hz(ns_scroll *s, float target)
{
    s->spring.angular_frequency = 2 * SDL_PI_F * NS_SPRING_DEFAULT_HZ;
    s->spring.target = target;
    clamp(s);
}

void ns_scroll_reveal(ns_scroll *s, float start, float length, float margin)
{
    if (!s) return;
    float top = start - margin, bottom = start + length + margin, t = s->spring.target;
    if (top < t) retarget_hz(s, top);
    else if (bottom > t + s->view) retarget_hz(s, bottom - s->view);
}

void ns_scroll_center(ns_scroll *s, float start, float length)
{
    if (s) retarget_hz(s, start + length / 2 - s->view / 2);
}

void ns_scroll_snap(ns_scroll *s, float offset)
{
    if (!s) return;
    ns_spring_snap(&s->spring, offset);
    clamp(s);
    ns_spring_snap(&s->spring, s->spring.target);
}

uint32_t ns_scroll_step(ns_scroll *s, uint64_t now)
{
    if (!s) return 0;
    float dt = s->last_ns && now > s->last_ns ? (float)((now - s->last_ns) / 1e9) : 0;
    s->last_ns = now;
    ns_spring_step(&s->spring, dt);
    /* Large offsets have coarse f32 spacing; settle below 1/100 px. */
    if (SDL_fabsf(s->spring.value - s->spring.target) < 0.01f && SDL_fabsf(s->spring.velocity) < 0.1f)
        ns_spring_snap(&s->spring, s->spring.target);
    return !ns_spring_at_rest(&s->spring);
}

float ns_scroll_offset(const ns_scroll *s) { return s ? s->spring.value : 0; }

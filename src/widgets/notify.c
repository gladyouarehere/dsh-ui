#include "widgets/draw.h"

static const ns_color PANEL = {0x1b, 0x1f, 0x27, 252}, BORDER = {0x3a, 0x44, 0x55, 255};
static const ns_color DETAIL = {0x6a, 0x73, 0x7d, 255}, STATUS_TEXT = {0x9a, 0xa6, 0xb8, 255};
static const ns_color STATUS_BAR = {0x18, 0x1b, 0x22, 255}, ERROR_TONE = {0xe0, 0x6c, 0x75, 255};
static float line_h(float em) { return SDL_roundf(em * 1.5f); }

ns_status ns_toast_show(ns_toast *t, uint32_t kind, const uint8_t *s, size_t n, uint64_t now)
{
    if (!t || (n && !s)) return SDL_InvalidParamError("toast"), NS_ERROR;
    if (n > NS_TOAST_CAPACITY) {
        n = NS_TOAST_CAPACITY;
        while (n > 0 && (s[n] & 0xc0) == 0x80) --n;
    }
    *t = (ns_toast){ .len = (uint32_t)n, .kind = kind, .visible = n != 0, .shown_ns = now };
    if (n) memcpy(t->text, s, n);
    return NS_OK;
}

/* Editor toastRect, logical px: pad 7, accent 2.5, copy zone >= 14 or 0.725 em. */
typedef struct { ns_rect r; float text_x, text_w, copy_x, copy_w; } toast_geo;
static toast_geo geo(ns_app *app, const ns_toast *t, const ns_rect *area, float em)
{
    float tw = app ? ns_width(app, t->text, t->len, em) : t->len * em * 0.62f;
    float copy_w = SDL_max(14.0f, SDL_roundf(em * 0.725f * 2) / 2), lead = 7 + 2.5f + 4;
    float w = SDL_min(SDL_max(0.0f, area->w - 8), SDL_max(lead + tw + copy_w, 120.0f));
    float x = SDL_max(area->x + 4, area->x + area->w - w - 4);
    toast_geo g = {{x, area->y + 4, w, line_h(em) + 6}, x + lead, 0, x + w - copy_w, copy_w};
    g.text_w = SDL_max(1.0f, w - lead - copy_w);
    return g;
}

ns_status ns_toast_rect(ns_app *app, const ns_toast *t, const ns_rect *area, float em, ns_rect *out)
{
    if (!t || !area || !out || !(em > 0)) return SDL_SetError("Invalid toast"), NS_ERROR;
    *out = geo(app, t, area, em).r;
    return NS_OK;
}

static uint32_t byte_at(ns_app *app, const ns_toast *t, float x, float em)
{
    uint32_t best = 0;
    for (uint32_t i = 0; i <= t->len; ++i) {
        if (i < t->len && (t->text[i] & 0xc0) == 0x80) continue;
        if (ns_width(app, t->text, i, em) <= x) best = i; else break;
    }
    return best;
}

static uint32_t copy(ns_app *app, ns_toast *t, uint32_t a, uint32_t b)
{
    char buf[NS_TOAST_CAPACITY + 1];
    memcpy(buf, t->text + a, b - a);
    buf[b - a] = 0;
    t->copied = app && SDL_SetClipboardText(buf);
    return t->copied ? NS_TOAST_COPIED : NS_TOAST_CONSUMED;
}

uint32_t ns_toast_event(ns_app *app, ns_toast *t, const ns_rect *area, float em, const ns_event *e)
{
    if (!t || !area || !e || !t->visible || !(em > 0)) return NS_TOAST_NONE;
    toast_geo g = geo(app, t, area, em);
    if (e->type == NS_BUTTON_DOWN) {
        if (!ns_in(&g.r, e->x, e->y) || e->button != SDL_BUTTON_LEFT) return NS_TOAST_NONE;
        t->dragging = 1;
        t->moved = 0;
        t->sel_start = t->sel_end = app ? byte_at(app, t, e->x - g.text_x, em) : 0;
        return NS_TOAST_CONSUMED;
    }
    if (!t->dragging) return NS_TOAST_NONE;
    if (e->type == NS_MOTION) {
        uint32_t at = app ? byte_at(app, t, e->x - g.text_x, em) : t->sel_start;
        t->moved |= at != t->sel_start;
        t->sel_end = at;
        return NS_TOAST_CONSUMED;
    }
    if (e->type == NS_BUTTON_UP || e->type == NS_FOCUS_LOST) {
        t->dragging = 0;
        if (e->type == NS_FOCUS_LOST || e->cancelled) return NS_TOAST_CONSUMED;
        uint32_t a = SDL_min(t->sel_start, t->sel_end), b = SDL_max(t->sel_start, t->sel_end);
        if (!t->moved || a == b) { a = 0; b = t->len; t->sel_start = t->sel_end = 0; }
        return copy(app, t, a, b);
    }
    return NS_TOAST_NONE;
}

static bool copy_glyph(const ns_pen *p, const toast_geo *g, float em, ns_color c)
{
    float u = SDL_max(0.5f, em / 32), size = 13 * u, st = SDL_max(0.5f, u);
    float x = g->copy_x + (g->copy_w - size) / 2, y = g->r.y + (g->r.h - size) / 2;
    const float q[][4] = {{3, 0, 9, 0}, {3, 0, 0, 10}, {3, 9, 9, 0}, {12, 0, 0, 10}, {0, 3, 9, 0}, {0, 3, 0, 10}, {0, 13, 9, 0}, {9, 3, 0, 10}};
    for (int i = 0; i < 8; ++i) {
        float w = q[i][2] ? q[i][2] * u : st, h = q[i][3] ? q[i][3] * u : st;
        float ox = q[i][0] * u - ((i == 3 || i == 7) ? st : 0), oy = q[i][1] * u - (i == 6 ? st : 0);
        if (!ns_fill(p, (ns_rect){x + ox, y + oy, w, h}, c)) return false;
    }
    return true;
}

ns_status ns_toast_draw(ns_app *app, ns_toast *t, const ns_rect *area, float em, float scale, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !t || !area || !(em > 0)) return SDL_SetError("Invalid toast draw"), NS_ERROR;
    if (!t->visible) return NS_OK;
    uint64_t age = now > t->shown_ns ? now - t->shown_ns : 0;
    if (age >= NS_TOAST_NS && !t->dragging) { t->visible = 0; return NS_OK; }
    /* Fade during the last 300 ms; stay opaque while dragging past expiry. */
    const uint64_t fade = UINT64_C(300000000);
    float alpha = 1.0f;
    if (!t->dragging) {
        if (age + fade > NS_TOAST_NS) {
            alpha = (float)(NS_TOAST_NS - age) / (float)fade;
            ns_frame_wake_at(app, now + 1);
        } else {
            ns_frame_wake_at(app, t->shown_ns + NS_TOAST_NS - fade);
        }
    }
    ns_pen p = {app, scale};
    toast_geo g = geo(app, t, area, em);
    ns_color panel = PANEL, border = BORDER, text = STATUS_TEXT;
    ns_color accent = t->kind == NS_TOAST_ERROR ? ERROR_TONE : ns_tok(NS_THEME_ACCENT);
    ns_color glyph = t->copied ? ns_tok(NS_THEME_CREATE_ACCENT) : DETAIL;
    ns_color *fadeable[] = {&panel, &border, &text, &accent, &glyph};
    for (int i = 0; i < 5; ++i) fadeable[i]->a = (uint8_t)(fadeable[i]->a * alpha);
    float px = 1 / scale;
    NS_TRY(ns_fill(&p, (ns_rect){g.r.x - px, g.r.y - px, g.r.w + 2 * px, g.r.h + 2 * px}, border));
    NS_TRY(ns_fill(&p, g.r, panel));
    NS_TRY(ns_fill(&p, (ns_rect){g.r.x + 5, g.r.y + 4, 2.5f, g.r.h - 8}, accent));
    if (t->sel_start != t->sel_end) {
        uint32_t a = SDL_min(t->sel_start, t->sel_end), b = SDL_max(t->sel_start, t->sel_end);
        float sa = ns_width(app, t->text, a, em), sb = ns_width(app, t->text, b, em);
        NS_TRY(ns_fill_tok(&p, (ns_rect){g.text_x + sa, g.r.y + 2, sb - sa, g.r.h - 4}, NS_THEME_SELECTION));
    }
    NS_TRY(ns_label(&p, g.text_x, g.r.y + 3 + SDL_roundf(em * 1.15f), t->text, t->len, em, g.text_w, text));
    return copy_glyph(&p, &g, em, glyph) ? NS_OK : NS_ERROR;
}

void ns_progress_init(ns_progress *c)
{
    if (!c) return;
    *c = (ns_progress){0};
    ns_spring_init(&c->bar, 0, NS_SPRING_DEFAULT_HZ);
}

ns_status ns_progress_draw(ns_app *app, ns_progress *c, const ns_rect *area, const ns_string *title,
                           const ns_string *detail, float progress, float em, float scale, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !c || !area || !title || !(em > 0) || !isfinite(progress))
        return SDL_SetError("Invalid progress card draw"), NS_ERROR;
    ns_pen p = {app, scale};
    float lh = line_h(em), r = lh * 0.32f, pad = 7;
    float tw = SDL_max(ns_width(app, title->data, title->len, em), detail ? ns_width(app, detail->data, detail->len, em) : 0);
    float w = SDL_min(area->w - 8, SDL_max(lh * 16, pad * 5 + r * 2 + tw)), h = lh * 2 + 15;
    ns_rect card = {SDL_max(area->x + 4, area->x + (area->w - w) / 2), SDL_max(area->y + 4, area->y + (area->h - h) * 0.4f), w, h};
    NS_TRY(ns_rounded(&p, (ns_rect){card.x + 1.5f, card.y + 2, w, h}, (ns_color){0, 0, 0, 110}));
    NS_TRY(ns_rounded(&p, card, PANEL));
    NS_TRY(ns_outline(&p, card, 1, BORDER));
    /* Eight-dot spinner: the lead advances every 90 ms, the trail fades. */
    float cx = card.x + pad + r, cy = card.y + 4 + lh / 2, dot = SDL_max(1.5f, r * 0.42f);
    uint64_t lead = (now / NS_SPINNER_STEP_NS) % 8;
    ns_color accent = ns_tok(NS_THEME_ACCENT);
    for (uint64_t i = 0; i < 8; ++i) {
        float angle = (float)i * SDL_PI_F / 4;
        uint64_t behind = (lead + 8 - i) % 8;
        accent.a = (uint8_t)(255 - SDL_min((uint64_t)215, behind * 30));
        NS_TRY(ns_rounded(&p, (ns_rect){cx + SDL_cosf(angle) * r - dot / 2, cy + SDL_sinf(angle) * r - dot / 2, dot, dot}, accent));
    }
    ns_frame_wake_at(app, (now / NS_SPINNER_STEP_NS + 1) * NS_SPINNER_STEP_NS);
    float tx = card.x + pad * 2 + r * 2, base = SDL_roundf(em * 1.15f);
    NS_TRY(ns_label(&p, tx, card.y + 4 + base, title->data, title->len, em, card.x + w - tx - pad, STATUS_TEXT));
    if (detail && detail->len)
        NS_TRY(ns_label(&p, tx, card.y + 4 + lh + base, detail->data, detail->len, em, card.x + w - tx - pad, DETAIL));
    if (progress >= 0) {
        float dt = c->last_ns && now > c->last_ns ? (float)((now - c->last_ns) / 1e9) : 0;
        c->last_ns = now;
        ns_spring_retarget(&c->bar, SDL_min(progress, 1.0f));
        ns_spring_step(&c->bar, dt);
        if (!ns_spring_at_rest(&c->bar)) ns_frame_wake_at(app, now + 1);
        ns_rect bar = {card.x + pad, card.y + h - 6, w - 2 * pad, 2};
        NS_TRY(ns_rounded(&p, bar, BORDER));
        NS_TRY(ns_rounded(&p, (ns_rect){bar.x, bar.y, SDL_max(bar.h, bar.w * SDL_clamp(c->bar.value, 0.0f, 1.0f)), bar.h}, ns_tok(NS_THEME_ACCENT)));
    }
    return NS_OK;
}

float ns_statusbar_height(float em) { return line_h(em) + 2; }

ns_status ns_statusbar_draw(ns_app *app, const ns_rect *bar, const ns_string *left, const ns_string *center,
                            const ns_string *right, float em, float scale)
{
    if (!ns_pen_ok(app, scale) || !bar || !(em > 0)) return SDL_SetError("Invalid status bar draw"), NS_ERROR;
    ns_pen p = {app, scale};
    float base = bar->y + bar->h / 2 + em * 0.36f, pad = 8;
    NS_TRY(ns_fill(&p, *bar, STATUS_BAR));
    float lw = left && left->len ? ns_width(app, left->data, left->len, em) : 0;
    float rw = right && right->len ? ns_width(app, right->data, right->len, em) : 0;
    if (lw) NS_TRY(ns_label(&p, bar->x + pad, base, left->data, left->len, em, bar->w - 2 * pad - (rw ? rw + pad : 0), STATUS_TEXT));
    if (rw) NS_TRY(ns_label(&p, bar->x + bar->w - pad - rw, base, right->data, right->len, em, rw + 1, STATUS_TEXT));
    if (center && center->len) {
        float cw = ns_width(app, center->data, center->len, em), cx = bar->x + (bar->w - cw) / 2;
        if (cx >= bar->x + pad + lw + 2 * pad && cx + cw <= bar->x + bar->w - pad - rw - 2 * pad)
            NS_TRY(ns_label(&p, cx, base, center->data, center->len, em, cw + 1, ns_tok(NS_THEME_TEXT)));
    }
    return NS_OK;
}

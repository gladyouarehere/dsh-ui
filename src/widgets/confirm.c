#include "widgets/draw.h"

static const ns_color PANEL = {0x1b, 0x1f, 0x27, 252}, BORDER = {0x3a, 0x44, 0x55, 255};
static const ns_color SELECTED = {0x2b, 0x3a, 0x52, 255}, DETAIL = {0x6a, 0x73, 0x7d, 255};
static const float PAD = 5;

void ns_confirm_open(ns_confirm *d, uint32_t def)
{
    if (d) *d = (ns_confirm){1, def};
}

static bool valid(const ns_confirm_view *v)
{
    return v && v->buttons && v->count >= 2 && v->count <= 3 && v->font_px > 0;
}
static float line_h(float em) { return SDL_roundf(em * 1.5f); }

static ns_rect rect_of(const ns_confirm_view *v)
{
    float em = v->font_px, w = SDL_max(105.0f * v->count, em * 7 * 0.62f * v->count + 2 * PAD);
    w = SDL_max(1.0f, SDL_min(w, v->area.w - 16));
    float h = 4 * line_h(em) + 2 * PAD;
    return (ns_rect){v->area.x + SDL_roundf((v->area.w - w) / 2), v->area.y + SDL_roundf((v->area.h - h) / 2), w, h};
}

ns_status ns_confirm_rect(const ns_confirm_view *v, ns_rect *out)
{
    if (!valid(v) || !out) return SDL_SetError("Invalid confirm dialog"), NS_ERROR;
    *out = rect_of(v);
    return NS_OK;
}

static ns_rect button_rect(const ns_confirm_view *v, const ns_rect *r, size_t i)
{
    float w = (r->w - (v->count + 1) * PAD) / v->count;
    return (ns_rect){r->x + PAD + i * (w + PAD), r->y + 2 * PAD + 2 * line_h(v->font_px), w, line_h(v->font_px)};
}

static uint32_t choose(ns_confirm *d, uint32_t i, uint32_t *button)
{
    d->open = 0;
    if (button) *button = i;
    return NS_CONFIRM_CHOSEN;
}

uint32_t ns_confirm_event(ns_confirm *d, const ns_confirm_view *v, const ns_event *e, uint32_t *button)
{
    if (!d || !d->open || !valid(v) || !e) return NS_CONFIRM_NONE;
    ns_rect r = rect_of(v);
    uint32_t last = (uint32_t)v->count - 1;
    if (d->selected > last) d->selected = 0;
    if (e->type == NS_MOTION || e->type == NS_BUTTON_DOWN) {
        if (e->type == NS_BUTTON_DOWN && !ns_in(&r, e->x, e->y)) { d->open = 0; return NS_CONFIRM_CANCELLED; }
        for (uint32_t i = 0; i < v->count; ++i) {
            ns_rect b = button_rect(v, &r, i);
            if (!ns_in(&b, e->x, e->y)) continue;
            d->selected = i; /* hover selects */
            if (e->type == NS_BUTTON_DOWN && e->button == SDL_BUTTON_LEFT) return choose(d, i, button);
        }
        return NS_CONFIRM_CONSUMED;
    }
    if (e->type != NS_KEY_DOWN) return NS_CONFIRM_CONSUMED;
    if (e->action == NS_ACTION_ACCEPT) return choose(d, d->selected, button);
    if (e->action == NS_ACTION_CANCEL) { d->open = 0; return NS_CONFIRM_CANCELLED; }
    bool shift = e->mod & SDL_KMOD_SHIFT;
    if (e->key == SDLK_TAB) {
        d->selected = shift ? (d->selected ? d->selected - 1 : last) : (d->selected == last ? 0 : d->selected + 1);
        return NS_CONFIRM_CONSUMED;
    }
    if (!(e->mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) {
        if (e->key == SDLK_LEFT || e->key == SDLK_UP || e->key == SDLK_H) {
            if (d->selected) --d->selected;
            return NS_CONFIRM_CONSUMED;
        }
        if (e->key == SDLK_RIGHT || e->key == SDLK_DOWN || e->key == SDLK_L) {
            if (d->selected < last) ++d->selected;
            return NS_CONFIRM_CONSUMED;
        }
        for (uint32_t i = 0; i < v->count; ++i) {
            if (!v->buttons[i].key || v->buttons[i].key != e->key) continue;
            d->selected = i;
            return v->buttons[i].flags & NS_CONFIRM_DESTRUCTIVE ? NS_CONFIRM_CONSUMED : choose(d, i, button);
        }
    }
    return NS_CONFIRM_CONSUMED;
}

ns_status ns_confirm_draw(ns_app *app, const ns_confirm *d, const ns_confirm_view *v, float scale)
{
    if (!ns_pen_ok(app, scale) || !d || !valid(v)) return SDL_SetError("Invalid confirm draw"), NS_ERROR;
    if (!d->open) return NS_OK;
    ns_pen p = {app, scale};
    ns_rect r = rect_of(v);
    float em = v->font_px, lh = line_h(em), base = SDL_roundf(em * 1.15f), b2 = 2 / scale;
    ns_color bright = ns_tok(NS_THEME_CARET), text = ns_tok(NS_THEME_TEXT);
    NS_TRY(ns_fill(&p, (ns_rect){r.x - b2, r.y - b2, r.w + 2 * b2, r.h + 2 * b2}, BORDER));
    NS_TRY(ns_fill(&p, r, PANEL));
    NS_TRY(ns_label(&p, r.x + PAD, r.y + PAD + base, v->title.data, v->title.len, em, r.w - 2 * PAD, bright));
    if (v->message.len)
        NS_TRY(ns_label(&p, r.x + PAD, r.y + PAD + lh + base, v->message.data, v->message.len, em * 0.85f, r.w - 2 * PAD, ns_tok(NS_THEME_TEXT_MUTED)));
    for (uint32_t i = 0; i < v->count; ++i) {
        ns_rect b = button_rect(v, &r, i);
        bool sel = d->selected == i;
        if (sel) NS_TRY(ns_fill(&p, (ns_rect){b.x - 1, b.y - 0.5f, b.w + 2, b.h + 1}, SELECTED));
        const ns_confirm_button *bt = &v->buttons[i];
        ns_color c = bt->flags & NS_CONFIRM_DESTRUCTIVE ? ns_tok(NS_THEME_SYNTAX_NUMBER) : sel ? bright : text;
        NS_TRY(ns_label(&p, b.x + 2, b.y + base, bt->label.data, bt->label.len, em, b.w - 4, c));
    }
    static const char hint[] = "h/l, \xe2\x86\x90/\xe2\x86\x92 or Tab";
    return ns_label(&p, r.x + PAD, r.y + r.h - PAD, (const uint8_t *)hint, sizeof hint - 1, em * 0.85f, r.w - 2 * PAD, DETAIL)
        ? NS_OK : NS_ERROR;
}

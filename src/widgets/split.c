#include "widgets/draw.h"

void ns_split_init(ns_split *s, uint32_t axis, float fraction)
{
    if (s) *s = (ns_split){ .axis = axis, .fraction = fraction, .resizable = 1, .auto_max = INFINITY,
                            .hit_first = NS_SPLIT_HIT_CONTENT, .hit_second = NS_SPLIT_HIT_CONTENT,
                            .manual = -1 };
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float region(const ns_split *s, const ns_rect *b)
{
    return SDL_max(0.0f, (s->axis == NS_SPLIT_COLUMNS ? b->w : b->h) - s->gap);
}
static void hard(const ns_split *s, const ns_rect *b, float *lo, float *hi)
{
    bool first = s->sized == NS_SPLIT_SIZED_FIRST;
    *lo = first ? s->min_first : s->min_second;
    *hi = SDL_max(*lo, region(s, b) - (first ? s->min_second : s->min_first));
}
static float sized_extent(const ns_split *s, const ns_rect *b)
{
    float total = region(s, b), lo, hi;
    hard(s, b, &lo, &hi);
    float autos = clampf(total * clampf(s->fraction, 0, 1), s->auto_min, s->auto_max);
    /* A window smaller than both minimums still yields non-negative panes. */
    return clampf(clampf(s->manual >= 0 ? s->manual : autos, lo, hi), 0, total);
}

void ns_split_layout(const ns_split *s, const ns_rect *b, ns_split_parts *o)
{
    if (!s || !b || !o) return;
    float total = region(s, b), sized = sized_extent(s, b);
    float first = s->sized == NS_SPLIT_SIZED_FIRST ? sized : total - sized;
    if (s->axis == NS_SPLIT_COLUMNS) {
        o->first = (ns_rect){b->x, b->y, first, b->h};
        o->second = (ns_rect){b->x + first + s->gap, b->y, total - first, b->h};
        o->divider = (ns_rect){b->x + first + s->gap * 0.5f, b->y, 1, b->h};
    } else {
        o->first = (ns_rect){b->x, b->y, b->w, first};
        o->second = (ns_rect){b->x, b->y + first + s->gap, b->w, total - first};
        o->divider = (ns_rect){b->x, b->y + first + s->gap * 0.5f, b->w, 1};
    }
}

static bool hit(const ns_split *s, const ns_rect *b, float x, float y)
{
    if (!s->resizable) return false;
    ns_split_parts p;
    ns_split_layout(s, b, &p);
    if (s->axis == NS_SPLIT_COLUMNS)
        return y >= b->y && y <= b->y + b->h && x >= p.divider.x - s->hit_first && x <= p.divider.x + s->hit_second;
    return x >= b->x && x <= b->x + b->w && y >= p.divider.y - s->hit_first && y <= p.divider.y + s->hit_second;
}

uint32_t ns_split_event(ns_split *s, const ns_rect *b, const ns_event *e)
{
    if (!s || !b || !e) return NS_SPLIT_NONE;
    float along = s->axis == NS_SPLIT_COLUMNS ? e->x : e->y;
    switch (e->type) {
    case NS_BUTTON_DOWN:
        if (e->button != SDL_BUTTON_LEFT || s->dragging || !hit(s, b, e->x, e->y)) return NS_SPLIT_NONE;
        ns_split_parts p;
        ns_split_layout(s, b, &p);
        s->manual = sized_extent(s, b);
        s->drag_offset = along - (s->axis == NS_SPLIT_COLUMNS ? p.divider.x : p.divider.y);
        s->dragging = s->hovered = 1;
        return NS_SPLIT_STARTED;
    case NS_MOTION:
        if (!s->dragging) {
            s->hovered = hit(s, b, e->x, e->y);
            return NS_SPLIT_NONE;
        }
        float total = region(s, b), lo, hi;
        float start = s->axis == NS_SPLIT_COLUMNS ? b->x : b->y;
        float first = clampf(along - s->drag_offset - start - s->gap * 0.5f, 0, total);
        hard(s, b, &lo, &hi);
        s->manual = clampf(s->sized == NS_SPLIT_SIZED_FIRST ? first : total - first, lo, hi);
        return NS_SPLIT_RESIZED;
    case NS_BUTTON_UP:
        if (!s->dragging || e->button != SDL_BUTTON_LEFT) return NS_SPLIT_NONE;
        s->dragging = 0;
        s->hovered = !e->cancelled && hit(s, b, e->x, e->y);
        return NS_SPLIT_ENDED;
    case NS_FOCUS_LOST:
        if (!s->dragging) return NS_SPLIT_NONE;
        s->dragging = s->hovered = 0;
        return NS_SPLIT_ENDED;
    case NS_POINTER_LEFT:
        if (!s->dragging) s->hovered = 0;
        return NS_SPLIT_NONE;
    }
    return NS_SPLIT_NONE;
}

ns_status ns_split_draw(ns_app *app, const ns_split *s, const ns_rect *b, float scale)
{
    if (!ns_pen_ok(app, scale) || !s || !b) return SDL_SetError("Invalid split draw"), NS_ERROR;
    if (!s->resizable) return NS_OK;
    ns_pen p = {app, scale};
    ns_split_parts parts;
    ns_split_layout(s, b, &parts);
    /* Editor rail: 8 drawable px slate rail and a 36 px rounded centre grip;
     * the rail brightens on hover and while dragging (§1). */
    float rail = 8 / scale, grip = 36 / scale;
    bool cols = s->axis == NS_SPLIT_COLUMNS;
    ns_rect r = cols ? (ns_rect){parts.divider.x - rail / 2, b->y, rail, b->h}
                     : (ns_rect){b->x, parts.divider.y - rail / 2, b->w, rail};
    uint32_t tone = s->dragging ? NS_THEME_CONNECTION_SELECTED : s->hovered ? NS_THEME_TOOLBAR_HOVER : NS_THEME_BORDER;
    NS_TRY(ns_fill_tok(&p, r, tone));
    float len = SDL_min(grip, cols ? r.h : r.w);
    ns_rect g = cols ? (ns_rect){r.x, r.y + (r.h - len) / 2, rail, len} : (ns_rect){r.x + (r.w - len) / 2, r.y, len, rail};
    NS_TRY(ns_rounded(&p, g, ns_tok(s->dragging || s->hovered ? NS_THEME_ACCENT : NS_THEME_TEXT_MUTED)));
    return NS_OK;
}

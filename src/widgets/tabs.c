#include "widgets/draw.h"

/* Editor top-tab constants in logical px (drawable values at 2x). */
static const float MAX_W = 110, MIN_W = 32, GAP = 4, INSET = 5, SLOP = 3;
static const ns_color PANEL = {0x1b, 0x1f, 0x27, 252}, BORDER = {0x3a, 0x44, 0x55, 255};
static const ns_color SELECTED = {0x2b, 0x3a, 0x52, 255}, DETAIL = {0x6a, 0x73, 0x7d, 255};
static const ns_color MODIFIED = {0xe5, 0xc0, 0x7b, 255};

void ns_tabstrip_init(ns_tabstrip *s)
{
    if (s) *s = (ns_tabstrip){-1, -1};
}

static size_t chars(const ns_string *s)
{
    size_t n = 0;
    for (size_t i = 0; i < s->len; ++i) n += (s->data[i] & 0xc0) != 0x80;
    return n;
}
static float close_w(float em) { return em * 0.9f; }
static float tab_w(const ns_tab *t, float em)
{
    float natural = chars(&t->label) * em * 0.62f + 2 * INSET + (t->flags & NS_TAB_CLOSABLE ? close_w(em) : 0);
    return SDL_min(MAX_W + (t->flags & NS_TAB_CLOSABLE ? close_w(em) : 0), SDL_max(MIN_W, natural));
}

/* Index of the tab whose claim (gap halves, first from the row's left edge) holds x;
 * stops at tabs hidden by overflow. */
static int32_t hit(const ns_tab *tabs, size_t n, const ns_rect *row, float em, float x, float y, bool *on_close)
{
    if (y < row->y || y >= row->y + row->h + SLOP || x < row->x || x >= row->x + row->w) return -1;
    float at = row->x + GAP, right = row->x + row->w;
    for (size_t i = 0; i < n; ++i) {
        float w = tab_w(&tabs[i], em), reserve = i + 1 < n ? 14 : GAP;
        if (at + w > right - reserve) return -1;
        float claim = i == 0 ? row->x : at - GAP / 2;
        if (x >= claim && x < at + w + GAP / 2) {
            if (on_close) *on_close = (tabs[i].flags & NS_TAB_CLOSABLE) && x >= at + w - close_w(em) - INSET / 2 && x < at + w;
            return (int32_t)i;
        }
        at += w + GAP;
    }
    return -1;
}

uint32_t ns_tabstrip_event(ns_tabstrip *s, const ns_tab *tabs, size_t n, const ns_rect *row, float em,
                           const ns_event *e, size_t *index)
{
    if (!s || (!tabs && n) || !row || !e || !(em > 0)) return NS_TABS_NONE;
    bool on_close = false;
    int32_t i = (e->type == NS_MOTION || e->type == NS_BUTTON_DOWN) ? hit(tabs, n, row, em, e->x, e->y, &on_close) : -1;
    if (e->type == NS_MOTION) {
        s->hovered = i;
        s->close_hovered = on_close ? i : -1;
        return NS_TABS_NONE;
    }
    if (e->type == NS_POINTER_LEFT) { s->hovered = s->close_hovered = -1; return NS_TABS_NONE; }
    if (e->type != NS_BUTTON_DOWN || i < 0) return NS_TABS_NONE;
    if (index) *index = (size_t)i;
    bool closable = tabs[i].flags & NS_TAB_CLOSABLE;
    if (e->button == SDL_BUTTON_MIDDLE) return closable ? NS_TABS_CLOSE_REQUESTED : NS_TABS_CONSUMED;
    if (e->button != SDL_BUTTON_LEFT) return NS_TABS_CONSUMED;
    return on_close ? NS_TABS_CLOSE_REQUESTED : NS_TABS_SELECTED;
}

ns_status ns_tabstrip_draw(ns_app *app, const ns_tabstrip *s, const ns_tab *tabs, size_t n, size_t active,
                           const ns_rect *row, float em, float scale)
{
    if (!ns_pen_ok(app, scale) || !s || (!tabs && n) || !row || !(em > 0))
        return SDL_SetError("Invalid tab strip draw"), NS_ERROR;
    ns_pen p = {app, scale};
    float px = 1 / scale, base = row->y + SDL_roundf(em * 1.15f) - (SDL_roundf(em * 1.5f) - row->h) / 2;
    NS_TRY(ns_fill_tok(&p, *row, NS_THEME_BACKGROUND));
    float at = row->x + GAP, right = row->x + row->w;
    for (size_t i = 0; i < n; ++i) {
        const ns_tab *t = &tabs[i];
        float w = tab_w(t, em), reserve = i + 1 < n ? 14 : GAP;
        if (at + w > right - reserve) {
            NS_TRY(ns_label(&p, right - 10, base, (const uint8_t *)"…", 3, em, 10, DETAIL));
            break;
        }
        bool on = i == active, closable = t->flags & NS_TAB_CLOSABLE;
        NS_TRY(ns_fill(&p, (ns_rect){at, row->y + px * 2, w, row->h - px * 4}, on ? SELECTED : s->hovered == (int32_t)i ? ns_tok(NS_THEME_HOVER) : PANEL));
        if (on) NS_TRY(ns_fill_tok(&p, (ns_rect){at, row->y + row->h - 2 * px, w, 2 * px}, NS_THEME_ACCENT));
        else NS_TRY(ns_fill(&p, (ns_rect){at + w - px, row->y + 4 * px, px, row->h - 8 * px}, BORDER));
        ns_color c = on ? ns_tok(NS_THEME_CARET) : t->flags & NS_TAB_MODIFIED ? MODIFIED : ns_tok(NS_THEME_TEXT);
        float text_w = w - 2 * INSET - (closable ? close_w(em) : 0);
        NS_TRY(ns_label(&p, at + INSET, base, t->label.data, t->label.len, em, text_w, c));
        if (closable) {
            bool hot = s->close_hovered == (int32_t)i;
            float cx = at + w - INSET - close_w(em) * 0.75f;
            NS_TRY(ns_label(&p, cx, base, (const uint8_t *)"\xc3\x97", 2, em, close_w(em), hot ? ns_tok(NS_THEME_CARET) : DETAIL));
        }
        at += w + GAP;
    }
    return NS_OK;
}

void ns_tabstack_init(ns_tabstack *ts, uint32_t options, uint64_t home_key, const uint8_t *label, size_t len)
{
    if (!ts) return;
    memset(ts, 0, sizeof *ts);
    ts->options = options;
    ns_tabstrip_init(&ts->strip);
    if (options & NS_TABSTACK_HOME) ns_tabstack_open(ts, home_key, label, len, 0, NULL);
}

ns_status ns_tabstack_open(ns_tabstack *ts, uint64_t key, const uint8_t *label, size_t len, uint32_t closable, uint32_t *index)
{
    if (!ts || (len && !label)) return SDL_InvalidParamError("tabstack"), NS_ERROR;
    for (uint32_t i = 0; i < ts->count; ++i)
        if (ts->tabs[i].key == key) {
            ts->active = i;
            if (index) *index = i;
            return NS_OK;
        }
    if (ts->count == NS_TABSTACK_MAX) return SDL_SetError("Tab stack is full (%u tabs)", NS_TABSTACK_MAX), NS_ERROR;
    ns_tabstack_tab *t = &ts->tabs[ts->count];
    size_t n = SDL_min(len, (size_t)NS_TABSTACK_LABEL);
    while (n < len && n > 0 && (label[n] & 0xc0) == 0x80) --n; /* keep UTF-8 whole */
    memcpy(t->label, label, n);
    t->label_len = (uint32_t)n;
    t->key = key;
    t->flags = closable && !((ts->options & NS_TABSTACK_HOME) && ts->count == 0) ? NS_TAB_CLOSABLE : 0;
    ts->active = ts->count++;
    if (index) *index = ts->active;
    return NS_OK;
}

ns_status ns_tabstack_select(ns_tabstack *ts, uint32_t i)
{
    if (!ts || i >= ts->count) return SDL_SetError("No such tab"), NS_ERROR;
    ts->active = i;
    return NS_OK;
}

void ns_tabstack_cycle(ns_tabstack *ts, int32_t dir)
{
    if (!ts || !ts->count || !dir) return;
    uint32_t a = ts->active < ts->count ? ts->active : 0;
    ts->active = (uint32_t)(((int64_t)a + (dir > 0 ? 1 : -1) + ts->count) % ts->count);
}

ns_status ns_tabstack_close(ns_tabstack *ts, uint32_t i)
{
    if (!ts || i >= ts->count || !(ts->tabs[i].flags & NS_TAB_CLOSABLE))
        return SDL_SetError("Tab cannot be closed"), NS_ERROR;
    memmove(&ts->tabs[i], &ts->tabs[i + 1], (ts->count - i - 1) * sizeof ts->tabs[0]);
    --ts->count;
    if (ts->active > i) --ts->active;
    else if (ts->active == i && ts->active >= ts->count) ts->active = ts->count ? ts->count - 1 : 0;
    if (!ts->count) ts->active = 0; /* none: active == count */
    return NS_OK;
}

uint32_t ns_tabstack_active_key(const ns_tabstack *ts, uint64_t *key)
{
    if (!ts || ts->active >= ts->count) return 0;
    if (key) *key = ts->tabs[ts->active].key;
    return 1;
}

static size_t strip_tabs(const ns_tabstack *ts, ns_tab *out)
{
    for (uint32_t i = 0; i < ts->count; ++i)
        out[i] = (ns_tab){{ts->tabs[i].label, ts->tabs[i].label_len}, ts->tabs[i].flags};
    return ts->count;
}

uint32_t ns_tabstack_event(ns_tabstack *ts, const ns_rect *row, float em, const ns_event *e, ns_tabstack_outcome *o)
{
    if (o) *o = (ns_tabstack_outcome){0};
    if (!ts || !row || !e) return NS_TABSTACK_NONE;
    ns_tab tabs[NS_TABSTACK_MAX];
    size_t n = strip_tabs(ts, tabs), i = 0;
    uint32_t k = ns_tabstrip_event(&ts->strip, tabs, n, row, em, e, &i);
    uint32_t kind = NS_TABSTACK_NONE;
    if (k == NS_TABS_SELECTED) {
        ts->active = (uint32_t)i;
        kind = NS_TABSTACK_SELECTED;
        if (o) o->key = ts->tabs[i].key;
    } else if (k == NS_TABS_CLOSE_REQUESTED) {
        if (o) o->key = ts->tabs[i].key;
        if (ns_tabstack_close(ts, (uint32_t)i) != NS_OK) return NS_TABSTACK_CONSUMED;
        kind = NS_TABSTACK_CLOSED;
    } else if (k == NS_TABS_CONSUMED) kind = NS_TABSTACK_CONSUMED;
    if (o && kind) {
        o->kind = kind;
        o->home_active = (ts->options & NS_TABSTACK_HOME) && ts->active == 0 && ts->count;
    }
    return kind;
}

ns_status ns_tabstack_draw(ns_app *app, const ns_tabstack *ts, const ns_rect *row, float em, float scale)
{
    if (!ts) return SDL_InvalidParamError("tabstack"), NS_ERROR;
    ns_tab tabs[NS_TABSTACK_MAX];
    size_t n = strip_tabs(ts, tabs);
    return ns_tabstrip_draw(app, &ts->strip, tabs, n, ts->active, row, em, scale);
}

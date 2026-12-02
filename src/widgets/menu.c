#include "widgets/draw.h"

static const ns_color PANEL = {0x1b, 0x1f, 0x27, 252}, BORDER = {0x3a, 0x44, 0x55, 255};
static const ns_color SELECTED = {0x2b, 0x3a, 0x52, 255}, SHADOW = {0, 0, 0, 110};

void ns_menu_open(ns_menu *m, float x, float y)
{
    if (m) *m = (ns_menu){1, x, y, -1};
}

static float row_h(float em, uint32_t flags) { return flags & NS_MENU_SEPARATOR ? SDL_roundf(em * 0.6f) : em * 1.6f; }
static bool enabled(const ns_menu_item *it) { return !(it->flags & (NS_MENU_SEPARATOR | NS_MENU_DISABLED)); }
static bool ok(const ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *b, float em)
{
    return m && (items || !n) && n <= NS_MENU_MAX_ITEMS && b && em > 0;
}

static ns_rect rect_of(ns_app *app, const ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *b, float em)
{
    float w = 24 + 21 * em * 0.62f, h = 8;
    for (size_t i = 0; i < n; ++i) {
        h += row_h(em, items[i].flags);
        float lw = app ? ns_width(app, items[i].label.data, items[i].label.len, em) : 0;
        float sw = app && items[i].shortcut.len ? ns_width(app, items[i].shortcut.data, items[i].shortcut.len, em) + 24 : 0;
        w = SDL_max(w, 24 + lw + sw);
    }
    w = SDL_min(w, b->w);
    h = SDL_min(h, b->h);
    return (ns_rect){SDL_max(b->x, SDL_min(m->x, b->x + b->w - w)), SDL_max(b->y, SDL_min(m->y, b->y + b->h - h)), w, h};
}

ns_status ns_menu_rect(ns_app *app, const ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *b,
                       float em, ns_rect *out)
{
    if (!ok(m, items, n, b, em) || !out) return SDL_SetError("Invalid menu"), NS_ERROR;
    *out = rect_of(app, m, items, n, b, em);
    return NS_OK;
}

static int32_t row_at(const ns_rect *r, const ns_menu_item *items, size_t n, float em, float x, float y)
{
    if (x < r->x || x >= r->x + r->w) return -1;
    float top = r->y + 4;
    for (size_t i = 0; i < n; ++i) {
        float h = row_h(em, items[i].flags);
        if (y >= top && y < top + h) return (int32_t)i;
        top += h;
    }
    return -1;
}

static void step(ns_menu *m, const ns_menu_item *items, size_t n, int dir)
{
    int32_t at = m->selected;
    for (size_t k = 0; k < n; ++k) {
        at = at < 0 ? (dir > 0 ? 0 : (int32_t)n - 1) : (int32_t)((at + (int32_t)n + dir) % (int32_t)n);
        if (enabled(&items[at])) { m->selected = at; return; }
    }
}

static bool modifier(uint32_t key)
{
    return key == SDLK_LSHIFT || key == SDLK_RSHIFT || key == SDLK_LCTRL || key == SDLK_RCTRL ||
           key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI || key == SDLK_MODE;
}

static uint32_t closed(ns_menu *m) { m->open = 0; return NS_MENU_CLOSED; }

uint32_t ns_menu_event(ns_app *app, ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *b,
                       float em, const ns_event *e, uint32_t *action)
{
    if (!ok(m, items, n, b, em) || !e || !m->open) return NS_MENU_NONE;
    ns_rect r = rect_of(app, m, items, n, b, em);
    switch (e->type) {
    case NS_MOTION: {
        int32_t i = row_at(&r, items, n, em, e->x, e->y);
        if (i >= 0 && enabled(&items[i])) m->selected = i;
        return NS_MENU_CONSUMED;
    }
    case NS_BUTTON_DOWN: {
        if (!ns_in(&r, e->x, e->y)) return closed(m);
        int32_t i = row_at(&r, items, n, em, e->x, e->y);
        if (e->button != SDL_BUTTON_LEFT || i < 0 || !enabled(&items[i])) return NS_MENU_CONSUMED;
        if (action) *action = items[i].action_id;
        m->open = 0;
        return NS_MENU_CHOSEN;
    }
    case NS_TEXT:
        return closed(m);
    case NS_KEY_DOWN:
        if (modifier(e->key)) return NS_MENU_CONSUMED;
        if (e->action == NS_ACTION_PREVIOUS || e->action == NS_ACTION_NEXT) {
            step(m, items, n, e->action == NS_ACTION_NEXT ? 1 : -1);
            return NS_MENU_CONSUMED;
        }
        if (e->action == NS_ACTION_ACCEPT || e->action == NS_ACTION_TAB) {
            if (m->selected < 0 || (size_t)m->selected >= n || !enabled(&items[m->selected])) return NS_MENU_CONSUMED;
            if (action) *action = items[m->selected].action_id;
            m->open = 0;
            return NS_MENU_CHOSEN;
        }
        return closed(m); /* Escape and every other key close, consumed */
    }
    return NS_MENU_CONSUMED;
}

static bool draw_menu(const ns_pen *p, const ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *r, float em)
{
    NS_TRY(ns_rounded(p, (ns_rect){r->x + 1.5f, r->y + 2, r->w, r->h}, SHADOW));
    NS_TRY(ns_rounded(p, *r, PANEL));
    NS_TRY(ns_outline(p, *r, 1, BORDER));
    ns_rect clip = ns_px(p, *r);
    NS_TRY(ns_scissor_push(p->app, &clip) == NS_OK);
    float y = r->y + 4, base = SDL_roundf(em * 1.15f) + (em * 1.6f - SDL_roundf(em * 1.5f)) / 2;
    ns_color text = ns_tok(NS_THEME_CARET), dim = ns_tok(NS_THEME_TOOLBAR_DISABLED), hint = ns_tok(NS_THEME_TEXT_MUTED);
    for (size_t i = 0; i < n; ++i) {
        float h = row_h(em, items[i].flags);
        if (items[i].flags & NS_MENU_SEPARATOR) {
            if (!ns_fill(p, (ns_rect){r->x + 8, y + h / 2, r->w - 16, 1 / p->s}, BORDER)) goto fail;
        } else {
            if (m->selected == (int32_t)i && !ns_rounded(p, (ns_rect){r->x + 2, y, r->w - 4, h}, SELECTED)) goto fail;
            float sw = items[i].shortcut.len ? ns_width(p->app, items[i].shortcut.data, items[i].shortcut.len, em) : 0;
            bool on = enabled(&items[i]);
            if (!ns_label(p, r->x + 6, y + base, items[i].label.data, items[i].label.len, em,
                          r->w - 12 - (sw ? sw + 12 : 0), on ? text : dim)) goto fail;
            if (sw && !ns_label(p, r->x + r->w - 6 - sw, y + base, items[i].shortcut.data, items[i].shortcut.len,
                                em, sw + 1, on ? hint : dim)) goto fail;
        }
        y += h;
    }
    return ns_scissor_pop(p->app) == NS_OK;
fail:
    ns_scissor_pop(p->app);
    return false;
}

ns_status ns_menu_draw(ns_app *app, const ns_menu *m, const ns_menu_item *items, size_t n, const ns_rect *b,
                       float em, float scale)
{
    if (!ns_pen_ok(app, scale) || !ok(m, items, n, b, em)) return SDL_SetError("Invalid menu draw"), NS_ERROR;
    if (!m->open) return NS_OK;
    ns_pen p = {app, scale};
    ns_rect r = rect_of(app, m, items, n, b, em);
    return draw_menu(&p, m, items, n, &r, em) ? NS_OK : NS_ERROR;
}

void ns_menubar_init(ns_menubar *bar)
{
    if (bar) *bar = (ns_menubar){ .open_index = -1, .hovered = -1 };
}

static float title_w(ns_app *app, const ns_menubar_menu *mm, float em)
{
    return (app ? ns_width(app, mm->title.data, mm->title.len, em) : em * 0.6f * mm->title.len) + 20;
}

static int32_t title_at(ns_app *app, const ns_menubar_menu *menus, size_t n, const ns_rect *strip, float em,
                        float x, float y, float *left)
{
    if (!ns_in(strip, x, y)) return -1;
    float at = strip->x;
    for (size_t i = 0; i < n; ++i) {
        float w = title_w(app, &menus[i], em);
        if (x >= at && x < at + w) { if (left) *left = at; return (int32_t)i; }
        at += w;
    }
    return -1;
}

static void open_at(ns_app *app, ns_menubar *bar, const ns_menubar_menu *menus, const ns_rect *strip, float em, int32_t i)
{
    float at = strip->x;
    for (int32_t k = 0; k < i; ++k) at += title_w(app, &menus[k], em);
    bar->open_index = i;
    ns_menu_open(&bar->menu, at, strip->y + strip->h);
}

uint32_t ns_menubar_event(ns_app *app, ns_menubar *bar, const ns_menubar_menu *menus, size_t n,
                          const ns_rect *strip, const ns_rect *b, float em, const ns_event *e,
                          uint32_t *menu_id, uint32_t *action)
{
    if (!bar || (!menus && n) || !strip || !b || !e || !(em > 0)) return NS_MENU_NONE;
    int32_t hit = (e->type == NS_MOTION || e->type == NS_BUTTON_DOWN) ?
        title_at(app, menus, n, strip, em, e->x, e->y, NULL) : -1;
    if (e->type == NS_MOTION) bar->hovered = hit;
    if (e->type == NS_POINTER_LEFT) bar->hovered = -1;
    bool open = bar->open_index >= 0 && (size_t)bar->open_index < n;
    if (!open) {
        if (e->type == NS_BUTTON_DOWN && e->button == SDL_BUTTON_LEFT && hit >= 0) {
            open_at(app, bar, menus, strip, em, hit);
            return NS_MENU_CONSUMED;
        }
        return NS_MENU_NONE;
    }
    if (hit >= 0 && e->type == NS_BUTTON_DOWN) { /* a title click toggles or switches */
        if (hit == bar->open_index) { bar->open_index = -1; return NS_MENU_CLOSED; }
        open_at(app, bar, menus, strip, em, hit);
        return NS_MENU_CONSUMED;
    }
    if (hit >= 0 && e->type == NS_MOTION) {
        if (hit != bar->open_index) open_at(app, bar, menus, strip, em, hit);
        return NS_MENU_CONSUMED;
    }
    if (e->type == NS_KEY_DOWN && !e->mod && (e->key == SDLK_LEFT || e->key == SDLK_RIGHT)) {
        int32_t next = (bar->open_index + (int32_t)n + (e->key == SDLK_RIGHT ? 1 : -1)) % (int32_t)n;
        open_at(app, bar, menus, strip, em, next);
        return NS_MENU_CONSUMED;
    }
    const ns_menubar_menu *mm = &menus[bar->open_index];
    uint32_t k = ns_menu_event(app, &bar->menu, mm->items, mm->count, b, em, e, action);
    if (k == NS_MENU_CHOSEN && menu_id) *menu_id = mm->menu_id;
    if (!bar->menu.open) bar->open_index = -1;
    return k ? k : NS_MENU_CONSUMED;
}

ns_status ns_menubar_draw(ns_app *app, const ns_menubar *bar, const ns_menubar_menu *menus, size_t n,
                          const ns_rect *strip, const ns_rect *b, float em, float scale)
{
    if (!ns_pen_ok(app, scale) || !bar || (!menus && n) || !strip || !b || !(em > 0))
        return SDL_SetError("Invalid menu bar draw"), NS_ERROR;
    ns_pen p = {app, scale};
    NS_TRY(ns_fill_tok(&p, *strip, NS_THEME_BACKGROUND));
    float at = strip->x, base = strip->y + strip->h / 2 + em * 0.36f;
    for (size_t i = 0; i < n; ++i) {
        float w = title_w(app, &menus[i], em);
        bool active = bar->open_index == (int32_t)i, hover = bar->hovered == (int32_t)i;
        if (active || hover)
            NS_TRY(ns_rounded(&p, (ns_rect){at + 2, strip->y + 2, w - 4, strip->h - 4},
                              ns_tok(active ? NS_THEME_SELECTION : NS_THEME_HOVER)));
        NS_TRY(ns_label(&p, at + 10, base, menus[i].title.data, menus[i].title.len, em, w - 10,
                        ns_tok(active ? NS_THEME_CARET : NS_THEME_TEXT)));
        at += w;
    }
    if (bar->open_index >= 0 && (size_t)bar->open_index < n) {
        const ns_menubar_menu *mm = &menus[bar->open_index];
        return ns_menu_draw(app, &bar->menu, mm->items, mm->count, b, em, scale);
    }
    return NS_OK;
}

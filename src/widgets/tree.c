#include "widgets/draw.h"

void ns_tree_init(ns_tree *t, uint32_t options)
{
    if (!t) return;
    *t = (ns_tree){ .options = options };
    ns_scroll_init(&t->scroll);
    ns_textfield_init(&t->filter, 0);
}

/* Editor tree_style geometry, in logical px (the editor's drawable values at 2x). */
float ns_tree_row_height(float em) { return SDL_roundf(em * 1.4f) + 4; }
static float unit(float em) { return em / 16; }
static float indent(uint32_t depth, float em) { return 8 + depth * 22 * unit(em); }

typedef struct { ns_rect field, list, footer; float row; } layout;
static layout lay(const ns_tree *t, const ns_rect *r, float em)
{
    layout l = { .row = ns_tree_row_height(em) };
    float top = r->y, bottom = r->y + r->h - l.row;
    if (t->options & NS_TREE_FILTER_FIELD) {
        l.field = (ns_rect){r->x + 8, r->y + 4, r->w - 16, l.row};
        top += l.row + 8;
    }
    l.list = (ns_rect){r->x, top, r->w, SDL_max(0.0f, bottom - top)};
    l.footer = (ns_rect){r->x, bottom, r->w, l.row};
    return l;
}

static size_t find_id(const ns_tree_row *rows, size_t n, uint64_t id)
{
    for (size_t i = 0; i < n; ++i) if (rows[i].id == id) return i;
    return SIZE_MAX;
}
static size_t current(const ns_tree *t, const ns_tree_row *rows, size_t n)
{
    return t->has_selection ? find_id(rows, n, t->selected) : SIZE_MAX;
}

ns_status ns_tree_select(ns_tree *t, uint64_t id)
{
    if (!t) return SDL_InvalidParamError("tree"), NS_ERROR;
    t->selected = id;
    t->has_selection = 1;
    return NS_OK;
}

static void select_row(ns_tree *t, const ns_tree_row *rows, size_t n, size_t i, const layout *l, bool follow)
{
    if (i >= n) return;
    ns_tree_select(t, rows[i].id);
    ns_scroll_set_extent(&t->scroll, n * l->row, l->list.h);
    if (follow) ns_scroll_reveal(&t->scroll, i * l->row, l->row, l->row);
}

static bool contains_ci(const ns_string *s, const uint8_t *q, size_t qn)
{
    for (size_t at = 0; at + qn <= s->len; ++at) {
        size_t k = 0;
        while (k < qn && SDL_tolower(s->data[at + k]) == SDL_tolower(q[k])) ++k;
        if (k == qn) return true;
    }
    return false;
}

/* Next (dir=+1) or previous visible row matching the find query, starting at from. */
static size_t find_match(const ns_tree *t, const ns_tree_row *rows, size_t n, size_t from, int dir)
{
    for (size_t k = 0; k < n; ++k) {
        size_t i = (from + n + (size_t)((int64_t)dir * (int64_t)k)) % n;
        if (contains_ci(&rows[i].label, t->find, t->find_len)) return i;
    }
    return SIZE_MAX;
}

static uint32_t out_set(ns_tree_outcome *o, uint32_t kind, uint64_t id, uint32_t expand)
{
    if (o) *o = (ns_tree_outcome){kind, id, expand};
    return kind;
}

static uint32_t toggle(ns_tree *t, const ns_tree_row *r, ns_tree_outcome *o)
{
    ns_tree_select(t, r->id);
    return out_set(o, NS_TREE_TOGGLED, r->id, !(r->flags & NS_TREE_EXPANDED));
}

static void end_find(ns_tree *t) { t->find_len = 0; t->find_saved_valid = 0; }

static uint32_t keys(ns_tree *t, const ns_tree_row *rows, size_t n, const layout *l,
                     const ns_event *e, ns_tree_outcome *o)
{
    size_t cur = current(t, rows, n);
    if (t->options & NS_TREE_FILTER_FIELD) {
        /* find is disabled: the visible filter field owns typing */
    } else if (e->type == NS_TEXT) {
        if (!n || t->find_len + e->text.len > sizeof t->find) return out_set(o, NS_TREE_CONSUMED, 0, 0);
        if (!t->find_len) {
            t->find_saved_valid = t->has_selection;
            t->find_saved = t->selected;
        }
        memcpy(t->find + t->find_len, e->text.data, e->text.len);
        t->find_len += (uint32_t)e->text.len;
        select_row(t, rows, n, find_match(t, rows, n, cur < n ? cur : 0, 1), l, true);
        return out_set(o, NS_TREE_CONSUMED, 0, 0);
    } else if (t->find_len && e->type == NS_KEY_DOWN) {
        if (e->key == SDLK_BACKSPACE) {
            while (t->find_len && (t->find[--t->find_len] & 0xc0) == 0x80) {}
            if (t->find_len) select_row(t, rows, n, find_match(t, rows, n, cur < n ? cur : 0, 1), l, true);
            return out_set(o, NS_TREE_CONSUMED, 0, 0);
        }
        if (e->action == NS_ACTION_CANCEL) {
            if (t->find_saved_valid) {
                size_t i = find_id(rows, n, t->find_saved);
                if (i < n) select_row(t, rows, n, i, l, true);
            } else t->has_selection = 0;
            end_find(t);
            return out_set(o, NS_TREE_CONSUMED, 0, 0);
        }
        if ((e->action == NS_ACTION_NEXT || e->action == NS_ACTION_PREVIOUS) && cur < n) {
            int dir = e->action == NS_ACTION_NEXT ? 1 : -1;
            select_row(t, rows, n, find_match(t, rows, n, cur + n + (size_t)dir, dir), l, true);
            return out_set(o, NS_TREE_CONSUMED, 0, 0);
        }
        end_find(t); /* any other key keeps the found selection and acts normally */
    }
    if (e->type != NS_KEY_DOWN || !n) return out_set(o, NS_TREE_NONE, 0, 0);
    size_t page = (size_t)SDL_max(1.0f, SDL_floorf(l->list.h / l->row));
    size_t to = SIZE_MAX;
    switch (e->action) {
    case NS_ACTION_PREVIOUS: to = cur < n ? (cur ? cur - 1 : 0) : 0; break;
    case NS_ACTION_NEXT: to = cur < n ? SDL_min(cur + 1, n - 1) : 0; break;
    case NS_ACTION_PAGE_UP: to = cur < n ? (cur > page ? cur - page : 0) : 0; break;
    case NS_ACTION_PAGE_DOWN: to = cur < n ? SDL_min(cur + page, n - 1) : 0; break;
    case NS_ACTION_FIRST: to = 0; break;
    case NS_ACTION_LAST: to = n - 1; break;
    case NS_ACTION_ACCEPT:
        if (cur >= n) return out_set(o, NS_TREE_CONSUMED, 0, 0);
        if (rows[cur].flags & NS_TREE_GROUP) return toggle(t, &rows[cur], o);
        return out_set(o, NS_TREE_OPENED, rows[cur].id, 0);
    }
    if (to == SIZE_MAX && !e->mod && cur < n && (e->key == SDLK_LEFT || e->key == SDLK_RIGHT)) {
        const ns_tree_row *r = &rows[cur];
        bool group = r->flags & NS_TREE_GROUP, open = r->flags & NS_TREE_EXPANDED;
        if (e->key == SDLK_LEFT) {
            if (group && open) return toggle(t, r, o);
            for (size_t i = cur; i-- > 0;)
                if (rows[i].depth < r->depth) { to = i; break; }
        } else if (group) {
            if (!open) return toggle(t, r, o);
            if (cur + 1 < n && rows[cur + 1].depth > r->depth) to = cur + 1;
        }
        if (to == SIZE_MAX) return out_set(o, NS_TREE_CONSUMED, 0, 0);
    }
    if (to == SIZE_MAX) return out_set(o, NS_TREE_NONE, 0, 0);
    select_row(t, rows, n, to, l, true);
    return out_set(o, NS_TREE_CONSUMED, 0, 0);
}

static size_t row_at(const ns_tree *t, size_t n, const layout *l, float x, float y)
{
    if (!ns_in(&l->list, x, y)) return SIZE_MAX;
    float k = SDL_floorf((y - l->list.y + ns_scroll_offset(&t->scroll)) / l->row);
    return k >= 0 && k < (float)n ? (size_t)k : SIZE_MAX;
}

uint32_t ns_tree_event(ns_app *app, ns_tree *t, const ns_tree_row *rows, size_t n,
                       const ns_rect *rect, float em, const ns_event *e, ns_tree_outcome *o)
{
    out_set(o, NS_TREE_NONE, 0, 0);
    if (!t || (!rows && n) || !rect || !e || !(em > 0)) return NS_TREE_NONE;
    layout l = lay(t, rect, em);
    ns_scroll_set_extent(&t->scroll, n * l.row, l.list.h);
    if (ns_scroll_event(&t->scroll, &l.list, e, l.row)) return out_set(o, NS_TREE_CONSUMED, 0, 0);
    if (e->type == NS_MOTION || e->type == NS_POINTER_LEFT) {
        size_t i = e->type == NS_MOTION ? row_at(t, n, &l, e->x, e->y) : SIZE_MAX;
        t->has_hover = i < n;
        if (i < n) t->hovered = rows[i].id;
        return NS_TREE_NONE; /* hover never consumes */
    }
    if (e->type == NS_BUTTON_DOWN) {
        size_t i = row_at(t, n, &l, e->x, e->y);
        if (i >= n) return NS_TREE_NONE;
        const ns_tree_row *r = &rows[i];
        bool same = t->pressed == r->id;
        t->pressed = r->id;
        end_find(t);
        ns_tree_select(t, r->id);
        if (e->button == SDL_BUTTON_RIGHT) return out_set(o, NS_TREE_CONTEXT, r->id, 0);
        if (e->button != SDL_BUTTON_LEFT) return out_set(o, NS_TREE_CONSUMED, 0, 0);
        bool group = r->flags & NS_TREE_GROUP;
        bool triangle = group && e->x < rect->x + indent(r->depth, em) + 14 * unit(em);
        bool dbl = e->clicks >= 2 && same;
        if (triangle) return toggle(t, r, o);
        if (dbl) return out_set(o, NS_TREE_OPENED, r->id, 0);
        if (group) return toggle(t, r, o);
        return out_set(o, NS_TREE_ACTIVATED, r->id, 0);
    }
    if (e->type == NS_BUTTON_UP) return NS_TREE_NONE;
    if (t->options & NS_TREE_FILTER_FIELD) {
        bool nav = e->type == NS_KEY_DOWN &&
            (e->action == NS_ACTION_PREVIOUS || e->action == NS_ACTION_NEXT || e->action == NS_ACTION_PAGE_UP ||
             e->action == NS_ACTION_PAGE_DOWN || e->action == NS_ACTION_ACCEPT ||
             (!t->filter.len && (e->key == SDLK_LEFT || e->key == SDLK_RIGHT || e->key == SDLK_HOME || e->key == SDLK_END)));
        if (!nav && (e->type == NS_TEXT || e->type == NS_KEY_DOWN || e->type == NS_COMPOSITION)) {
            uint32_t before = t->filter.len;
            uint32_t r = ns_textfield_event(app, &t->filter, e, NULL, 0);
            if (r == NS_TEXTFIELD_CANCELLED && !before) return NS_TREE_NONE;
            if (r == NS_TEXTFIELD_EDITED || r == NS_TEXTFIELD_CANCELLED) {
                if (r == NS_TEXTFIELD_CANCELLED) ns_textfield_set(&t->filter, NULL, 0);
                ns_scroll_snap(&t->scroll, 0);
                return out_set(o, NS_TREE_FILTER_CHANGED, 0, 0);
            }
            return r ? out_set(o, NS_TREE_CONSUMED, 0, 0) : NS_TREE_NONE;
        }
    }
    if (e->type == NS_TEXT || e->type == NS_KEY_DOWN) return keys(t, rows, n, &l, e, o);
    return NS_TREE_NONE;
}

static bool triangle(const ns_pen *p, float x, float cy, float u, bool open, ns_color c)
{
    /* Stepped analytic-free triangle: 5 strips, pointing right or down. */
    for (int i = 0; i < 5; ++i) {
        float len = (5 - i) * 2 * u * 0.9f, off = i * u * 0.9f;
        ns_rect r = open ? (ns_rect){x + off, cy - 2.5f * u + i * u, len, u}
                         : (ns_rect){x + i * u, cy - 4.5f * u + off, u, len};
        if (!ns_fill(p, r, c)) return false;
    }
    return true;
}

static bool folder(const ns_pen *p, float x, float cy, float u, ns_color c)
{
    return ns_fill(p, (ns_rect){x + u, cy - 7 * u, 7 * u, 3 * u}, c) &&
           ns_rounded(p, (ns_rect){x, cy - 5 * u, 17 * u, 12 * u}, c) &&
           ns_fill_tok(p, (ns_rect){x + 3 * u, cy - 2 * u, 11 * u, u}, NS_THEME_BACKGROUND);
}

static bool page_icon(const ns_pen *p, float x, float cy, float u, ns_color c)
{
    const float q[][4] = {{2, -8, 10, 1.5f}, {2, -8, 1.5f, 16}, {2, 6.5f, 13, 1.5f}, {13.5f, -4, 1.5f, 12},
                          {10, -8, 1.5f, 5}, {10, -4.5f, 5, 1.5f}, {5, 1, 6, 1}};
    for (size_t i = 0; i < sizeof q / sizeof *q; ++i)
        if (!ns_fill(p, (ns_rect){x + q[i][0] * u, cy + q[i][1] * u, q[i][2] * u, q[i][3] * u}, c)) return false;
    return true;
}

ns_status ns_tree_draw(ns_app *app, ns_tree *t, const ns_tree_row *rows, size_t n, const ns_rect *rect,
                       float em, float scale, uint32_t focused, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !t || (!rows && n) || !rect || !(em > 0))
        return SDL_SetError("Invalid tree draw"), NS_ERROR;
    ns_pen p = {app, scale};
    layout l = lay(t, rect, em);
    float u = unit(em), base = l.row * 0.5f + em * 0.36f;
    ns_scroll_set_extent(&t->scroll, n * l.row, l.list.h);
    if (ns_scroll_step(&t->scroll, now)) ns_frame_wake_at(app, now + 1);
    NS_TRY(ns_fill_tok(&p, *rect, NS_THEME_BACKGROUND));
    if (t->options & NS_TREE_FILTER_FIELD)
        NS_TRY(ns_textfield_draw(app, &t->filter, &l.field, em * 0.9f, scale, focused, now) == NS_OK);
    ns_rect clip = ns_px(&p, l.list);
    NS_TRY(ns_scissor_push(app, &clip) == NS_OK);
    float off = ns_scroll_offset(&t->scroll);
    ns_color text = ns_tok(NS_THEME_TEXT), bright = ns_tok(NS_THEME_CARET), muted = ns_tok(NS_THEME_TEXT_MUTED);
    for (size_t i = (size_t)SDL_max(0.0f, off / l.row); i < n; ++i) {
        float top = l.list.y + i * l.row - off;
        if (top >= l.list.y + l.list.h) break;
        const ns_tree_row *r = &rows[i];
        bool sel = focused ? t->has_selection && t->selected == r->id : (r->flags & NS_TREE_CURRENT) != 0;
        bool hov = t->has_hover && t->hovered == r->id;
        if ((sel || hov) && !ns_rounded(&p, (ns_rect){rect->x + 4, top + 1, rect->w - 8, l.row - 2},
                                        ns_tok(sel ? NS_THEME_SELECTION : NS_THEME_HOVER))) goto fail_list;
        if (sel && !ns_rounded(&p, (ns_rect){rect->x + 4, top + 5, 1.5f, l.row - 10}, ns_tok(NS_THEME_ACCENT))) goto fail_list;
        for (uint32_t d = 0; d < r->depth; ++d)
            if (!ns_fill_tok(&p, (ns_rect){rect->x + indent(d, em) + 2, top, 1 / scale, l.row}, NS_THEME_BORDER)) goto fail_list;
        float x = rect->x + indent(r->depth, em), cy = top + l.row / 2;
        bool group = r->flags & NS_TREE_GROUP;
        if (group) {
            if (!triangle(&p, x - 1 * u, cy, u, r->flags & NS_TREE_EXPANDED, muted) ||
                !folder(&p, x + 17 * u, cy, u, ns_tok(NS_THEME_ACCENT))) goto fail_list;
        } else {
            if (!page_icon(&p, x + 17 * u, cy, u, ns_tok(r->icon_token ? r->icon_token : NS_THEME_TEXT_MUTED))) goto fail_list;
        }
        float lx = x + 41 * u;
        if (!ns_label(&p, lx, top + base, r->label.data, r->label.len, em,
                      rect->x + rect->w - 9 - lx, sel || group ? bright : text)) goto fail_list;
    }
    NS_TRY(ns_scissor_pop(app) == NS_OK);
    NS_TRY(ns_fill_tok(&p, (ns_rect){rect->x + 8, l.footer.y, rect->w - 16, 1 / scale}, NS_THEME_BORDER));
    char foot[192];
    size_t cur = current(t, rows, n);
    bool found = cur < n && t->find_len && contains_ci(&rows[cur].label, t->find, t->find_len);
    int len = t->find_len ? SDL_snprintf(foot, sizeof foot, "find: %.*s%s", (int)t->find_len, (const char *)t->find, found ? "" : "  (no match)")
                          : SDL_snprintf(foot, sizeof foot, "%zu items", n);
    return ns_label(&p, rect->x + 8, l.footer.y + base - 1, (const uint8_t *)foot, (size_t)SDL_clamp(len, 0, (int)sizeof foot - 1),
                    em * 0.78f, rect->w - 16, t->find_len && found ? ns_tok(NS_THEME_ACCENT) : muted) ? NS_OK : NS_ERROR;
fail_list:
    ns_scissor_pop(app);
    return NS_ERROR;
}

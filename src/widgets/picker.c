#include "widgets/draw.h"
#include <stdlib.h>

#include "widgets/picker.h"

ns_picker *ns_picker_create(uint32_t options)
{
    ns_picker *p = calloc(1, sizeof *p);
    if (!p) { SDL_OutOfMemory(); return NULL; }
    p->options = options;
    ns_textfield_init(&p->query, 0);
    ns_scroll_init(&p->scroll);
    p->dirty = true;
    return p;
}

void ns_picker_destroy(ns_picker *p)
{
    if (!p) return;
    free(p->ranks);
    free(p);
}

ns_status ns_picker_open(ns_picker *p, const uint8_t *q, size_t n)
{
    if (!p) return SDL_InvalidParamError("picker"), NS_ERROR;
    if (ns_textfield_set(&p->query, q, n) != NS_OK) return NS_ERROR;
    p->dirty = true;
    p->selected = 0;
    p->has_hover = false;
    ns_scroll_snap(&p->scroll, 0);
    return NS_OK;
}

const uint8_t *ns_picker_query(const ns_picker *p, size_t *len)
{
    if (len) *len = p ? p->query.len : 0;
    return p ? p->query.text : NULL;
}

static int by_score(const void *a, const void *b)
{
    const ranked *x = a, *y = b;
    if (x->score != y->score) return x->score < y->score ? 1 : -1;
    return (x->index > y->index) - (x->index < y->index); /* source order breaks ties */
}

/* Re-rank only when the query, the entries' generation or identity changed (cache, D17). */
static bool rank(ns_picker *p, const ns_picker_view *v)
{
    if (!p->dirty && p->generation == v->generation && p->entries_seen == v->entries &&
        p->entries_seen_count == v->count) return true;
    if (v->count > UINT32_MAX || v->count > SIZE_MAX / sizeof *p->ranks)
        return SDL_OutOfMemory();
    if (v->count > p->capacity) {
        size_t max_cap = SDL_min((size_t)UINT32_MAX, SIZE_MAX / sizeof *p->ranks);
        size_t doubled = p->capacity <= max_cap / 2 ? p->capacity * 2 : max_cap;
        size_t cap = SDL_max(v->count, doubled);
        ranked *r = realloc(p->ranks, cap * sizeof *r);
        if (!r) return SDL_OutOfMemory();
        p->ranks = r;
        p->capacity = cap;
    }
    bool ws = p->options & NS_PICKER_IGNORE_QUERY_SPACES;
    p->count = 0;
    for (size_t i = 0; i < v->count; ++i) {
        int32_t score;
        const ns_string *l = &v->entries[i].label;
        if (ns_fuzzy_score(p->query.text, p->query.len, l->data, l->len, ws, &score))
            p->ranks[p->count++] = (ranked){(uint32_t)i, score};
    }
    if (p->query.len) qsort(p->ranks, p->count, sizeof *p->ranks, by_score);
    p->dirty = false;
    p->generation = v->generation;
    p->entries_seen = v->entries;
    p->entries_seen_count = v->count;
    if (p->selected >= p->count) p->selected = p->count ? p->count - 1 : 0;
    return true;
}

size_t ns_picker_match_count(ns_picker *p, const ns_picker_view *v)
{
    return p && v && (v->entries || !v->count) && rank(p, v) ? p->count : 0;
}

static float line_h(float em) { return SDL_roundf(em * 1.5f); }
static const float PAD = 5; /* the editor's 10 drawable px at 2x */

static ns_rect panel(const ns_picker *p, const ns_picker_view *v)
{
    float inner_w = SDL_max(0.0f, v->area.w - 8), w = SDL_min(inner_w, SDL_max(260.0f, inner_w * 0.62f));
    size_t rows = SDL_min(p->count, (size_t)NS_PICKER_MAX_VISIBLE);
    return (ns_rect){v->area.x + SDL_roundf((inner_w - w) * 0.5f), v->area.y, w, 2 * PAD + line_h(v->font_px) * (1 + rows)};
}

static bool valid(const ns_picker *p, const ns_picker_view *v)
{
    return p && v && (v->entries || !v->count) && v->font_px > 0;
}

ns_status ns_picker_rect(ns_picker *p, const ns_picker_view *v, ns_rect *out)
{
    if (!valid(p, v) || !out || !rank(p, v)) return SDL_SetError("Invalid picker view"), NS_ERROR;
    *out = panel(p, v);
    return NS_OK;
}

static ns_rect list_rect(const ns_picker *p, const ns_picker_view *v, const ns_rect *r)
{
    float lh = line_h(v->font_px);
    size_t rows = SDL_min(p->count, (size_t)NS_PICKER_MAX_VISIBLE);
    return (ns_rect){r->x, r->y + PAD + lh, r->w, lh * rows};
}

static void follow(ns_picker *p, const ns_picker_view *v, const ns_rect *list)
{
    float lh = line_h(v->font_px);
    ns_scroll_set_extent(&p->scroll, p->count * lh, list->h);
    ns_scroll_reveal(&p->scroll, p->selected * lh, lh, 0);
}

static uint32_t out_set(ns_picker_outcome *o, uint32_t kind, const ns_picker *p, const ns_picker_view *v, bool entry)
{
    if (o) {
        *o = (ns_picker_outcome){ .kind = kind, .index = SIZE_MAX };
        if (entry && p->selected < p->count) {
            o->index = p->ranks[p->selected].index;
            o->id = v->entries[o->index].id;
        }
    }
    return kind;
}

uint32_t ns_picker_event(ns_app *app, ns_picker *p, const ns_picker_view *v, const ns_event *e, ns_picker_outcome *o)
{
    if (o) *o = (ns_picker_outcome){ .index = SIZE_MAX };
    if (!valid(p, v) || !e || !rank(p, v)) return NS_PICKER_NONE;
    ns_rect r = panel(p, v), list = list_rect(p, v, &r);
    float lh = line_h(v->font_px);
    ns_scroll_set_extent(&p->scroll, p->count * lh, list.h);
    if (ns_scroll_event(&p->scroll, &list, e, lh)) return out_set(o, NS_PICKER_CONSUMED, p, v, false);
    if (e->type == NS_MOTION || e->type == NS_BUTTON_DOWN) {
        bool inside = ns_in(&list, e->x, e->y);
        float k = SDL_floorf((e->y - list.y + ns_scroll_offset(&p->scroll)) / lh);
        p->has_hover = inside && k >= 0 && k < (float)p->count;
        if (p->has_hover) p->hovered = (size_t)k;
        if (e->type == NS_BUTTON_DOWN) {
            if (!ns_in(&r, e->x, e->y)) return out_set(o, NS_PICKER_CANCELLED, p, v, false);
            if (p->has_hover && e->button == SDL_BUTTON_LEFT) { /* single click accepts */
                p->selected = p->hovered;
                return out_set(o, NS_PICKER_ACCEPTED, p, v, true);
            }
        }
        return out_set(o, NS_PICKER_CONSUMED, p, v, false);
    }
    if (e->type == NS_KEY_DOWN) {
        size_t page = NS_PICKER_MAX_VISIBLE, last = p->count ? p->count - 1 : 0;
        bool moved = true;
        switch (e->action) {
        case NS_ACTION_PREVIOUS: p->selected = p->selected ? p->selected - 1 : 0; break;
        case NS_ACTION_NEXT: p->selected = SDL_min(p->selected + 1, last); break;
        case NS_ACTION_PAGE_UP: p->selected = p->selected > page ? p->selected - page : 0; break;
        case NS_ACTION_PAGE_DOWN: p->selected = SDL_min(p->selected + page, last); break;
        default: moved = false;
        }
        if (moved) { follow(p, v, &list); return out_set(o, NS_PICKER_CONSUMED, p, v, false); }
        if (e->action == NS_ACTION_ACCEPT) {
            if (p->count) return out_set(o, NS_PICKER_ACCEPTED, p, v, true);
            if ((p->options & NS_PICKER_CREATE_ON_UNMATCHED_ENTER) && p->query.len)
                return out_set(o, NS_PICKER_CREATE, p, v, false);
            return out_set(o, NS_PICKER_CONSUMED, p, v, false);
        }
        if (e->action == NS_ACTION_CANCEL) return out_set(o, NS_PICKER_CANCELLED, p, v, false);
        if (e->action == NS_ACTION_TAB) {
            if (!(p->options & NS_PICKER_TAB_INTO_QUERY) || p->selected >= p->count)
                return out_set(o, NS_PICKER_CONSUMED, p, v, false);
            const ns_string *l = &v->entries[p->ranks[p->selected].index].label;
            size_t keep = SDL_min(l->len, (size_t)NS_TEXTFIELD_CAPACITY);
            while (keep < l->len && keep > 0 && (l->data[keep] & 0xc0) == 0x80) --keep;
            if (ns_textfield_set(&p->query, l->data, keep) != NS_OK)
                return out_set(o, NS_PICKER_CONSUMED, p, v, false);
            p->dirty = true;
            uint32_t k = out_set(o, NS_PICKER_COMPLETED, p, v, true);
            rank(p, v);
            p->selected = 0;
            ns_scroll_snap(&p->scroll, 0);
            return k;
        }
    }
    if (e->type == NS_TEXT || e->type == NS_KEY_DOWN || e->type == NS_COMPOSITION) {
        uint32_t k = ns_textfield_event(app, &p->query, e, NULL, 0);
        if (k == NS_TEXTFIELD_EDITED) {
            p->dirty = true;
            p->selected = 0;
            p->has_hover = false;
            ns_scroll_snap(&p->scroll, 0);
            rank(p, v);
            return out_set(o, NS_PICKER_QUERY_CHANGED, p, v, false);
        }
    }
    /* The overlay consumes everything while open (§0 routing). */
    return out_set(o, NS_PICKER_CONSUMED, p, v, false);
}

/* Paths too long for the row keep the filename: dir…/name (editor drawPickerPath). */
static bool path_label(const ns_pen *pen, float x, float base, const ns_string *s, float em, float right, ns_color c)
{
    float avail = right - x;
    if (avail <= 0) return true;
    if (ns_width(pen->app, s->data, s->len, em) <= avail)
        return ns_label(pen, x, base, s->data, s->len, em, avail, c);
    size_t slash = s->len;
    while (slash > 0 && s->data[slash - 1] != '/') --slash;
    if (!slash) return ns_label(pen, x, base, s->data, s->len, em, avail, c);
    const uint8_t *name = s->data + slash;
    size_t name_len = s->len - slash;
    float name_w = ns_width(pen->app, name, name_len, em), sep = ns_width(pen->app, (const uint8_t *)"/", 1, em);
    if (name_w + sep >= avail) return ns_label(pen, x, base, name, name_len, em, avail, c);
    float name_x = right - name_w, sep_x = name_x - sep;
    return ns_label(pen, x, base, s->data, slash - 1, em, sep_x - x, c) &&
           ns_label(pen, sep_x, base, (const uint8_t *)"/", 1, em, sep + 1, c) &&
           ns_label(pen, name_x, base, name, name_len, em, name_w + 1, c);
}

ns_status ns_picker_draw(ns_app *app, ns_picker *p, const ns_picker_view *v, float scale, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !valid(p, v) || !rank(p, v)) return SDL_SetError("Invalid picker draw"), NS_ERROR;
    ns_pen pen = {app, scale};
    ns_rect r = panel(p, v), list = list_rect(p, v, &r);
    float em = v->font_px, lh = line_h(em), base = SDL_roundf(em * 1.15f);
    ns_scroll_set_extent(&p->scroll, p->count * lh, list.h);
    if (ns_scroll_step(&p->scroll, now)) ns_frame_wake_at(app, now + 1);
    /* Editor picker colours. */
    const ns_color border = {0x3a, 0x44, 0x55, 255}, fill = {0x1b, 0x1f, 0x27, 252};
    const ns_color hover = {0x24, 0x2b, 0x38, 255}, sel = {0x2b, 0x3a, 0x52, 255};
    const ns_color prompt_c = {0x7a, 0xb8, 0xf0, 255}, detail_c = {0x6a, 0x73, 0x7d, 255};
    ns_color text = ns_tok(NS_THEME_TEXT), bright = ns_tok(NS_THEME_CARET);
    float px1 = 1 / scale;
    NS_TRY(ns_fill(&pen, (ns_rect){r.x - px1, r.y - px1, r.w + 2 * px1, r.h + 2 * px1}, border));
    NS_TRY(ns_fill(&pen, r, fill));
    float tx = r.x + PAD, qb = r.y + PAD + base;
    float prompt_w = ns_width(app, v->prompt.data, v->prompt.len, em);
    NS_TRY(ns_label(&pen, tx, qb, v->prompt.data, v->prompt.len, em, r.w, prompt_c));
    char count_buf[48];
    ns_string count = v->status;
    if (!count.len) {
        int n = SDL_snprintf(count_buf, sizeof count_buf, "%zu/%zu", p->count, v->count);
        count = (ns_string){(const uint8_t *)count_buf, (size_t)SDL_clamp(n, 0, (int)sizeof count_buf - 1)};
    }
    float count_w = ns_width(app, count.data, count.len, em);
    float qx = tx + prompt_w, avail = SDL_max(0.0f, r.x + r.w - PAD - count_w - 4 - qx);
    float caret_x = ns_width(app, p->query.text, p->query.caret, em);
    float qscroll = SDL_max(0.0f, caret_x + 2 - avail);
    ns_rect qclip = ns_px(&pen, (ns_rect){qx, r.y + 1, avail, lh + PAD});
    NS_TRY(ns_scissor_push(app, &qclip) == NS_OK);
    bool ok = (!p->query.len ||
               ns_text_run(app, (qx - qscroll) * scale, qb * scale, p->query.text, p->query.len, em * scale, &text) == NS_OK) &&
              ns_fill(&pen, (ns_rect){qx + caret_x - qscroll + 0.5f, r.y + PAD + 1.5f, 1, lh - 3}, ns_tok(NS_THEME_CARET));
    if (ns_scissor_pop(app) != NS_OK || !ok) return NS_ERROR;
    NS_TRY(ns_label(&pen, r.x + r.w - PAD - count_w, qb, count.data, count.len, em, count_w + 1, detail_c));
    ns_rect lclip = ns_px(&pen, list);
    NS_TRY(ns_scissor_push(app, &lclip) == NS_OK);
    float off = ns_scroll_offset(&p->scroll);
    for (size_t i = (size_t)SDL_max(0.0f, off / lh); i < p->count; ++i) {
        float y = list.y + i * lh - off;
        if (y >= list.y + list.h) break;
        const ns_picker_entry *en = &v->entries[p->ranks[i].index];
        bool is_sel = i == p->selected, is_hov = p->has_hover && p->hovered == i && !is_sel;
        if ((is_hov || is_sel) && !ns_fill(&pen, (ns_rect){r.x + px1, y, r.w - 2 * px1, lh}, is_sel ? sel : hover)) goto fail_list;
        float right = r.x + r.w - PAD;
        if (en->detail.len) {
            float dw = ns_width(app, en->detail.data, en->detail.len, em), dx = SDL_max(tx, right - dw);
            if (!ns_label(&pen, dx, y + base, en->detail.data, en->detail.len, em, right - dx, detail_c)) goto fail_list;
            right = SDL_max(tx, dx - 8);
        }
        if (!path_label(&pen, tx, y + base, &en->label, em, right, is_sel ? bright : text)) goto fail_list;
    }
    return ns_scissor_pop(app);
fail_list:
    ns_scissor_pop(app);
    return NS_ERROR;
}

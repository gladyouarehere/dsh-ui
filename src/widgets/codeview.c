#include "widgets/draw.h"

/* RE pane geometry: rows round(1.35 em), monospace cells 0.6 em. */
static float row_h(float em) { return SDL_roundf(em * 1.35f); }
static float cell(float em) { return em * 0.6f; }
static const float PAD = 6;

void ns_codeview_init(ns_codeview *cv, float font_px)
{
    if (!cv) return;
    *cv = (ns_codeview){ .font_px = font_px, .default_font_px = font_px };
    ns_scroll_init(&cv->scroll);
    ns_scroll_init(&cv->hscroll);
    cv->hscroll.horizontal = 1;
}

float ns_codeview_row_height(const ns_codeview *cv) { return cv ? row_h(cv->font_px) : 0; }

typedef struct { ns_rect text; float x0, lh, cw; } geo;
static geo layout(const ns_codeview *cv, const ns_codeview_view *v)
{
    float cw = cell(cv->font_px), gutter = v->gutter_columns ? v->gutter_columns * cw + 2 * PAD : PAD;
    geo g = { .lh = row_h(cv->font_px), .cw = cw };
    g.text = (ns_rect){v->rect.x + gutter, v->rect.y, SDL_max(0.0f, v->rect.w - gutter), v->rect.h};
    g.x0 = g.text.x - ns_scroll_offset(&cv->hscroll);
    return g;
}

static void bounds(ns_codeview *cv, const ns_codeview_view *v, const geo *g)
{
    ns_scroll_set_extent(&cv->scroll, (float)v->row_count * g->lh, v->rect.h);
    ns_scroll_set_extent(&cv->hscroll, v->max_columns * g->cw + 4 * g->cw, g->text.w);
}

void ns_codeview_visible(ns_codeview *cv, const ns_codeview_view *v, uint64_t *first, size_t *count)
{
    if (first) *first = 0;
    if (count) *count = 0;
    if (!cv || !v || !(cv->font_px > 0)) return;
    geo g = layout(cv, v);
    bounds(cv, v, &g);
    float off = ns_scroll_offset(&cv->scroll);
    uint64_t f = (uint64_t)SDL_max(0.0f, SDL_floorf(off / g.lh));
    uint64_t n = (uint64_t)SDL_ceilf(v->rect.h / g.lh) + 1;
    if (f > v->row_count) f = v->row_count;
    if (n > v->row_count - f) n = v->row_count - f;
    if (first) *first = f;
    if (count) *count = (size_t)n;
}

void ns_codeview_reset(ns_codeview *cv)
{
    if (!cv) return;
    ns_scroll_snap(&cv->scroll, 0);
    ns_scroll_snap(&cv->hscroll, 0);
    cv->has_selection = cv->selecting = cv->flashing = 0;
    ns_hover_word_clear(&cv->hover);
}

void ns_codeview_jump(ns_codeview *cv, const ns_codeview_view *v, uint64_t row, uint32_t snap, uint64_t now)
{
    if (!cv || !v) return;
    geo g = layout(cv, v);
    bounds(cv, v, &g);
    ns_scroll_center(&cv->scroll, (float)row * g.lh, g.lh);
    if (snap) ns_scroll_snap(&cv->scroll, cv->scroll.spring.target);
    cv->flash_row = row;
    cv->flash_ns = now;
    cv->flashing = 1;
}

/* Display cells before byte `at` (tabs to 4-column stops, as ns_text_run). */
static uint32_t cells_to(const ns_string *t, uint32_t at)
{
    uint32_t col = 0;
    for (uint32_t i = 0; i < at && i < t->len; ++i) {
        if ((t->data[i] & 0xc0) == 0x80) continue;
        col += t->data[i] == '\t' ? 4 - col % 4 : 1;
    }
    return col;
}
/* Byte whose cell holds column c (end of text past the last cell). */
static uint32_t byte_at_cell(const ns_string *t, float c)
{
    uint32_t col = 0;
    for (uint32_t i = 0; i < t->len; ++i) {
        if ((t->data[i] & 0xc0) == 0x80) continue;
        uint32_t w = t->data[i] == '\t' ? 4 - col % 4 : 1;
        if (c < col + w) return i;
        col += w;
    }
    return (uint32_t)t->len;
}

static const ns_code_row *row_of(const ns_code_row *rows, uint64_t first, size_t n, uint64_t r)
{
    return r >= first && r - first < n ? &rows[r - first] : NULL;
}

static bool point_at(const ns_codeview *cv, const ns_codeview_view *v, const geo *g, const ns_code_row *rows,
                     uint64_t first, size_t n, float x, float y, ns_code_point *p, bool clamp)
{
    if (!clamp && !ns_in(&v->rect, x, y)) return false;
    if (!v->row_count) return false;
    float k = SDL_floorf((y - v->rect.y + ns_scroll_offset(&cv->scroll)) / g->lh);
    if (k < 0) { if (!clamp) return false; k = 0; }
    if (k >= (float)v->row_count) { if (!clamp) return false; k = (float)(v->row_count - 1); }
    const ns_code_row *r = row_of(rows, first, n, (uint64_t)k);
    if (!r) return false;
    p->row = (uint64_t)k;
    p->column = byte_at_cell(&r->text, SDL_max(0.0f, (x - g->x0) / g->cw));
    return true;
}

static size_t span_at(const ns_code_row *r, uint32_t col)
{
    if (!r->spans) return SIZE_MAX;
    for (size_t i = 0; i < r->span_count; ++i)
        if (col >= r->spans[i].start && col < r->spans[i].end) return i;
    return SIZE_MAX;
}

static bool before(ns_code_point a, ns_code_point b) { return a.row < b.row || (a.row == b.row && a.column < b.column); }

static uint32_t out_set(ns_code_outcome *o, uint32_t kind, ns_code_point p, size_t span)
{
    if (o) *o = (ns_code_outcome){kind, p, span};
    return kind;
}

uint32_t ns_codeview_event(ns_codeview *cv, const ns_codeview_view *v, const ns_code_row *rows, uint64_t first,
                           size_t n, const ns_event *e, ns_code_outcome *o)
{
    ns_code_point none = {0, 0}, p;
    out_set(o, NS_CODE_NONE, none, SIZE_MAX);
    if (!cv || !v || (!rows && n) || !e) return NS_CODE_NONE;
    geo g = layout(cv, v);
    bounds(cv, v, &g);
    /* Zoom per pane: Ctrl+=/-/0 while focused, Ctrl+wheel under the pointer. */
    if (e->action == NS_ACTION_ZOOM_IN || e->action == NS_ACTION_ZOOM_OUT || e->action == NS_ACTION_ZOOM_RESET ||
        (e->action == NS_ACTION_ZOOM_WHEEL && ns_in(&v->rect, e->x, e->y))) {
        float top_row = ns_scroll_offset(&cv->scroll) / g.lh;
        cv->font_px = e->action == NS_ACTION_ZOOM_RESET ? cv->default_font_px :
            ns_zoom_step(cv->font_px, e->action == NS_ACTION_ZOOM_IN ? 1 : e->action == NS_ACTION_ZOOM_OUT ? -1 : e->dy > 0 ? 1 : -1);
        g = layout(cv, v);
        bounds(cv, v, &g);
        ns_scroll_snap(&cv->scroll, top_row * g.lh); /* keep the top row in place */
        return out_set(o, NS_CODE_CONSUMED, none, SIZE_MAX);
    }
    if (e->type == NS_WHEEL) {
        bool moved = ns_scroll_event(&cv->scroll, &v->rect, e, g.lh) | ns_scroll_event(&cv->hscroll, &v->rect, e, g.cw * 2);
        return out_set(o, moved ? NS_CODE_CONSUMED : NS_CODE_NONE, none, SIZE_MAX);
    }
    if (e->type == NS_MOTION) {
        bool hit = point_at(cv, v, &g, rows, first, n, e->x, e->y, &p, cv->selecting);
        if (hit && !cv->selecting) {
            const ns_code_row *r = row_of(rows, first, n, p.row);
            ns_hover_word_point(&cv->hover, r->text.data, r->text.len, p.column, e->timestamp_ns ? e->timestamp_ns : cv->now_ns);
        }
        if (cv->selecting && hit && (p.row != cv->cursor.row || p.column != cv->cursor.column)) {
            cv->cursor = p;
            cv->has_selection = cv->anchor.row != p.row || cv->anchor.column != p.column;
            return out_set(o, NS_CODE_SELECTION_CHANGED, p, SIZE_MAX);
        }
        return NS_CODE_NONE; /* hover never consumes */
    }
    if (e->type == NS_BUTTON_DOWN) {
        if (!point_at(cv, v, &g, rows, first, n, e->x, e->y, &p, false)) return NS_CODE_NONE;
        const ns_code_row *r = row_of(rows, first, n, p.row);
        size_t span = span_at(r, p.column);
        if (e->button == SDL_BUTTON_RIGHT) return out_set(o, NS_CODE_CONTEXT, p, span);
        if (e->button != SDL_BUTTON_LEFT) return out_set(o, NS_CODE_CONSUMED, p, span);
        size_t a, b;
        if (e->clicks >= 2 && ns_word_at(r->text.data, r->text.len, p.column, &a, &b)) {
            cv->anchor = (ns_code_point){p.row, (uint32_t)a};
            cv->cursor = (ns_code_point){p.row, (uint32_t)b};
            cv->has_selection = 1;
            cv->selecting = 0;
            return out_set(o, NS_CODE_SELECTION_CHANGED, p, span);
        }
        /* a plain click clears the selection and starts a drag */
        cv->anchor = cv->cursor = p;
        cv->has_selection = 0;
        cv->selecting = 1;
        return out_set(o, NS_CODE_CLICKED, p, span);
    }
    if (e->type == NS_BUTTON_UP && cv->selecting && e->button == SDL_BUTTON_LEFT) {
        cv->selecting = 0;
        return out_set(o, cv->has_selection ? NS_CODE_SELECTION_CHANGED : NS_CODE_CONSUMED, cv->cursor, SIZE_MAX);
    }
    if (e->type == NS_FOCUS_LOST) cv->selecting = 0;
    if (e->type == NS_KEY_DOWN) {
        bool ctrl = e->mod & SDL_KMOD_CTRL;
        if (ctrl && e->key == SDLK_C && !(e->mod & SDL_KMOD_ALT))
            return out_set(o, cv->has_selection ? NS_CODE_COPY : NS_CODE_CONSUMED, cv->cursor, SIZE_MAX);
        float page = SDL_max(g.lh, v->rect.h - g.lh), t = cv->scroll.spring.target, to = t;
        switch (e->action) {
        case NS_ACTION_PREVIOUS: to = t - g.lh; break;
        case NS_ACTION_NEXT: to = t + g.lh; break;
        case NS_ACTION_PAGE_UP: to = t - page; break;
        case NS_ACTION_PAGE_DOWN: to = t + page; break;
        case NS_ACTION_FIRST: to = 0; break;
        case NS_ACTION_LAST: to = (float)v->row_count * g.lh; break;
        default: return NS_CODE_NONE;
        }
        ns_scroll_reveal(&cv->scroll, to, v->rect.h, 0);
        return out_set(o, NS_CODE_CONSUMED, none, SIZE_MAX);
    }
    return NS_CODE_NONE;
}

static void ordered(const ns_codeview *cv, ns_code_point *a, ns_code_point *b)
{
    *a = before(cv->cursor, cv->anchor) ? cv->cursor : cv->anchor;
    *b = before(cv->cursor, cv->anchor) ? cv->anchor : cv->cursor;
}

ns_status ns_codeview_copy(ns_app *app, const ns_codeview *cv, const ns_code_row *rows, uint64_t first, size_t n,
                           size_t *copied)
{
    if (copied) *copied = 0;
    if (!cv || (!rows && n)) return SDL_InvalidParamError("codeview"), NS_ERROR;
    if (!cv->has_selection) return NS_OK;
    ns_code_point a, b;
    ordered(cv, &a, &b);
    if (!row_of(rows, first, n, a.row) || !row_of(rows, first, n, b.row))
        return SDL_SetError("Copy needs rows covering the selection"), NS_ERROR;
    size_t total = 1;
    for (uint64_t r = a.row; r <= b.row; ++r) total += rows[r - first].text.len + 1;
    char *buf = SDL_malloc(total); /* user action, not the frame path */
    if (!buf) return SDL_OutOfMemory(), NS_ERROR;
    size_t used = 0;
    for (uint64_t r = a.row; r <= b.row; ++r) {
        const ns_string *t = &rows[r - first].text;
        size_t s = r == a.row ? SDL_min((size_t)a.column, t->len) : 0, e = r == b.row ? SDL_min((size_t)b.column, t->len) : t->len;
        if (r != a.row) buf[used++] = '\n';
        if (e > s) { memcpy(buf + used, t->data + s, e - s); used += e - s; }
    }
    buf[used] = 0;
    bool ok = !memchr(buf, 0, used) && app && SDL_SetClipboardText(buf);
    SDL_free(buf);
    if (!ok) return SDL_SetError("Clipboard unavailable"), NS_ERROR;
    if (copied) *copied = used;
    return NS_OK;
}

static bool band(const ns_pen *p, const geo *g, const ns_string *t, float y, uint32_t s, uint32_t e, ns_color c)
{
    float x = g->x0 + cells_to(t, s) * g->cw, w = (cells_to(t, e) - cells_to(t, s)) * g->cw;
    return ns_fill(p, (ns_rect){x, y, w, g->lh}, c);
}

ns_status ns_codeview_draw(ns_app *app, ns_codeview *cv, const ns_codeview_view *v, const ns_code_row *rows,
                           uint64_t first, size_t n, uint32_t focused, float scale, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !cv || !v || (!rows && n)) return SDL_SetError("Invalid code view draw"), NS_ERROR;
    ns_pen p = {app, scale};
    cv->now_ns = now;
    geo g = layout(cv, v);
    bounds(cv, v, &g);
    if (ns_scroll_step(&cv->scroll, now) | ns_scroll_step(&cv->hscroll, now)) ns_frame_wake_at(app, now + 1);
    g = layout(cv, v);
    const uint8_t *word = NULL;
    size_t wl = 0;
    uint64_t wake;
    ns_hover_word_lit(&cv->hover, now, &word, &wl, &wake);
    if (wake) ns_frame_wake_at(app, wake);
    float flash = cv->flashing ? ns_jump_flash_alpha(now > cv->flash_ns ? now - cv->flash_ns : 0) : 0;
    if (cv->flashing && flash <= 0) cv->flashing = 0;
    if (cv->flashing) ns_frame_wake_at(app, now + 1);
    ns_code_point sa, sb;
    ordered(cv, &sa, &sb);
    NS_TRY(ns_fill_tok(&p, v->rect, NS_THEME_SURFACE));
    ns_rect clip = ns_px(&p, v->rect);
    NS_TRY(ns_scissor_push(app, &clip) == NS_OK);
    float off = ns_scroll_offset(&cv->scroll), em = cv->font_px, base = SDL_roundf(em * 1.05f);
    ns_rect text_clip = ns_px(&p, g.text);
    for (size_t i = 0; i < n; ++i) {
        uint64_t r = first + i;
        const ns_code_row *row = &rows[i];
        float y = v->rect.y + (float)r * g.lh - off;
        if (y >= v->rect.y + v->rect.h || y + g.lh <= v->rect.y) continue;
        if (row->flags & NS_CODE_ROW_CURRENT) { if (!ns_fill_tok(&p, (ns_rect){v->rect.x, y, v->rect.w, g.lh}, NS_THEME_SELECTION)) goto fail_outer; }
        else if (row->flags & NS_CODE_ROW_TINT) { if (!ns_fill_tok(&p, (ns_rect){v->rect.x, y, v->rect.w, g.lh}, NS_THEME_HOVER)) goto fail_outer; }
        if (cv->flashing && r == cv->flash_row) {
            ns_color c = ns_tok(NS_THEME_ACCENT);
            c.a = (uint8_t)(64 * flash);
            if (!ns_fill(&p, (ns_rect){v->rect.x, y, v->rect.w, g.lh}, c)) goto fail_outer;
        }
        if (v->gutter_columns && row->gutter.len &&
            !ns_label(&p, v->rect.x + PAD, y + base, row->gutter.data, row->gutter.len, em, v->gutter_columns * g.cw,
                      ns_tok(NS_THEME_TEXT_MUTED))) goto fail_outer;
        if (ns_scissor_push(app, &text_clip) != NS_OK) goto fail_outer;
        size_t scount = row->spans ? row->span_count : 0;
        for (size_t k = 0; k < scount; ++k) {
            const ns_code_span *s = &row->spans[k];
            if (s->mark >= 0 && s->mark < (int32_t)NS_CODEVIEW_MARKS && s->end > s->start && s->end <= row->text.len)
                if (!band(&p, &g, &row->text, y, s->start, s->end, ns_tok(NS_THEME_MARK_AMBER + (uint32_t)s->mark))) goto fail_inner;
        }
        for (size_t at = 0; word && (at = ns_word_find(row->text.data, row->text.len, word, wl, at)) != SIZE_MAX; at += wl)
            if (!band(&p, &g, &row->text, y, (uint32_t)at, (uint32_t)(at + wl), ns_tok(NS_THEME_HOVER_MATCH))) goto fail_inner;
        if (cv->has_selection && r >= sa.row && r <= sb.row) {
            uint32_t s = r == sa.row ? sa.column : 0, e = r == sb.row ? sb.column : (uint32_t)row->text.len;
            float extra = r != sb.row ? g.cw : 0; /* a selected line break shows as one cell */
            float x = g.x0 + cells_to(&row->text, s) * g.cw, w = (cells_to(&row->text, e) - cells_to(&row->text, s)) * g.cw + extra;
            if (!ns_fill_tok(&p, (ns_rect){x, y, w, g.lh}, NS_THEME_SELECTION)) goto fail_inner;
        }
        uint32_t at = 0;
        ns_color dim = ns_tok(NS_THEME_TEXT_MUTED);
        for (size_t k = 0; k <= scount; ++k) {
            uint32_t s = k < scount ? SDL_min(row->spans[k].start, (uint32_t)row->text.len) : (uint32_t)row->text.len;
            for (int part = 0; part < 2; ++part) {
                uint32_t from = part ? s : at, to = part ? (k < scount ? SDL_min(row->spans[k].end, (uint32_t)row->text.len) : s) : s;
                if (to <= from) continue;
                ns_color c = row->flags & NS_CODE_ROW_DIM ? dim : ns_tok(part ? row->spans[k].token : NS_THEME_TEXT);
                float x = g.x0 + cells_to(&row->text, from) * g.cw;
                if (x > g.text.x + g.text.w) break;
                if (ns_text_run(app, x * scale, (y + base) * scale, row->text.data + from, to - from, em * scale, &c) != NS_OK)
                    goto fail_inner;
                at = to;
            }
        }
        if (ns_scissor_pop(app) != NS_OK) goto fail_outer;
    }
    (void)focused;
    return ns_scissor_pop(app);
fail_inner:
    ns_scissor_pop(app);
fail_outer:
    ns_scissor_pop(app);
    return NS_ERROR;
}

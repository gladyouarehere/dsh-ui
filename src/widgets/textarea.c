#include "internal.h"
#include "utf8.h"
#include <math.h>
#include <string.h>

enum { TA_PAD_X = 8, TA_PAD_Y = 6 };

static float ta_row_height(float font_px) { return font_px * 1.35f; }
static float ta_cell_width(float font_px) { return font_px * 0.6f; }
static bool ta_cont(uint8_t b) { return (b & 0xc0) == 0x80; }

/* Validate UTF-8 and measure normalized byte count up to cap (CRLF/CR -> LF, NUL stripped).
 * Returns false if any scalar is invalid UTF-8. Truncates cleanly at a scalar boundary. */
static bool ta_measure_fit(const uint8_t *s, size_t len, size_t cap, size_t *out_bytes)
{
    const uint8_t *p = s;
    size_t left = len, used = 0;
    while (left) {
        const uint8_t *q = p;
        size_t rest = left;
        uint32_t cp = ns_utf8_next(&q, &rest);
        if (cp == UINT32_MAX) return false;
        size_t w;
        if (cp == 0) {
            w = 0;
        } else if (cp == '\r') {
            w = (rest && *q == '\n') ? 0 : 1;
        } else {
            w = left - rest;
        }
        if (w > cap - used) break;
        used += w;
        p = q;
        left = rest;
    }
    *out_bytes = used;
    return true;
}

static void ta_copy_normalized(const uint8_t *s, size_t len, uint8_t *dst, size_t limit)
{
    const uint8_t *p = s;
    size_t left = len, used = 0;
    while (left && used < limit) {
        const uint8_t *q = p;
        size_t rest = left;
        uint32_t cp = ns_utf8_next(&q, &rest);
        if (cp == 0) {
            p = q; left = rest;
            continue;
        }
        if (cp == '\r') {
            if (!(rest && *q == '\n')) dst[used++] = '\n';
            p = q; left = rest;
            continue;
        }
        size_t w = left - rest;
        if (w > limit - used) break;
        memcpy(dst + used, p, w);
        used += w;
        p = q;
        left = rest;
    }
}

/* Text is validated on entry, so continuation scanning is enough here. */
static uint32_t ta_prev(const ns_textarea *a, uint32_t at)
{
    while (at > 0 && ta_cont(a->text[at - 1])) --at;
    return at ? at - 1 : 0;
}

static uint32_t ta_next(const ns_textarea *a, uint32_t at)
{
    if (at >= a->len) return a->len;
    ++at;
    while (at < a->len && ta_cont(a->text[at])) ++at;
    return at;
}

static bool ta_has_selection(const ns_textarea *a) { return a->caret != a->anchor; }

static void ta_sel_bounds(const ns_textarea *a, uint32_t *lo, uint32_t *hi)
{
    *lo = a->caret < a->anchor ? a->caret : a->anchor;
    *hi = a->caret < a->anchor ? a->anchor : a->caret;
}

static uint32_t ta_line_start(const ns_textarea *a, uint32_t pos)
{
    while (pos > 0 && a->text[pos - 1] != '\n') --pos;
    return pos;
}

static uint32_t ta_line_end(const ns_textarea *a, uint32_t pos)
{
    while (pos < a->len && a->text[pos] != '\n') ++pos;
    return pos;
}

static uint32_t ta_line_index(const ns_textarea *a, uint32_t pos)
{
    uint32_t line = 0;
    for (uint32_t i = 0; i < pos && i < a->len; ++i)
        if (a->text[i] == '\n') ++line;
    return line;
}

static uint32_t ta_line_count(const ns_textarea *a)
{
    return ta_line_index(a, a->len) + 1u;
}

static float ta_col_x(const ns_textarea *a, uint32_t line_start, uint32_t pos, float font_px)
{
    float cw = ta_cell_width(font_px);
    uint32_t col = 0;
    for (uint32_t i = line_start; i < pos && i < a->len; ) {
        if (a->text[i] == '\t') {
            col = (col + 4u) & ~3u;
            ++i;
        } else {
            i = ta_next(a, i);
            ++col;
        }
    }
    return (float)col * cw;
}

static uint32_t ta_pos_from_x(const ns_textarea *a, uint32_t line_start, float target_x, float font_px)
{
    float cw = ta_cell_width(font_px);
    uint32_t end = ta_line_end(a, line_start);
    uint32_t col = 0, i = line_start;
    while (i < end) {
        uint32_t next_col = a->text[i] == '\t' ? ((col + 4u) & ~3u) : (col + 1u);
        uint32_t next_i = a->text[i] == '\t' ? (i + 1u) : ta_next(a, i);
        float mid = ((float)col + (float)next_col) * 0.5f * cw;
        if (target_x < mid) return i;
        col = next_col;
        i = next_i;
    }
    return end;
}

static uint32_t ta_pos_from_point(const ns_textarea *a, const ns_rect *rect, float font_px,
                                  float px, float py)
{
    float row_h = ta_row_height(font_px);
    float rel_y = (py - (rect->y + (float)TA_PAD_Y)) + ns_scroll_offset(&a->scroll);
    int32_t target_line = rel_y <= 0.0f ? 0 : (int32_t)(rel_y / row_h);
    uint32_t line = 0, pos = 0;
    while (line < (uint32_t)target_line && pos < a->len) {
        if (a->text[pos] == '\n') ++line;
        ++pos;
    }
    uint32_t ls = ta_line_start(a, pos);
    float rel_x = px - (rect->x + (float)TA_PAD_X) + a->scroll_x;
    return ta_pos_from_x(a, ls, rel_x, font_px);
}

static bool ta_delete_selection(ns_textarea *a)
{
    if (!ta_has_selection(a)) return false;
    uint32_t lo, hi;
    ta_sel_bounds(a, &lo, &hi);
    memmove(a->text + lo, a->text + hi, a->len - hi);
    a->len -= (hi - lo);
    a->caret = a->anchor = lo;
    return true;
}

static bool ta_insert(ns_textarea *a, const uint8_t *utf8, size_t len)
{
    if (!len || !utf8) return false;
    uint32_t lo = 0, hi = 0;
    if (ta_has_selection(a)) ta_sel_bounds(a, &lo, &hi);
    size_t avail = NS_TEXTAREA_CAPACITY - (a->len - (hi - lo));
    size_t add = 0;
    if (!ta_measure_fit(utf8, len, avail, &add) || !add) return false;
    ta_delete_selection(a);
    memmove(a->text + a->caret + add, a->text + a->caret, a->len - a->caret);
    ta_copy_normalized(utf8, len, a->text + a->caret, add);
    a->len += (uint32_t)add;
    a->caret += (uint32_t)add;
    a->anchor = a->caret;
    return true;
}

static void ta_reveal_caret(ns_textarea *a, const ns_rect *rect, float font_px)
{
    float row_h = ta_row_height(font_px);
    float view_h = rect->h - 2.0f * (float)TA_PAD_Y;
    if (view_h < row_h) view_h = row_h;
    ns_scroll_set_extent(&a->scroll, (float)ta_line_count(a) * row_h, view_h);
    float y = (float)ta_line_index(a, a->caret) * row_h;
    ns_scroll_reveal(&a->scroll, y, row_h, 0.0f);
    float cw = ta_cell_width(font_px);
    float view_w = rect->w - 2.0f * (float)TA_PAD_X;
    if (view_w < cw) view_w = cw;
    float x = ta_col_x(a, ta_line_start(a, a->caret), a->caret, font_px);
    if (x - a->scroll_x > view_w - cw)
        a->scroll_x = x - view_w + cw;
    else if (x < a->scroll_x)
        a->scroll_x = x;
    if (a->scroll_x < 0.0f) a->scroll_x = 0.0f;
}

/* Keep the horizontal offset in range after edits shrink the longest line. */
static void ta_clamp_x(ns_textarea *a, const ns_rect *rect, float font_px)
{
    float view_w = rect->w - 2.0f * (float)TA_PAD_X;
    if (view_w <= 0.0f) {
        a->scroll_x = 0.0f;
        return;
    }
    float cw = ta_cell_width(font_px);
    uint32_t col = 0, widest = 0;
    for (uint32_t i = 0; i < a->len; ++i) {
        uint8_t c = a->text[i];
        if (c == '\n') {
            widest = SDL_max(widest, col);
            col = 0;
        } else if (c == '\t') {
            col = (col + 4u) & ~3u;
        } else if (!ta_cont(c)) {
            ++col;
        }
    }
    widest = SDL_max(widest, col);
    float hi = SDL_max(0.0f, (float)widest * cw - view_w + cw);
    a->scroll_x = SDL_clamp(a->scroll_x, 0.0f, hi);
}

void ns_textarea_init(ns_textarea *area)
{
    if (!area) return;
    memset(area, 0, sizeof *area);
    ns_scroll_init(&area->scroll);
    area->preferred_x = -1.0f;
}

ns_status ns_textarea_set(ns_textarea *area, const uint8_t *utf8, size_t len)
{
    if (!area || (len && !utf8)) {
        SDL_SetError("Expected valid textarea and UTF-8 buffer");
        return NS_ERROR;
    }
    size_t n = 0;
    if (len && !ta_measure_fit(utf8, len, NS_TEXTAREA_CAPACITY, &n))
        return SDL_SetError("Textarea text must be valid UTF-8"), NS_ERROR;
    if (n) ta_copy_normalized(utf8, len, area->text, n);
    area->len = (uint32_t)n;
    area->caret = area->anchor = (uint32_t)n;
    area->selecting = 0;
    area->preferred_x = -1.0f;
    area->scroll_x = 0.0f;
    ns_scroll_snap(&area->scroll, 0.0f);
    return NS_OK;
}

uint32_t ns_textarea_event(ns_app *app, ns_textarea *area, const ns_rect *rect,
                           float font_px, const ns_event *event)
{
    if (!area || !rect || !event || !(font_px > 0.0f)) return NS_TEXTAREA_NONE;
    float row_h = ta_row_height(font_px);
    float view_h = rect->h - 2.0f * (float)TA_PAD_Y;
    if (view_h < row_h) view_h = row_h;
    ns_scroll_set_extent(&area->scroll, (float)ta_line_count(area) * row_h, view_h);

    if (event->type == NS_WHEEL) {
        return ns_scroll_event(&area->scroll, rect, event, row_h) ? NS_TEXTAREA_MOVED : NS_TEXTAREA_NONE;
    }
    if (event->type == NS_BUTTON_DOWN && event->button == SDL_BUTTON_LEFT) {
        if (event->x < rect->x || event->x >= rect->x + rect->w ||
            event->y < rect->y || event->y >= rect->y + rect->h)
            return NS_TEXTAREA_NONE;
        uint32_t pos = ta_pos_from_point(area, rect, font_px, event->x, event->y);
        area->caret = pos;
        if (!(event->mod & SDL_KMOD_SHIFT)) area->anchor = pos;
        area->selecting = 1;
        area->preferred_x = -1.0f;
        area->input_ns = event->timestamp_ns;
        return NS_TEXTAREA_MOVED;
    }
    if (event->type == NS_MOTION && area->selecting) {
        area->caret = ta_pos_from_point(area, rect, font_px, event->x, event->y);
        area->preferred_x = -1.0f;
        area->input_ns = event->timestamp_ns;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    if (event->type == NS_BUTTON_UP && event->button == SDL_BUTTON_LEFT && area->selecting) {
        area->selecting = 0;
        if (!event->cancelled) area->caret = ta_pos_from_point(area, rect, font_px, event->x, event->y);
        return NS_TEXTAREA_MOVED;
    }
    if (event->type == NS_TEXT) {
        if (ta_insert(area, event->text.data, event->text.len)) {
            area->preferred_x = -1.0f;
            area->input_ns = event->timestamp_ns;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        return NS_TEXTAREA_NONE;
    }
    if (event->type != NS_KEY_DOWN) return NS_TEXTAREA_NONE;

    bool shift = (event->mod & SDL_KMOD_SHIFT) != 0;
    bool ctrl = (event->mod & SDL_KMOD_CTRL) != 0 && !(event->mod & (SDL_KMOD_ALT | SDL_KMOD_GUI));
    uint64_t saved_input_ns = area->input_ns;
    if (event->timestamp_ns) area->input_ns = event->timestamp_ns;

    if (event->key == SDLK_ESCAPE) return NS_TEXTAREA_CANCELLED;
    if (event->key == SDLK_RETURN || event->key == SDLK_KP_ENTER) {
        if (ctrl) return NS_TEXTAREA_SUBMITTED;
        const uint8_t nl = '\n';
        if (ta_insert(area, &nl, 1)) {
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        return NS_TEXTAREA_NONE;
    }
    if (event->key == SDLK_TAB && !ctrl) {
        const uint8_t tab = '\t';
        if (ta_insert(area, &tab, 1)) {
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        return NS_TEXTAREA_NONE;
    }
    if (ctrl && event->key == SDLK_A) {
        area->anchor = 0;
        area->caret = area->len;
        area->preferred_x = -1.0f;
        return NS_TEXTAREA_MOVED;
    }
    if (ctrl && (event->key == SDLK_C || event->key == SDLK_X)) {
        if (!ta_has_selection(area) || !app) return NS_TEXTAREA_NONE;
        uint32_t lo, hi;
        ta_sel_bounds(area, &lo, &hi);
        char buf[NS_TEXTAREA_CAPACITY + 1u];
        memcpy(buf, area->text + lo, hi - lo);
        buf[hi - lo] = '\0';
        /* Cut only after the clipboard owns a copy: never lose the selection. */
        if (!SDL_SetClipboardText(buf)) return NS_TEXTAREA_NONE;
        if (event->key == SDLK_X) {
            ta_delete_selection(area);
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        return NS_TEXTAREA_COPIED;
    }
    if (ctrl && event->key == SDLK_V) {
        if (!app) return NS_TEXTAREA_NONE;
        char *clip = SDL_GetClipboardText();
        if (!clip) return NS_TEXTAREA_NONE;
        bool ok = ta_insert(area, (const uint8_t *)clip, strlen(clip));
        SDL_free(clip);
        if (ok) {
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        return NS_TEXTAREA_NONE;
    }
    if (event->key == SDLK_BACKSPACE) {
        if (ta_delete_selection(area)) {
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        if (area->caret == 0) return NS_TEXTAREA_MOVED;
        uint32_t prev = ta_prev(area, area->caret);
        memmove(area->text + prev, area->text + area->caret, area->len - area->caret);
        area->len -= (area->caret - prev);
        area->caret = area->anchor = prev;
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_EDITED;
    }
    if (event->key == SDLK_DELETE) {
        if (ta_delete_selection(area)) {
            area->preferred_x = -1.0f;
            ta_reveal_caret(area, rect, font_px);
            return NS_TEXTAREA_EDITED;
        }
        if (area->caret >= area->len) return NS_TEXTAREA_MOVED;
        uint32_t next = ta_next(area, area->caret);
        memmove(area->text + area->caret, area->text + next, area->len - next);
        area->len -= (next - area->caret);
        area->anchor = area->caret;
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_EDITED;
    }
    if (event->key == SDLK_LEFT) {
        if (!shift && ta_has_selection(area)) {
            uint32_t lo, hi;
            ta_sel_bounds(area, &lo, &hi);
            area->caret = area->anchor = lo;
        } else {
            area->caret = ta_prev(area, area->caret);
            if (!shift) area->anchor = area->caret;
        }
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    if (event->key == SDLK_RIGHT) {
        if (!shift && ta_has_selection(area)) {
            uint32_t lo, hi;
            ta_sel_bounds(area, &lo, &hi);
            area->caret = area->anchor = hi;
        } else {
            area->caret = ta_next(area, area->caret);
            if (!shift) area->anchor = area->caret;
        }
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    if (event->key == SDLK_HOME) {
        area->caret = ctrl ? 0 : ta_line_start(area, area->caret);
        if (!shift) area->anchor = area->caret;
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    if (event->key == SDLK_END) {
        area->caret = ctrl ? area->len : ta_line_end(area, area->caret);
        if (!shift) area->anchor = area->caret;
        area->preferred_x = -1.0f;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    if (event->key == SDLK_UP || event->key == SDLK_DOWN) {
        uint32_t ls = ta_line_start(area, area->caret);
        if (area->preferred_x < 0.0f) area->preferred_x = ta_col_x(area, ls, area->caret, font_px);
        if (event->key == SDLK_UP) {
            if (ls > 0) {
                uint32_t prev_ls = ta_line_start(area, ls - 1u);
                area->caret = ta_pos_from_x(area, prev_ls, area->preferred_x, font_px);
            } else {
                area->caret = 0;
            }
        } else {
            uint32_t le = ta_line_end(area, area->caret);
            if (le < area->len) {
                area->caret = ta_pos_from_x(area, le + 1u, area->preferred_x, font_px);
            } else {
                area->caret = area->len;
            }
        }
        if (!shift) area->anchor = area->caret;
        ta_reveal_caret(area, rect, font_px);
        return NS_TEXTAREA_MOVED;
    }
    area->input_ns = saved_input_ns;
    return NS_TEXTAREA_NONE;
}

ns_status ns_textarea_draw(ns_app *app, ns_textarea *area, const ns_rect *rect,
                           float font_px, float scale, uint32_t focused, uint64_t now_ns)
{
    if (!app || !app->in_frame || !area || !rect || !isfinite(font_px) || !(font_px > 0.0f) ||
        !isfinite(scale) || !(scale > 0.0f)) {
        SDL_SetError("Expected valid textarea draw arguments");
        return NS_ERROR;
    }
    float row_h = ta_row_height(font_px);
    float view_h = rect->h - 2.0f * (float)TA_PAD_Y;
    if (view_h < row_h) view_h = row_h;
    ns_scroll_set_extent(&area->scroll, (float)ta_line_count(area) * row_h, view_h);
    if (ns_scroll_step(&area->scroll, now_ns)) ns_frame_wake_at(app, now_ns + 1);
    ta_clamp_x(area, rect, font_px);

    ns_color bg, border, text_c, sel_c, caret_c;
    ns_theme_color(NS_THEME_SURFACE, &bg);
    ns_theme_color(focused ? NS_THEME_FIELD_FOCUS : NS_THEME_BORDER, &border);
    ns_theme_color(NS_THEME_TEXT, &text_c);
    ns_theme_color(NS_THEME_SELECTION, &sel_c);
    ns_theme_color(NS_THEME_CARET, &caret_c);

    ns_rect dr = {rect->x * scale, rect->y * scale, rect->w * scale, rect->h * scale};
    if (ns_quad(app, &dr, &bg) != NS_OK) return NS_ERROR;
    float bw = (focused ? NS_FIELD_FOCUS_PX : 1.0f) * scale;
    ns_rect edges[4] = {
        {dr.x, dr.y, dr.w, bw},
        {dr.x, dr.y + dr.h - bw, dr.w, bw},
        {dr.x, dr.y, bw, dr.h},
        {dr.x + dr.w - bw, dr.y, bw, dr.h},
    };
    for (int i = 0; i < 4; ++i)
        if (ns_quad(app, &edges[i], &border) != NS_OK) return NS_ERROR;

    ns_rect clip = {
        (rect->x + (float)TA_PAD_X) * scale,
        (rect->y + (float)TA_PAD_Y) * scale,
        (rect->w - 2.0f * (float)TA_PAD_X) * scale,
        (rect->h - 2.0f * (float)TA_PAD_Y) * scale,
    };
    if (clip.w <= 0.0f || clip.h <= 0.0f) return NS_OK;
    if (ns_scissor_push(app, &clip) != NS_OK) return NS_ERROR;

    float scroll_y = ns_scroll_offset(&area->scroll);
    float x0 = rect->x + (float)TA_PAD_X - area->scroll_x;
    float cw = ta_cell_width(font_px);
    uint32_t sel_lo = 0, sel_hi = 0;
    bool has_sel = ta_has_selection(area);
    if (has_sel) ta_sel_bounds(area, &sel_lo, &sel_hi);

    /* Lines are uniform height: draw only the visible window, scanning past
     * the lines above it without measuring or submitting any geometry. */
    uint32_t first_line = (uint32_t)SDL_max(0.0f, SDL_floorf(scroll_y / row_h));
    uint32_t last_line = first_line + (uint32_t)SDL_ceilf(view_h / row_h) + 1u;
    uint32_t line = 0, pos = 0;
    while (pos <= area->len && line <= last_line) {
        uint32_t end = ta_line_end(area, pos);
        if (line >= first_line) {
            float ly = rect->y + (float)TA_PAD_Y + (float)line * row_h - scroll_y;
            if (has_sel && sel_hi > pos && sel_lo <= end) {
                uint32_t s0 = sel_lo > pos ? sel_lo : pos;
                uint32_t s1 = sel_hi < end ? sel_hi : end;
                float sx0 = x0 + ta_col_x(area, pos, s0, font_px);
                float sx1 = x0 + ta_col_x(area, pos, s1, font_px);
                if (sel_hi > end) sx1 += cw;
                ns_rect sr = {sx0 * scale, ly * scale, (sx1 - sx0) * scale, row_h * scale};
                if (ns_quad(app, &sr, &sel_c) != NS_OK) { ns_scissor_pop(app); return NS_ERROR; }
            }
            if (end > pos) {
                float bx = x0 * scale;
                float by = (ly + font_px * 1.05f) * scale;
                if (ns_text_run(app, bx, by, area->text + pos, end - pos, font_px * scale, &text_c) != NS_OK) {
                    ns_scissor_pop(app);
                    return NS_ERROR;
                }
            }
            if (focused && area->caret >= pos && area->caret <= end) {
                uint64_t next_ns = 0;
                uint64_t since = now_ns >= area->input_ns ? now_ns - area->input_ns : 0;
                if (ns_caret_visible(since, &next_ns)) {
                    float cx = x0 + ta_col_x(area, pos, area->caret, font_px);
                    ns_rect cr = {cx * scale, ly * scale, 1.5f * scale, row_h * scale};
                    if (ns_quad(app, &cr, &caret_c) != NS_OK) { ns_scissor_pop(app); return NS_ERROR; }
                }
                if (next_ns) ns_frame_wake_at(app, now_ns + next_ns);
            }
        }
        if (end >= area->len) break;
        pos = end + 1u;
        ++line;
    }
    return ns_scissor_pop(app);
}

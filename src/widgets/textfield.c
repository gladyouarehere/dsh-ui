#include "widgets/draw.h"

void ns_textfield_init(ns_textfield *f, uint32_t options)
{
    if (f) *f = (ns_textfield){ .options = options, .history_index = -1 };
}

static bool cont(uint8_t c) { return (c & 0xc0) == 0x80; }
static uint32_t prev_char(const ns_textfield *f, uint32_t at)
{
    while (at > 0 && cont(f->text[--at])) {}
    return at;
}
static uint32_t next_char(const ns_textfield *f, uint32_t at)
{
    if (at < f->len) ++at;
    while (at < f->len && cont(f->text[at])) ++at;
    return at;
}
static uint32_t word_left(const ns_textfield *f, uint32_t at)
{
    while (at > 0 && !ns_word_byte(f->text[at - 1])) at = prev_char(f, at);
    while (at > 0 && ns_word_byte(f->text[at - 1])) --at;
    return at;
}
static uint32_t word_right(const ns_textfield *f, uint32_t at)
{
    while (at < f->len && !ns_word_byte(f->text[at])) at = next_char(f, at);
    while (at < f->len && ns_word_byte(f->text[at])) ++at;
    return at;
}
static void sel(const ns_textfield *f, uint32_t *a, uint32_t *b)
{
    *a = SDL_min(f->caret, f->anchor);
    *b = SDL_max(f->caret, f->anchor);
}
static void erase(ns_textfield *f, uint32_t a, uint32_t b)
{
    memmove(f->text + a, f->text + b, f->len - b);
    f->len -= b - a;
    f->caret = f->anchor = a;
}
static bool valid_utf8(const uint8_t *s, size_t n)
{
    while (n) {
        uint32_t cp = ns_utf8_next(&s, &n);
        if (cp == UINT32_MAX || cp < 0x20 || cp == 0x7f) return false;
    }
    return true;
}
/* Replace the selection; refuses text that would overflow or is not one valid line. */
static bool insert(ns_textfield *f, const uint8_t *s, size_t n)
{
    uint32_t a, b;
    sel(f, &a, &b);
    if (!valid_utf8(s, n) || f->len - (b - a) + n > NS_TEXTFIELD_CAPACITY) return false;
    erase(f, a, b);
    memmove(f->text + a + n, f->text + a, f->len - a);
    memcpy(f->text + a, s, n);
    f->len += (uint32_t)n;
    f->caret = f->anchor = a + (uint32_t)n;
    return true;
}

ns_status ns_textfield_set(ns_textfield *f, const uint8_t *s, size_t n)
{
    if (!f || (n && !s) || n > NS_TEXTFIELD_CAPACITY || !valid_utf8(s, n))
        return SDL_SetError("Text field text must be one valid UTF-8 line within capacity"), NS_ERROR;
    if (n) memcpy(f->text, s, n);
    f->len = (uint32_t)n;
    f->caret = f->len;
    f->anchor = (f->options & NS_TEXTFIELD_SELECT_ALL_ON_OPEN) ? 0 : f->len;
    f->history_index = -1;
    f->scroll_x = 0;
    return NS_OK;
}

static void load(ns_textfield *f, const uint8_t *s, size_t n)
{
    size_t keep = SDL_min(n, (size_t)NS_TEXTFIELD_CAPACITY);
    while (keep < n && keep > 0 && cont(s[keep])) --keep;
    if (keep) memcpy(f->text, s, keep);
    f->len = f->caret = f->anchor = (uint32_t)keep;
}

static uint32_t history(ns_textfield *f, int dir, const ns_string *h, size_t count)
{
    int32_t next = f->history_index + dir;
    if (next < -1 || next >= (int64_t)count) return NS_TEXTFIELD_MOVED;
    if (f->history_index == -1) {
        memcpy(f->draft, f->text, f->len);
        f->draft_len = f->len;
    }
    f->history_index = next;
    if (next == -1) load(f, f->draft, f->draft_len);
    else if ((h[next].data || !h[next].len) && valid_utf8(h[next].data, h[next].len))
        load(f, h[next].data, h[next].len);
    return NS_TEXTFIELD_EDITED;
}

static uint32_t copy(ns_app *app, const ns_textfield *f)
{
    uint32_t a, b;
    sel(f, &a, &b);
    if (a == b) return NS_TEXTFIELD_MOVED;
    char buf[NS_TEXTFIELD_CAPACITY + 1];
    memcpy(buf, f->text + a, b - a);
    buf[b - a] = 0;
    return app && SDL_SetClipboardText(buf) ? NS_TEXTFIELD_COPIED : NS_TEXTFIELD_MOVED;
}

static uint32_t paste(ns_app *app, ns_textfield *f)
{
    if (!app) return NS_TEXTFIELD_MOVED;
    char *clip = SDL_GetClipboardText();
    if (!clip) return NS_TEXTFIELD_MOVED;
    /* A pasted newline ends the line: keep the first line only. */
    size_t n = strcspn(clip, "\r\n");
    uint32_t out = n && insert(f, (const uint8_t *)clip, n) ? NS_TEXTFIELD_EDITED : NS_TEXTFIELD_MOVED;
    SDL_free(clip);
    return out;
}

static uint32_t move(ns_textfield *f, uint32_t to, bool extend)
{
    f->caret = to;
    if (!extend) f->anchor = to;
    return NS_TEXTFIELD_MOVED;
}

static uint32_t handle(ns_app *app, ns_textfield *f, const ns_event *e, const ns_string *h, size_t hn);

uint32_t ns_textfield_event(ns_app *app, ns_textfield *f, const ns_event *e,
                            const ns_string *h, size_t hn)
{
    if (!f || !e || (hn && !h)) return NS_TEXTFIELD_NONE;
    uint32_t r = handle(app, f, e, h, hn);
    if (r) f->input_ns = e->timestamp_ns ? e->timestamp_ns : f->input_ns;
    return r;
}

static uint32_t handle(ns_app *app, ns_textfield *f, const ns_event *e, const ns_string *h, size_t hn)
{
    if (e->type == NS_TEXT) {
        if (!e->text.len || !e->text.data || !insert(f, e->text.data, e->text.len)) return NS_TEXTFIELD_MOVED;
        f->history_index = -1;
        return NS_TEXTFIELD_EDITED;
    }
    if (e->type == NS_COMPOSITION) return NS_TEXTFIELD_MOVED;
    if (e->type != NS_KEY_DOWN) return NS_TEXTFIELD_NONE;
    bool ctrl = e->mod & SDL_KMOD_CTRL, alt = e->mod & SDL_KMOD_ALT, shift = e->mod & SDL_KMOD_SHIFT;
    uint32_t a, b, r = NS_TEXTFIELD_EDITED;
    sel(f, &a, &b);
    if (e->action == NS_ACTION_ACCEPT) return NS_TEXTFIELD_SUBMITTED;
    if (e->action == NS_ACTION_CANCEL) return NS_TEXTFIELD_CANCELLED;
    if (ctrl && !alt) switch (e->key) {
    case SDLK_A: return move(f, 0, false);
    case SDLK_E: return move(f, f->len, false);
    case SDLK_B: return move(f, a != b && !shift ? a : prev_char(f, f->caret), shift);
    case SDLK_F: return move(f, a != b && !shift ? b : next_char(f, f->caret), shift);
    case SDLK_D:
        if (a == b) b = next_char(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    case SDLK_C: return copy(app, f);
    case SDLK_V: r = paste(app, f); if (r == NS_TEXTFIELD_EDITED) f->history_index = -1; goto done;
    case SDLK_P: case SDLK_N:
        if (f->options & NS_TEXTFIELD_HISTORY) return history(f, e->key == SDLK_P ? 1 : -1, h, hn);
        return NS_TEXTFIELD_MOVED;
    case SDLK_BACKSPACE: case SDLK_W:
        if (a == b) a = word_left(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    case SDLK_LEFT: return move(f, word_left(f, f->caret), shift);
    case SDLK_RIGHT: return move(f, word_right(f, f->caret), shift);
    default: return NS_TEXTFIELD_MOVED;
    }
    if (alt && !ctrl) switch (e->key) {
    case SDLK_B: return move(f, word_left(f, f->caret), shift);
    case SDLK_F: return move(f, word_right(f, f->caret), shift);
    case SDLK_D:
        if (a == b) b = word_right(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    case SDLK_BACKSPACE:
        if (a == b) a = word_left(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    default: return NS_TEXTFIELD_NONE;
    }
    switch (e->key) {
    case SDLK_LEFT: return move(f, a != b && !shift ? a : prev_char(f, f->caret), shift);
    case SDLK_RIGHT: return move(f, a != b && !shift ? b : next_char(f, f->caret), shift);
    case SDLK_HOME: return move(f, 0, shift);
    case SDLK_END: return move(f, f->len, shift);
    case SDLK_BACKSPACE:
        if (a == b) a = prev_char(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    case SDLK_DELETE:
        if (a == b) b = next_char(f, f->caret);
        if (a == b) return NS_TEXTFIELD_MOVED;
        erase(f, a, b);
        goto edited;
    case SDLK_INSERT:
        if (shift) { r = paste(app, f); if (r == NS_TEXTFIELD_EDITED) f->history_index = -1; goto done; }
        return NS_TEXTFIELD_NONE;
    }
    /* Unhandled keys (Up/Down, Tab, Page...) fall through to the owner. */
    return NS_TEXTFIELD_NONE;
edited:
    f->history_index = -1;
done:
    return r;
}

ns_status ns_textfield_draw(ns_app *app, ns_textfield *f, const ns_rect *r, float em,
                            float scale, uint32_t focused, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !f || !r) return SDL_SetError("Invalid text field draw"), NS_ERROR;
    ns_pen p = {app, scale};
    float pad = 8, inner = SDL_max(1.0f, r->w - 2 * pad);
    float caret_x = ns_width(app, f->text, f->caret, em);
    /* Keep the caret visible with the least horizontal movement. */
    if (caret_x - f->scroll_x > inner - 2) f->scroll_x = caret_x - inner + 2;
    if (caret_x < f->scroll_x) f->scroll_x = caret_x;
    float full = ns_width(app, f->text, f->len, em);
    if (f->scroll_x > SDL_max(0.0f, full - inner + 2)) f->scroll_x = SDL_max(0.0f, full - inner + 2);
    NS_TRY(ns_rounded(&p, *r, ns_tok(NS_THEME_SURFACE)));
    if (focused) NS_TRY(ns_outline(&p, *r, NS_FIELD_FOCUS_PX, ns_tok(NS_THEME_FIELD_FOCUS)));
    ns_rect clip = ns_px(&p, (ns_rect){r->x + pad, r->y, inner, r->h});
    NS_TRY(ns_scissor_push(app, &clip) == NS_OK);
    float x0 = r->x + pad - f->scroll_x, base = r->y + r->h / 2 + em * 0.36f;
    uint32_t a, b;
    sel(f, &a, &b);
    if (a != b) {
        float sa = ns_width(app, f->text, a, em), sb = ns_width(app, f->text, b, em);
        if (!ns_fill_tok(&p, (ns_rect){x0 + sa, r->y + 4, sb - sa, r->h - 8}, NS_THEME_SELECTION)) goto fail;
    }
    ns_color ink = ns_tok(NS_THEME_TEXT);
    if (f->len && ns_text_run(app, x0 * scale, base * scale, f->text, f->len, em * scale, &ink) != NS_OK) goto fail;
    if (focused) {
        uint64_t since = f->input_ns && now > f->input_ns ? now - f->input_ns : 0, next = 0;
        if (!f->input_ns) f->input_ns = now;
        if (ns_caret_visible(since, &next) &&
            !ns_fill_tok(&p, (ns_rect){x0 + caret_x, r->y + (r->h - em * 1.25f) / 2, 2 / scale, em * 1.25f}, NS_THEME_CARET))
            goto fail;
        if (next) ns_frame_wake_at(app, now + next);
    }
    return ns_scissor_pop(app);
fail:
    ns_scissor_pop(app);
    return NS_ERROR;
}

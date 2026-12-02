#include "widgets/draw.h"
#include "markdown.h"

#include <md4c.h>
#include <entity.h>
#include <stdio.h>
#include <string.h>

/* Port of nitro's editor/markdown_view.zig: parse once, cache layout, and keep
 * draw allocation-free. The C stack draws text runs instead of glyph curves. */
/* shortcut: layout assumes a 0.6 em monospace cell; use ns_text_measure when proportional fonts are supported. */

#define MD_MAX_EVENTS 250000u
#define MD_MAX_RUNS 16384u
#define MD_MAX_QUADS 8192u
#define MD_SPAN_SLOTS 8u
#define MD_PAD 24.0f

enum { EV_BLOCK_ENTER, EV_BLOCK_LEAVE, EV_SPAN_ENTER, EV_SPAN_LEAVE, EV_TEXT };

typedef struct { uint8_t *data; size_t len, cap; } md_buf;
typedef struct {
    uint16_t tag, value;
    uint32_t detail, offset, len;
} md_event;
typedef struct {
    uint32_t offset, len;
    float x, y, font_px;
    uint16_t style;
    uint8_t token;
} md_run;
typedef struct { float x, y, w, h; uint8_t token; } md_quad;

struct ns_markdown {
    md_buf text;
    md_event *events;
    size_t event_count, event_cap;
    md_run *runs;
    size_t run_count, run_cap;
    md_quad *quads;
    size_t quad_count, quad_cap;
    ns_scroll scroll;
    float width, font_px, height;
    bool failed;
};

static void *md_grow(void *data, size_t *cap, size_t need, size_t size)
{
    if (need <= *cap) return data;
    size_t n = *cap ? *cap : 32;
    while (n < need) {
        if (n > SIZE_MAX / 2) return NULL;
        n *= 2;
    }
    if (n > SIZE_MAX / size) return NULL;
    void *p = SDL_realloc(data, n * size);
    if (!p) return NULL;
    *cap = n;
    return p;
}

static bool md_append(md_buf *b, const uint8_t *data, size_t len)
{
    if (!len) return true;
    uint8_t *p = md_grow(b->data, &b->cap, b->len + len, 1);
    if (!p) return false;
    b->data = p;
    memcpy(b->data + b->len, data, len);
    b->len += len;
    return true;
}

static bool md_event_push(ns_markdown *m, uint16_t tag, uint16_t value,
                          uint32_t detail, uint32_t offset, uint32_t len)
{
    if (m->event_count >= MD_MAX_EVENTS) return false;
    md_event *p = md_grow(m->events, &m->event_cap, m->event_count + 1, sizeof *m->events);
    if (!p) return false;
    m->events = p;
    m->events[m->event_count++] = (md_event){tag, value, detail, offset, len};
    return true;
}

static size_t utf8_encode(uint32_t cp, uint8_t *out)
{
    if (cp < 0x80) {
        out[0] = (uint8_t)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (uint8_t)(0xc0 | (cp >> 6));
        out[1] = (uint8_t)(0x80 | (cp & 0x3f));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (uint8_t)(0xe0 | (cp >> 12));
        out[1] = (uint8_t)(0x80 | ((cp >> 6) & 0x3f));
        out[2] = (uint8_t)(0x80 | (cp & 0x3f));
        return 3;
    }
    out[0] = (uint8_t)(0xf0 | (cp >> 18));
    out[1] = (uint8_t)(0x80 | ((cp >> 12) & 0x3f));
    out[2] = (uint8_t)(0x80 | ((cp >> 6) & 0x3f));
    out[3] = (uint8_t)(0x80 | (cp & 0x3f));
    return 4;
}

static bool append_scalar(md_buf *b, uint32_t cp)
{
    if (cp == '\r') return true;
    if (!cp || (cp >= 0xd800u && cp <= 0xdfffu) || cp > 0x10ffffu) cp = 0xfffdu;
    uint8_t tmp[4];
    size_t n = utf8_encode(cp, tmp);
    return md_append(b, tmp, n);
}

/* Append arbitrary bytes as valid UTF-8 with no CR or NUL (so ns_text_run never fails). */
static bool md_append_sanitized(md_buf *b, const uint8_t *data, size_t len)
{
    const uint8_t *p = data;
    size_t left = len;
    while (left) {
        const uint8_t *start = p;
        size_t rem = left;
        uint32_t cp = ns_utf8_next(&p, &rem);
        if (cp == UINT32_MAX) {
            if (!append_scalar(b, 0xfffdu)) return false;
            p = start + 1;
            left = left - 1;
        } else if (cp == 0) {
            if (!append_scalar(b, 0xfffdu)) return false;
            left = rem;
        } else if (cp == '\r') {
            if (!(rem && *p == '\n')) {
                if (!md_append(b, (const uint8_t *)"\n", 1)) return false;
            }
            left = rem;
        } else {
            if (!md_append(b, start, (size_t)(p - start))) return false;
            left = rem;
        }
    }
    return true;
}

static bool append_entity(ns_markdown *m, const char *text, size_t len)
{
    if (len > 3 && text[0] == '&' && text[1] == '#' && text[len - 1] == ';') {
        bool hex = text[2] == 'x' || text[2] == 'X';
        uint32_t base = hex ? 16 : 10, cp = 0;
        for (size_t i = hex ? 3 : 2; i + 1 < len; ++i) {
            unsigned d;
            if (text[i] >= '0' && text[i] <= '9') d = (unsigned)(text[i] - '0');
            else if (hex && text[i] >= 'a' && text[i] <= 'f') d = (unsigned)(text[i] - 'a' + 10);
            else if (hex && text[i] >= 'A' && text[i] <= 'F') d = (unsigned)(text[i] - 'A' + 10);
            else goto literal;
            if (cp > (0x10ffffu - d) / base) goto literal;
            cp = cp * base + d;
        }
        return append_scalar(&m->text, cp);
    }
    const ENTITY *entity = len ? entity_lookup(text, len) : NULL;
    if (entity) {
        uint8_t tmp[8];
        size_t n = 0;
        for (size_t i = 0; i < 2 && entity->codepoints[i]; ++i)
            n += utf8_encode(entity->codepoints[i], tmp + n);
        return md_append(&m->text, tmp, n);
    }
literal:
    return md_append_sanitized(&m->text, (const uint8_t *)text, len);
}

static int on_text(MD_TEXTTYPE type, const MD_CHAR *text, MD_SIZE size, void *user)
{
    ns_markdown *m = user;
    uint32_t offset = (uint32_t)m->text.len;
    bool ok = true;
    switch (type) {
    case MD_TEXT_NORMAL:
    case MD_TEXT_CODE:
        ok = md_append_sanitized(&m->text, (const uint8_t *)text, size);
        break;
    case MD_TEXT_NULLCHAR:
        ok = append_scalar(&m->text, 0);
        break;
    case MD_TEXT_BR:
        ok = md_append(&m->text, (const uint8_t *)"\n", 1);
        break;
    case MD_TEXT_SOFTBR:
        ok = md_append(&m->text, (const uint8_t *)" ", 1);
        break;
    case MD_TEXT_ENTITY:
        ok = append_entity(m, text, size);
        break;
    default: /* raw HTML and LaTeX are not part of this preview */
        return 0;
    }
    if (ok && m->text.len > offset)
        ok = md_event_push(m, EV_TEXT, (uint16_t)type, 0, offset, (uint32_t)m->text.len - offset);
    if (!ok) m->failed = true;
    return ok ? 0 : -1;
}

static int block_event(MD_BLOCKTYPE type, void *detail, void *user, bool enter)
{
    ns_markdown *m = user;
    uint32_t d = 0;
    if (enter) switch (type) {
    case MD_BLOCK_H:
        d = detail ? ((const MD_BLOCK_H_DETAIL *)detail)->level : 1;
        break;
    case MD_BLOCK_OL:
        d = detail ? ((const MD_BLOCK_OL_DETAIL *)detail)->start : 1;
        break;
    case MD_BLOCK_TABLE:
        d = detail ? ((const MD_BLOCK_TABLE_DETAIL *)detail)->col_count : 0;
        break;
    case MD_BLOCK_LI: {
        const MD_BLOCK_LI_DETAIL *li = detail;
        if (li && li->is_task) d = li->task_mark == 'x' || li->task_mark == 'X' ? 2 : 1;
        break;
    }
    default:
        break;
    }
    if (!md_event_push(m, enter ? EV_BLOCK_ENTER : EV_BLOCK_LEAVE, (uint16_t)type, d, 0, 0)) {
        m->failed = true;
        return -1;
    }
    return 0;
}

static int on_enter_block(MD_BLOCKTYPE type, void *detail, void *user)
{
    return block_event(type, detail, user, true);
}

static int on_leave_block(MD_BLOCKTYPE type, void *detail, void *user)
{
    return block_event(type, detail, user, false);
}

static int on_span(MD_SPANTYPE type, void *user, bool enter)
{
    ns_markdown *m = user;
    if (!md_event_push(m, enter ? EV_SPAN_ENTER : EV_SPAN_LEAVE, (uint16_t)type, 0, 0, 0)) {
        m->failed = true;
        return -1;
    }
    return 0;
}

static int on_enter_span(MD_SPANTYPE type, void *detail, void *user)
{
    (void)detail;
    return on_span(type, user, true);
}

static int on_leave_span(MD_SPANTYPE type, void *detail, void *user)
{
    (void)detail;
    return on_span(type, user, false);
}

typedef struct { bool ordered; uint32_t number; } md_list;

typedef struct {
    ns_markdown *m;
    float base, size, doc_w, x, y, left, right;
    float code_y, quote_y[16], row_y, row_end;
    uint16_t styles[MD_SPAN_SLOTS];
    md_list lists[32];
    size_t list_depth;
    unsigned indent, quote, table_cols, cell;
    bool heading, code, table_header;
} md_layout;

static size_t scalar_at(const uint8_t *s, size_t len, uint32_t *cp)
{
    const uint8_t *p = s;
    size_t n = len;
    *cp = ns_utf8_next(&p, &n);
    if (*cp == UINT32_MAX) {
        *cp = 0xfffd;
        return 1;
    }
    return (size_t)(p - s);
}

static float cell_width(const md_layout *l)
{
    return l->size * 0.6f;
}

static void inset(md_layout *l)
{
    l->left = MD_PAD + (float)l->indent * l->base * 1.5f;
    l->right = SDL_max(l->left, l->doc_w - MD_PAD);
    l->x = l->left;
}

static void finish_line(md_layout *l)
{
    l->y += l->size * 1.5f;
    l->x = l->left;
}

static uint16_t style_of(const md_layout *l)
{
    uint16_t s = l->heading ? NS_MARKDOWN_HEADING : 0;
    if (l->styles[MD_SPAN_STRONG]) s |= NS_MARKDOWN_BOLD;
    if (l->table_header) s |= NS_MARKDOWN_BOLD;
    if (l->styles[MD_SPAN_EM]) s |= NS_MARKDOWN_ITALIC;
    if (l->styles[MD_SPAN_A]) s |= NS_MARKDOWN_LINK;
    if (l->styles[MD_SPAN_CODE] || l->code) s |= NS_MARKDOWN_CODE;
    if (l->styles[MD_SPAN_DEL]) s |= NS_MARKDOWN_STRIKE;
    if (l->quote) s |= NS_MARKDOWN_QUOTE;
    return s;
}

static uint8_t token_of(const md_layout *l)
{
    if (l->styles[MD_SPAN_A]) return NS_THEME_ACCENT;
    if (l->quote || l->styles[MD_SPAN_DEL]) return NS_THEME_TEXT_MUTED;
    return NS_THEME_TEXT;
}

static bool add_quad(md_layout *l, float x, float y, float w, float h, uint8_t token)
{
    if (w <= 0 || h <= 0) return true;
    if (l->m->quad_count >= MD_MAX_QUADS) return false;
    md_quad *p = md_grow(l->m->quads, &l->m->quad_cap, l->m->quad_count + 1, sizeof *l->m->quads);
    if (!p) return false;
    l->m->quads = p;
    l->m->quads[l->m->quad_count++] = (md_quad){x, y, w, h, token};
    return true;
}

static bool emit_span(md_layout *l, const uint8_t *s, size_t n, uint16_t style, uint8_t token)
{
    if (!n) return true;
    if (l->m->run_count >= MD_MAX_RUNS) return false;
    size_t cells = 0, at = 0;
    while (at < n) {
        uint32_t cp;
        size_t b = scalar_at(s + at, n - at, &cp);
        cells += cp == '\t' ? 4 : 1;
        at += b;
    }
    float w = (float)cells * cell_width(l);
    md_run *p = md_grow(l->m->runs, &l->m->run_cap, l->m->run_count + 1, sizeof *l->m->runs);
    if (!p) return false;
    l->m->runs = p;
    l->m->runs[l->m->run_count++] = (md_run){(uint32_t)(s - l->m->text.data), (uint32_t)n,
                                             l->x, l->y, l->size, style, token};
    l->x += w;
    if (style & NS_MARKDOWN_CODE)
        if (!add_quad(l, l->x - w, l->y, w, l->size * 1.5f, NS_THEME_SURFACE)) return false;
    if (style & NS_MARKDOWN_LINK)
        if (!add_quad(l, l->x - w, l->y + l->size * 1.3f, w, 1, NS_THEME_ACCENT)) return false;
    if (style & NS_MARKDOWN_STRIKE)
        if (!add_quad(l, l->x - w, l->y + l->size * 0.82f, w, 1, NS_THEME_TEXT_MUTED)) return false;
    return true;
}

static bool emit_text(md_layout *l, const uint8_t *s, size_t n)
{
    const uint16_t style = style_of(l);
    const uint8_t token = token_of(l);
    size_t i = 0;
    while (i < n) {
        if (s[i] == '\n') {
            finish_line(l);
            ++i;
            continue;
        }
        uint32_t cp;
        size_t b = scalar_at(s + i, n - i, &cp);
        if (l->code) {
            size_t j = i;
            while (j < n && s[j] != '\n') ++j;
            if (!emit_span(l, s + i, j - i, style, token)) return false;
            i = j;
            continue;
        }
        if (cp <= 0x20) { /* spaces advance the pen but need no run */
            if (l->x > l->left) l->x += (cp == '\t' ? 4 : 1) * cell_width(l);
            i += b;
            continue;
        }
        size_t j = i;
        float word = 0;
        while (j < n) {
            uint32_t c;
            size_t cb = scalar_at(s + j, n - j, &c);
            if (c <= 0x20) break;
            word += cell_width(l);
            j += cb;
        }
        if (l->x > l->left && l->x + word > l->right) finish_line(l);
        size_t k = i;
        float used = 0;
        while (k < j) {
            uint32_t c;
            size_t cb = scalar_at(s + k, n - k, &c);
            float cw = cell_width(l);
            if (used && l->x + used + cw > l->right) {
                if (!emit_span(l, s + i, k - i, style, token)) return false;
                finish_line(l);
                i = k;
                used = 0;
            }
            used += cw;
            k += cb;
        }
        if (!emit_span(l, s + i, j - i, style, token)) return false;
        i = j;
    }
    return true;
}

static bool emit_literal(md_layout *l, const uint8_t *s, size_t n, uint16_t style, uint8_t token)
{
    uint32_t offset = (uint32_t)l->m->text.len;
    return md_append(&l->m->text, s, n) && emit_span(l, l->m->text.data + offset, n, style, token);
}

static bool emit_marker(md_layout *l, uint32_t task)
{
    float saved = l->x;
    l->x = SDL_max(l->left, l->x - l->base * 1.5f);
    bool ok;
    if (task) {
        float box = l->base * 0.7f, top = l->y + l->base * 0.4f;
        ok = add_quad(l, l->x, top, box, 1.5f, NS_THEME_BORDER) &&
             add_quad(l, l->x, top + box - 1.5f, box, 1.5f, NS_THEME_BORDER) &&
             add_quad(l, l->x, top, 1.5f, box, NS_THEME_BORDER) &&
             add_quad(l, l->x + box - 1.5f, top, 1.5f, box, NS_THEME_BORDER);
        if (ok && task == 2)
            ok = add_quad(l, l->x + 3, top + 3, box - 6, box - 6, NS_THEME_ACCENT);
    } else if (l->list_depth && l->lists[l->list_depth - 1].ordered) {
        char buf[20];
        snprintf(buf, sizeof buf, "%u.", l->lists[l->list_depth - 1].number++);
        ok = emit_literal(l, (const uint8_t *)buf, strlen(buf), 0, NS_THEME_TEXT_MUTED);
    } else {
        static const uint8_t bullet[] = {0xe2, 0x80, 0xa2};
        ok = emit_literal(l, bullet, sizeof bullet, 0, NS_THEME_TEXT_MUTED);
    }
    l->x = saved;
    return ok;
}

static float heading_size(uint32_t level)
{
    switch (level) {
    case 1: return 1.8f;
    case 2: return 1.5f;
    case 3: return 1.25f;
    default: return 1.1f;
    }
}

static bool layout(ns_markdown *m)
{
    md_layout l;
    memset(&l, 0, sizeof l);
    l.m = m;
    l.base = m->font_px;
    l.size = m->font_px;
    l.doc_w = m->width;
    l.y = 18;
    l.left = MD_PAD;
    l.right = SDL_max(MD_PAD, m->width - MD_PAD);
    l.x = l.left;

    for (size_t i = 0; i < m->event_count; ++i) {
        const md_event e = m->events[i];
        switch (e.tag) {
        case EV_SPAN_ENTER:
        case EV_SPAN_LEAVE: {
            if (e.value >= MD_SPAN_SLOTS) break;
            if (e.tag == EV_SPAN_ENTER) {
                if (l.styles[e.value] < UINT16_MAX) ++l.styles[e.value];
                if (e.value == MD_SPAN_IMG && !emit_literal(&l, (const uint8_t *)"[Image: ", 8, 0, NS_THEME_TEXT)) goto fail;
            } else {
                if (l.styles[e.value]) --l.styles[e.value];
                if (e.value == MD_SPAN_IMG && !emit_literal(&l, (const uint8_t *)"]", 1, 0, NS_THEME_TEXT)) goto fail;
            }
            break;
        }
        case EV_TEXT: {
            if (e.offset > m->text.len || e.len > m->text.len - e.offset) goto fail;
            if (!emit_text(&l, m->text.data + e.offset, e.len)) goto fail;
            break;
        }
        case EV_BLOCK_ENTER:
            switch (e.value) {
            case MD_BLOCK_H:
                l.heading = true;
                l.size = l.base * heading_size(e.detail);
                break;
            case MD_BLOCK_QUOTE:
                if (l.quote < 16) l.quote_y[l.quote] = l.y;
                ++l.quote;
                ++l.indent;
                inset(&l);
                break;
            case MD_BLOCK_UL:
            case MD_BLOCK_OL:
                if (l.x > l.left) finish_line(&l);
                if (l.list_depth < 32) {
                    l.lists[l.list_depth++] = (md_list){e.value == MD_BLOCK_OL, e.detail ? e.detail : 1};
                }
                ++l.indent;
                inset(&l);
                break;
            case MD_BLOCK_LI:
                if (!emit_marker(&l, e.detail)) goto fail;
                break;
            case MD_BLOCK_CODE:
                l.code = true;
                l.code_y = l.y + l.base * 0.4f;
                l.size = l.base * 0.9f;
                l.y += l.base * 0.4f;
                break;
            case MD_BLOCK_HR:
                if (!add_quad(&l, l.left, l.y + l.size * 0.5f, l.right - l.left, 1, NS_THEME_BORDER)) goto fail;
                l.y += l.size * 1.5f;
                break;
            case MD_BLOCK_TABLE:
                l.table_cols = SDL_max(1u, SDL_min(32u, e.detail));
                l.cell = 0;
                break;
            case MD_BLOCK_TR:
                l.row_y = l.y;
                l.row_end = l.y;
                l.cell = 0;
                break;
            case MD_BLOCK_TH:
            case MD_BLOCK_TD: {
                l.table_header = e.value == MD_BLOCK_TH;
                float table_w = SDL_max(0.0f, l.doc_w - 2 * MD_PAD);
                float cw = table_w / (float)l.table_cols;
                l.left = MD_PAD + (float)l.cell * cw + 8;
                l.right = SDL_max(l.left, l.left + cw - 16);
                l.x = l.left;
                l.y = l.row_y + 4;
                break;
            }
            default:
                break;
            }
            break;
        case EV_BLOCK_LEAVE:
            switch (e.value) {
            case MD_BLOCK_H:
            case MD_BLOCK_P:
                finish_line(&l);
                l.y += l.base * (l.list_depth ? 0.1f : 0.45f);
                l.heading = false;
                l.size = l.base;
                break;
            case MD_BLOCK_CODE:
                if (l.x > l.left) finish_line(&l);
                if (!add_quad(&l, l.left, l.code_y, l.right - l.left, l.y - l.code_y, NS_THEME_SURFACE)) goto fail;
                l.y += l.base * 0.6f;
                l.code = false;
                l.size = l.base;
                break;
            case MD_BLOCK_LI:
                if (l.x > l.left) finish_line(&l);
                break;
            case MD_BLOCK_QUOTE:
                if (l.quote) {
                    --l.quote;
                    if (l.quote < 16) {
                        float y = l.quote_y[l.quote];
                        if (!add_quad(&l, MD_PAD + 16, y, 3, l.y - y, NS_THEME_BORDER)) goto fail;
                    }
                }
                if (l.indent) --l.indent;
                inset(&l);
                l.y += l.base * 0.35f;
                break;
            case MD_BLOCK_UL:
            case MD_BLOCK_OL:
                if (l.list_depth) --l.list_depth;
                if (l.indent) --l.indent;
                inset(&l);
                l.y += l.base * 0.3f;
                break;
            case MD_BLOCK_TH:
            case MD_BLOCK_TD:
                l.row_end = SDL_max(l.row_end, l.y + l.size * 1.5f + 4);
                ++l.cell;
                l.table_header = false;
                break;
            case MD_BLOCK_TR:
                l.y = l.row_end;
                inset(&l);
                if (!add_quad(&l, l.left, l.y, l.right - l.left, 1, NS_THEME_BORDER)) goto fail;
                break;
            case MD_BLOCK_TABLE:
                l.table_cols = 0;
                l.y += l.base * 0.5f;
                inset(&l);
                break;
            default:
                break;
            }
            break;
        }
    }
    m->height = (m->run_count || m->quad_count) ? l.y + l.base * 2 : 0;
    return true;
fail:
    m->failed = true;
    return false;
}

static void reset_state(ns_markdown *m)
{
    m->text.len = 0;
    m->event_count = 0;
    m->run_count = 0;
    m->quad_count = 0;
    m->width = m->font_px = m->height = 0;
    m->failed = false;
}

ns_markdown *ns_markdown_create(void)
{
    ns_markdown *m = SDL_calloc(1, sizeof *m);
    if (!m) {
        SDL_OutOfMemory();
        return NULL;
    }
    ns_scroll_init(&m->scroll);
    return m;
}

void ns_markdown_destroy(ns_markdown *m)
{
    if (!m) return;
    SDL_free(m->text.data);
    SDL_free(m->events);
    SDL_free(m->runs);
    SDL_free(m->quads);
    SDL_free(m);
}

ns_status ns_markdown_set(ns_markdown *m, const uint8_t *utf8, size_t len, float width, float font_px)
{
    if (!m || (len && !utf8) || !isfinite(width) || !(width > 0) || !isfinite(font_px) || !(font_px > 0))
        return SDL_InvalidParamError("markdown set"), NS_ERROR;
    if (len > NS_MARKDOWN_MAX_SOURCE) return SDL_SetError("Markdown source exceeds %u bytes", NS_MARKDOWN_MAX_SOURCE), NS_ERROR;
    reset_state(m);
    m->width = width;
    m->font_px = font_px;
    const MD_PARSER parser = {
        .abi_version = 0,
        .flags = MD_DIALECT_GITHUB | MD_FLAG_NOHTML,
        .enter_block = on_enter_block,
        .leave_block = on_leave_block,
        .enter_span = on_enter_span,
        .leave_span = on_leave_span,
        .text = on_text,
    };
    if (md_parse((const MD_CHAR *)utf8, (MD_SIZE)len, &parser, m) != 0 || m->failed ||
        !layout(m)) {
        reset_state(m);
        return SDL_SetError("Could not lay out Markdown document"), NS_ERROR;
    }
    return NS_OK;
}

float ns_markdown_height(const ns_markdown *m)
{
    return m ? m->height : 0;
}

size_t ns_markdown_run_count(const ns_markdown *m)
{
    return m ? m->run_count : 0;
}

uint32_t ns_markdown_event(ns_markdown *m, const ns_rect *rect, const ns_event *event)
{
    if (!m || !rect || !event) return NS_SCROLL_NONE;
    ns_scroll_set_extent(&m->scroll, m->height, rect->h);
    return ns_scroll_event(&m->scroll, rect, event, m->font_px * 1.5f);
}

void ns_markdown_reset(ns_markdown *m)
{
    if (m) ns_scroll_snap(&m->scroll, 0);
}

ns_status ns_markdown_draw(ns_app *app, ns_markdown *m, const ns_rect *rect, float scale, uint64_t now)
{
    if (!ns_pen_ok(app, scale) || !m || !rect) return SDL_InvalidParamError("markdown draw"), NS_ERROR;
    ns_pen p = {app, scale};
    ns_scroll_set_extent(&m->scroll, m->height, rect->h);
    if (ns_scroll_step(&m->scroll, now)) ns_frame_wake_at(app, now + 1);
    float off = ns_scroll_offset(&m->scroll);
    ns_rect clip = ns_px(&p, *rect);
    if (ns_scissor_push(app, &clip) != NS_OK) return NS_ERROR;

    for (size_t i = 0; i < m->quad_count; ++i) {
        md_quad q = m->quads[i];
        q.y += rect->y - off;
        if (q.y + q.h <= rect->y || q.y >= rect->y + rect->h) continue;
        if (!ns_fill(&p, (ns_rect){q.x + rect->x, q.y, q.w, q.h}, ns_tok(q.token))) goto fail;
    }
    for (size_t i = 0; i < m->run_count; ++i) {
        const md_run *r = &m->runs[i];
        float y = rect->y + r->y - off;
        if (y + r->font_px * 1.5f <= rect->y || y >= rect->y + rect->h) continue;
        if (r->offset > m->text.len || r->len > m->text.len - r->offset) goto fail;
        ns_color c = ns_tok(r->token);
        float x = rect->x + r->x, baseline = y + r->font_px * 1.15f;
        if (ns_text_run(app, x * scale, baseline * scale, m->text.data + r->offset, r->len,
                        r->font_px * scale, &c) != NS_OK) goto fail;
        if (r->style & NS_MARKDOWN_BOLD)
            if (ns_text_run(app, (x + 0.35f) * scale, baseline * scale, m->text.data + r->offset,
                            r->len, r->font_px * scale, &c) != NS_OK) goto fail;
    }
    if (ns_scissor_pop(app) != NS_OK) return NS_ERROR;
    return NS_OK;
fail:
    ns_scissor_pop(app);
    return NS_ERROR;
}

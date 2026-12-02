#include "font.h"

#include <limits.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_stdinc.h>

static void *shape_malloc(size_t size, void *userdata)
{
    void *ptr = SDL_malloc(size);
    if (!ptr && userdata) *(bool *)userdata = true;
    return ptr;
}

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#define STBTT_ifloor(x) ((int)SDL_floor(x))
#define STBTT_iceil(x) ((int)SDL_ceil(x))
#define STBTT_sqrt SDL_sqrt
#define STBTT_pow SDL_pow
#define STBTT_fmod SDL_fmod
#define STBTT_cos SDL_cos
#define STBTT_acos SDL_acos
#define STBTT_fabs SDL_fabs
#define STBTT_malloc shape_malloc
#define STBTT_free(x, u) ((void)(u), SDL_free(x))
#define STBTT_assert(x) ((void)sizeof(x))
#define STBTT_strlen SDL_strlen
#define STBTT_memcpy SDL_memcpy
#define STBTT_memset SDL_memset
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../vendor/stb/stb_truetype.h"
#pragma GCC diagnostic pop

_Static_assert(offsetof(ns_curve, degree) == 32 && sizeof(ns_curve) == 48,
               "GPU curve layout mismatch");

extern const unsigned char ns_emoji_font_data[];
extern const size_t ns_emoji_font_size;

struct ns_font {
    stbtt_fontinfo info;
    stbtt_fontinfo emoji;
    ns_curve *curves;
    uint32_t count;
    unsigned units_per_em;
    ns_glyph glyphs[];
};

static unsigned be16(const uint8_t *p)
{
    return (unsigned)p[0] << 8 | p[1];
}

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)be16(p) << 16 | be16(p + 2);
}

enum table_id { CMAP, HEAD, HHEA, HMTX, MAXP, GLYF, LOCA, CFF, TABLE_COUNT };
struct table { size_t offset, size; };

static bool font_tables(const uint8_t *data, size_t len, struct table *tables,
                        bool *is_cff)
{
    static const char tags[TABLE_COUNT][5] = {
        "cmap", "head", "hhea", "hmtx", "maxp", "glyf", "loca", "CFF "
    };
    if (!data || len < 12 || len > INT_MAX)
        return SDL_SetError("Font file is missing, truncated, or too large");
    size_t face = 0, header = 0;
    if (SDL_memcmp(data, "ttcf", 4) == 0) {
        uint32_t version = be32(data + 4), count = be32(data + 8);
        size_t extra = version == 0x00020000 ? 12 : 0;
        if ((version != 0x00010000 && version != 0x00020000) || !count ||
            len - 12 < extra || count > (len - 12 - extra) / 4)
            return SDL_SetError("Invalid TrueType collection header");
        header = 12 + (size_t)count * 4 + extra;
        face = be32(data + 12); /* Use the first face of a collection. */
        if (face < header || face > len - 12)
            return SDL_SetError("Invalid first face offset in TrueType collection");
    }
    const uint8_t *dir = data + face;
    *is_cff = SDL_memcmp(dir, "OTTO", 4) == 0;
    if (!*is_cff && be32(dir) != 0x00010000 && be32(dir) != 0x31000000 &&
        SDL_memcmp(dir, "true", 4) != 0)
        return SDL_SetError("Expected a TrueType or OpenType CFF font");
    unsigned count = be16(dir + 4);
    if (!count || count > (len - face - 12) / 16)
        return SDL_SetError("Invalid font table directory");
    size_t dir_end = face + 12 + 16 * count;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *p = dir + 12 + 16 * i;
        size_t off = be32(p + 8), size = be32(p + 12);
        if (off > len || size > len - off ||
            (size && (off < header || (off < dir_end && off + size > face))))
            return SDL_SetError("Font table %.4s is outside its data area", (const char *)p);
        for (unsigned t = 0; t < TABLE_COUNT; ++t) {
            if (SDL_memcmp(p, tags[t], 4) != 0) continue;
            if (off == 0 || tables[t].offset)
                return SDL_SetError("Invalid or duplicate font table %s", tags[t]);
            tables[t] = (struct table){off, size};
            break;
        }
    }
    return true;
}

/* Validate the arrays and search fields that stbtt_FindGlyphIndex will use. */
static bool valid_cmap(const uint8_t *map, size_t available, unsigned format,
                       unsigned glyphs)
{
    if (format == 12 || format == 13) {
        if (available < 16 || be16(map + 2) != 0) return false;
        uint32_t len = be32(map + 4), groups = be32(map + 12), prior = 0;
        if (len > available || len < 16 || groups > (len - 16) / 12) return false;
        for (uint32_t i = 0; i < groups; ++i) {
            const uint8_t *group = map + 16 + 12 * i;
            uint32_t first = be32(group), last = be32(group + 4), id = be32(group + 8);
            if (first > last || last > 0x10ffff || (i && first <= prior) ||
                id >= glyphs || (format == 12 && last - first >= glyphs - id))
                return false;
            prior = last;
        }
        return true;
    }
    if (available < 6) return false;
    unsigned len = be16(map + 2);
    if (len > available) return false;
    if (format == 0) return len >= 262;
    if (format == 6) {
        return len >= 10 && be16(map + 8) <= (len - 10) / 2 &&
               be16(map + 6) + be16(map + 8) <= 65536;
    }

    if (len < 16) return false;
    unsigned segx2 = be16(map + 6), segs = segx2 / 2;
    if (!segs || (segx2 & 1) || segs > (len - 16) / 8) return false;
    unsigned search = 2, selector = 0;
    while (search * 2 <= segx2) { search *= 2; ++selector; }
    if (be16(map + 8) != search || be16(map + 10) != selector ||
        be16(map + 12) != segx2 - search) return false;
    unsigned prior = 0;
    for (unsigned i = 0; i < segs; ++i) {
        unsigned off = 16 + 6 * segs + 2 * i;
        unsigned first = be16(map + 16 + 2 * segs + 2 * i);
        unsigned last = be16(map + 14 + 2 * i);
        unsigned delta = be16(map + off);
        if (first > last || (i && first <= prior)) return false;
        if (delta && ((delta & 1) || off + delta < 16 + 8 * segs ||
                      off + delta + 2 * (last - first) + 2 > len)) return false;
        prior = last;
    }
    return prior == 0xffff;
}

static bool font_cmap(const uint8_t *data, struct table cmap, stbtt_fontinfo *info)
{
    const uint8_t *p = data + cmap.offset;
    unsigned count = be16(p + 2), records = 4 + 8 * count;
    if (be16(p) != 0 || records > cmap.size) return SDL_SetError("Invalid font cmap header");
    unsigned best = 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *r = p + 4 + 8 * i;
        unsigned platform = be16(r), encoding = be16(r + 2);
        size_t off = be32(r + 4);
        if (off < records || off > cmap.size - 2)
            return SDL_SetError("Invalid font cmap subtable offset");
        if (platform != 0 && !(platform == 3 && (encoding == 1 || encoding == 10)))
            continue;
        unsigned format = be16(p + off);
        unsigned rank = format == 12 ? 5 : format == 13 ? 4 : format == 4 ? 3 :
                        format == 6 ? 2 : format == 0 ? 1 : 0;
        if (!rank) continue;
        if (!valid_cmap(p + off, cmap.size - off, format, (unsigned)info->numGlyphs))
            return SDL_SetError("Invalid font cmap format %u", format);
        if (rank >= best) {
            best = rank;
            info->index_map = (int)(cmap.offset + off);
        }
    }
    return best != 0 || SDL_SetError("Font has no supported Unicode cmap");
}

static size_t glyph_offset(const stbtt_fontinfo *info, unsigned index)
{
    const uint8_t *loca = info->data + info->loca;
    return info->indexToLocFormat ? be32(loca + 4 * index) : 2 * be16(loca + 2 * index);
}

static bool valid_simple(const uint8_t *p, size_t len, unsigned contours)
{
    if (len < 2 * contours + 2) return false;
    unsigned n = 0;
    for (unsigned i = 0; i < contours; ++i) {
        unsigned end = be16(p + 2 * i);
        if (end < n) return false;
        n = end + 1;
    }
    size_t pos = 2 * contours + 2 + be16(p + 2 * contours), coord_bytes = 0;
    unsigned contour = 0, first = 0;
    for (unsigned i = 0; i < n;) {
        if (pos >= len) return false;
        unsigned flags = p[pos++], run = 1;
        if (flags & 8) {
            if (pos >= len) return false;
            run += p[pos++];
            if (run > n - i) return false;
        }
        coord_bytes += run * ((flags & 2 ? 1 : flags & 16 ? 0 : 2) +
                              (flags & 4 ? 1 : flags & 32 ? 0 : 2));
        while (contour < contours && first < i + run) {
            unsigned end = be16(p + 2 * contour++);
            /* stb requires a second point if a contour starts off-curve. */
            if (first >= i && first == end && !(flags & 1)) return false;
            first = end + 1;
        }
        i += run;
    }
    return coord_bytes <= len - pos;
}

/* Check composite references before stb recursively expands them. */
static bool valid_glyph(const stbtt_fontinfo *info, unsigned i, uint8_t *depth, unsigned level)
{
    enum { MAX_DEPTH = 64, VISITING = 255 };
    if (level >= MAX_DEPTH || depth[i] == VISITING) return false;
    if (depth[i]) return level + depth[i] <= MAX_DEPTH;
    depth[i] = VISITING;
    unsigned height = 1;
    size_t start = glyph_offset(info, i), len = glyph_offset(info, i + 1) - start;
    if (len) {
        const uint8_t *p = info->data + info->glyf + start;
        if (len < 10 || (int16_t)be16(p + 2) > (int16_t)be16(p + 6) ||
            (int16_t)be16(p + 4) > (int16_t)be16(p + 8)) return false;
        int contours = (int16_t)be16(p);
        p += 10;
        len -= 10;
        if (contours > 0 && !valid_simple(p, len, (unsigned)contours)) return false;
        if (contours < 0) {
            if (contours != -1) return false;
            bool instructions = false;
            unsigned flags;
            do {
                if (len < 4) return false;
                flags = be16(p);
                unsigned id = be16(p + 2);
                unsigned transform = flags & (8 | 64 | 128);
                unsigned size = 4 + (flags & 1 ? 4 : 2) +
                                (transform == 8 ? 2 : transform == 64 ? 4 : transform == 128 ? 8 : 0);
                /* stb does not support point-attached components. */
                if (!(flags & 2) || (transform & (transform - 1)) || len < size ||
                    id >= (unsigned)info->numGlyphs || !valid_glyph(info, id, depth, level + 1))
                    return false;
                unsigned child_height = depth[id] + 1u;
                if (child_height > height) height = child_height;
                instructions |= (flags & 256) != 0;
                p += size;
                len -= size;
            } while (flags & 32);
            if (instructions && (len < 2 || be16(p) > len - 2)) return false;
        }
    }
    depth[i] = (uint8_t)height;
    return true;
}

static bool font_glyf(const stbtt_fontinfo *info, size_t loca_size, size_t glyf_size)
{
    unsigned n = (unsigned)info->numGlyphs;
    if (info->indexToLocFormat > 1 || loca_size < (n + 1) * (info->indexToLocFormat ? 4 : 2))
        return SDL_SetError("Invalid font loca table size or format");
    size_t prior = 0;
    for (unsigned i = 0; i <= n; ++i) {
        size_t off = glyph_offset(info, i);
        if (off < prior || off > glyf_size) return SDL_SetError("Invalid font loca entry %u", i);
        prior = off;
    }
    uint8_t *depth = SDL_calloc(n, sizeof(*depth));
    if (!depth) return SDL_OutOfMemory();
    bool valid = true;
    for (unsigned i = 0; i < n && valid; ++i) {
        if (!valid_glyph(info, i, depth, 0))
            valid = SDL_SetError("Invalid or unsupported TrueType glyph %u", i);
    }
    SDL_free(depth);
    return valid;
}

/* stb's CFF initializer assumes a fictitious 512 MiB buffer. Initialize its
   value fields from the real table range and check each INDEX directory. */
static bool cff_index(stbtt__buf *buf, stbtt__buf *out)
{
    const size_t available = (size_t)(buf->size - buf->cursor);
    if (available < 2) return false;
    const uint8_t *p = buf->data + buf->cursor;
    unsigned count = be16(p);
    size_t used = 2;
    if (count) {
        if (available < 3 || p[2] < 1 || p[2] > 4) return false;
        unsigned width = p[2];
        used = 3 + (count + 1) * width;
        if (used > available) return false;
        uint32_t prior = 1;
        for (unsigned i = 0; i <= count; ++i) {
            uint32_t offset = 0;
            for (unsigned j = 0; j < width; ++j) offset = (offset << 8) | p[3 + i * width + j];
            if ((!i && offset != 1) || offset < prior || offset - 1 > available - used)
                return false;
            prior = offset;
        }
        used += prior - 1;
    }
    *out = stbtt__buf_range(buf, buf->cursor, (int)used);
    buf->cursor += (int)used;
    return true;
}

static bool cff_index_at(stbtt__buf cff, uint32_t offset, stbtt__buf *out)
{
    if (offset >= (unsigned)cff.size) return false;
    cff.cursor = (int)offset;
    return cff_index(&cff, out);
}

static bool cff_local_subrs(stbtt__buf cff, stbtt__buf dict, stbtt__buf *out)
{
    stbtt_uint32 priv[2] = {0}, offset = 0;
    stbtt__dict_get_ints(&dict, 18, 2, priv);
    if (!priv[0] && !priv[1]) return true;
    if (priv[1] > (unsigned)cff.size || priv[0] > (unsigned)cff.size - priv[1]) return false;
    stbtt__buf private_dict = stbtt__buf_range(&cff, (int)priv[1], (int)priv[0]);
    stbtt__dict_get_ints(&private_dict, 19, 1, &offset);
    return !offset || (offset <= (unsigned)cff.size - priv[1] &&
                       cff_index_at(cff, priv[1] + offset, out));
}

static bool cff_select(stbtt__buf select, unsigned dicts, unsigned glyphs)
{
    const uint8_t *p = select.data;
    if (select.size < 1) return false;
    if (p[0] == 0) {
        if ((unsigned)select.size - 1 < glyphs) return false;
        for (unsigned i = 0; i < glyphs; ++i)
            if (p[1 + i] >= dicts) return false;
        return true;
    }
    if (p[0] != 3 || select.size < 5) return false;
    unsigned ranges = be16(p + 1);
    if (!ranges || ranges > ((unsigned)select.size - 5) / 3) return false;
    unsigned prior = 0;
    for (unsigned i = 0; i < ranges; ++i) {
        unsigned first = be16(p + 3 + 3 * i);
        if ((!i && first != 0) || (i && first <= prior) || first >= glyphs || p[5 + 3 * i] >= dicts)
            return false;
        prior = first;
    }
    return be16(p + 3 + 3 * ranges) == glyphs;
}

static bool font_cff(stbtt_fontinfo *info, struct table table)
{
    const uint8_t *p = info->data + table.offset;
    if (table.size < 4 || table.size >= 0x40000000 || p[0] != 1 ||
        p[2] < 4 || p[2] > table.size || p[3] < 1 || p[3] > 4) return false;
    info->cff = stbtt__new_buf(p, table.size);
    stbtt__buf scan = info->cff, names, top, strings;
    scan.cursor = p[2];
    if (!cff_index(&scan, &names) || !cff_index(&scan, &top) ||
        stbtt__cff_index_count(&names) != 1 || stbtt__cff_index_count(&top) != 1 ||
        !cff_index(&scan, &strings) || !cff_index(&scan, &info->gsubrs)) return false;
    stbtt__buf dict = stbtt__cff_index_get(top, 0);
    stbtt_uint32 type = 2, chars = 0, fdarray = 0, fdselect = 0;
    stbtt__dict_get_ints(&dict, 0x106, 1, &type);
    stbtt__dict_get_ints(&dict, 17, 1, &chars);
    stbtt__dict_get_ints(&dict, 0x124, 1, &fdarray);
    stbtt__dict_get_ints(&dict, 0x125, 1, &fdselect);
    if (type != 2 || !chars || !cff_index_at(info->cff, chars, &info->charstrings) ||
        stbtt__cff_index_count(&info->charstrings) != info->numGlyphs ||
        !cff_local_subrs(info->cff, dict, &info->subrs)) return false;
    if (!fdarray && !fdselect) return true;
    if (!fdarray || !fdselect || fdselect >= table.size ||
        !cff_index_at(info->cff, fdarray, &info->fontdicts)) return false;
    int dicts = stbtt__cff_index_count(&info->fontdicts);
    info->fdselect = stbtt__buf_range(&info->cff, (int)fdselect, (int)(table.size - fdselect));
    if (!dicts || !cff_select(info->fdselect, (unsigned)dicts, (unsigned)info->numGlyphs)) return false;
    for (int i = 0; i < dicts; ++i) {
        stbtt__buf unused = {0};
        if (!cff_local_subrs(info->cff, stbtt__cff_index_get(info->fontdicts, i), &unused))
            return false;
    }
    return true;
}

static bool font_info(const uint8_t *data, size_t len, stbtt_fontinfo *info, unsigned *em)
{
    struct table t[TABLE_COUNT] = {0};
    bool is_cff = false;
    if (!font_tables(data, len, t, &is_cff)) return false;
    if (t[CMAP].size < 4 || t[HEAD].size < 54 || t[HHEA].size < 36 || t[MAXP].size < 6)
        return SDL_SetError("Missing or truncated essential font table (cmap, head, hhea or maxp)");
    const uint8_t *head = data + t[HEAD].offset, *maxp = data + t[MAXP].offset;
    unsigned n = be16(maxp + 4), metrics = be16(data + t[HHEA].offset + 34);
    *em = be16(head + 18);
    if (*em < 16 || *em > 16384 || be32(head + 12) != 0x5f0f3cf5)
        return SDL_SetError("Invalid font head or units per em");
    if (!n || be32(maxp) != (is_cff ? 0x00005000 : 0x00010000) || (!is_cff && t[MAXP].size < 32))
        return SDL_SetError("Invalid font maxp table");
    if (!metrics || metrics > n || t[HMTX].size < 4 * metrics + 2 * (n - metrics))
        return SDL_SetError("Invalid font hmtx table or horizontal metric count");
    info->data = (uint8_t *)data; /* stb's outline/cmap routines do not write font bytes. */
    info->numGlyphs = (int)n;
    info->hhea = (int)t[HHEA].offset;
    info->hmtx = (int)t[HMTX].offset;
    if (!font_cmap(data, t[CMAP], info)) return false;
    if (is_cff) {
        return (t[CFF].offset && font_cff(info, t[CFF])) ||
               SDL_SetError("Missing, invalid or unsupported OpenType CFF1 table");
    }
    if (!t[GLYF].offset || !t[LOCA].offset) return SDL_SetError("Missing TrueType glyf or loca table");
    info->glyf = (int)t[GLYF].offset;
    info->loca = (int)t[LOCA].offset;
    info->indexToLocFormat = (int)be16(head + 50);
    return font_glyf(info, t[LOCA].size, t[GLYF].size);
}

/* stbtt_GetGlyphShapeT2 does not check its vertex allocation before writing.
   Use its count and output passes directly, reusing the first pass's box. */
static bool cff_shape(const stbtt_fontinfo *info, int id, ns_glyph *glyph,
                      stbtt_vertex **vertices, int *n)
{
    stbtt__csctx bounds = STBTT__CSCTX_INIT(1), output = STBTT__CSCTX_INIT(0);
    if (!stbtt__run_charstring(info, id, &bounds))
        return SDL_SetError("Invalid or unsupported CFF charstring for glyph %d", id);
    *n = bounds.num_vertices;
    glyph->x0 = (float)bounds.min_x;
    glyph->y0 = (float)bounds.min_y;
    glyph->x1 = (float)bounds.max_x;
    glyph->y1 = (float)bounds.max_y;
    if (!*n) return true;
    size_t bytes;
    if (!SDL_size_mul_check_overflow((size_t)*n, sizeof(**vertices), &bytes))
        return SDL_SetError("CFF glyph %d has too many vertices", id);
    *vertices = output.pvertices = SDL_malloc(bytes);
    if (!*vertices) return SDL_OutOfMemory();
    return stbtt__run_charstring(info, id, &output) ||
           SDL_SetError("Cannot extract CFF glyph %d", id);
}

static bool reserve_curves(ns_font *font, size_t *capacity, unsigned extra)
{
    const size_t limit = UINT32_MAX / sizeof(*font->curves); /* SDL_GPU buffer size is uint32. */
    if (extra > limit - font->count) return SDL_SetError("Font has too many outline curves");
    size_t needed = font->count + (size_t)extra;
    if (needed > *capacity) {
        size_t grown = *capacity ? *capacity * 2 : 256;
        size_t next = SDL_max(needed, SDL_min(grown, limit));
        ns_curve *curves = SDL_realloc(font->curves, next * sizeof(*curves));
        if (!curves) return SDL_OutOfMemory();
        font->curves = curves;
        *capacity = next;
    }
    return true;
}

static bool extract_glyph(ns_font *font, stbtt_fontinfo *info, int id, ns_glyph *g, size_t *capacity)
{
    int advance;
    stbtt_GetGlyphHMetrics(info, id, &advance, NULL);
    *g = (ns_glyph){.advance = (float)(uint16_t)advance, .first = font->count};
    stbtt_vertex *vertices = NULL;
    int n = 0;
    bool ok;
    if (info->cff.size) {
        ok = cff_shape(info, id, g, &vertices, &n);
    } else {
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        stbtt_GetGlyphBox(info, id, &x0, &y0, &x1, &y1);
        g->x0 = (float)x0; g->y0 = (float)y0;
        g->x1 = (float)x1; g->y1 = (float)y1;
        bool oom = false;
        info->userdata = &oom;
        n = stbtt_GetGlyphShape(info, id, &vertices);
        info->userdata = NULL;
        ok = !oom || SDL_OutOfMemory();
    }
    float w = g->x1 - g->x0, h = g->y1 - g->y0;
    if (ok && n && w > 0.001f && h > 0.001f) {
        ok = reserve_curves(font, capacity, (unsigned)n);
        if (ok) {
            float iw = 1.0f / w, ih = 1.0f / h;
            float x = (0.0f - g->x0) * iw, y = (g->y1 - 0.0f) * ih;
            for (int i = 0; i < n; ++i) {
                const stbtt_vertex *v = &vertices[i];
                float vx = ((float)v->x - g->x0) * iw, vy = (g->y1 - (float)v->y) * ih;
                if (v->type != STBTT_vmove) {
                    ns_curve *curve = &font->curves[font->count++];
                    *curve = (ns_curve){.p0 = {x, y}, .p1 = {vx, vy}, .degree = 1};
                    if (v->type == STBTT_vcurve || v->type == STBTT_vcubic) {
                        curve->p1[0] = ((float)v->cx - g->x0) * iw;
                        curve->p1[1] = (g->y1 - (float)v->cy) * ih;
                        curve->p2[0] = vx;
                        curve->p2[1] = vy;
                        curve->degree = 2;
                        if (v->type == STBTT_vcubic) {
                            curve->p2[0] = ((float)v->cx1 - g->x0) * iw;
                            curve->p2[1] = (g->y1 - (float)v->cy1) * ih;
                            curve->p3[0] = vx;
                            curve->p3[1] = vy;
                            curve->degree = 3;
                        }
                    }
                }
                x = vx;
                y = vy;
            }
            g->count = font->count - g->first;
        }
    }
    stbtt_FreeShape(info, vertices);
    return ok;
}

static int glyph_index(const stbtt_fontinfo *info, uint32_t cp)
{
    int id = stbtt_FindGlyphIndex(info, (int)cp);
    return (unsigned)id < (unsigned)info->numGlyphs ? id : 0;
}

ns_font *ns_font_create(const uint8_t *bytes, size_t len)
{
    stbtt_fontinfo info = {0}, emoji = {0};
    unsigned em = 0, emoji_em = 0;
    if (!font_info(bytes, len, &info, &em) ||
        !font_info(ns_emoji_font_data, ns_emoji_font_size, &emoji, &emoji_em)) return NULL;
    size_t slots = (size_t)info.numGlyphs + emoji.numGlyphs;
    ns_font *font = SDL_malloc(sizeof(*font) + slots * sizeof(*font->glyphs));
    if (!font) { SDL_OutOfMemory(); return NULL; }
    font->info = info;
    font->emoji = emoji;
    font->curves = NULL;
    font->count = 0;
    font->units_per_em = em;
    size_t capacity = 0;
    for (int i = 0; i < info.numGlyphs; ++i) {
        if (!extract_glyph(font, &font->info, i, &font->glyphs[i], &capacity)) goto failed;
    }
    /* Match the primary font's cells; the fallback must not overlap adjacent widget text. */
    const ns_glyph *space = &font->glyphs[glyph_index(&info, ' ')];
    const ns_glyph *cap = &font->glyphs[glyph_index(&info, 'H')];
    float cell = space->advance > 0 ? space->advance : em * 0.6f;
    float center = cap->count ? (cap->y0 + cap->y1) * 0.5f : em * 0.35f;
    for (int i = 1; i < emoji.numGlyphs; ++i) {
        ns_glyph *g = &font->glyphs[info.numGlyphs + i];
        if (!extract_glyph(font, &font->emoji, i, g, &capacity)) goto failed;
        float w = g->x1 - g->x0, h = g->y1 - g->y0;
        if (g->count) {
            float scale = SDL_min((float)em / emoji_em, SDL_min(cell * 0.94f / w, em * 0.9f / h));
            g->x0 = (cell - w * scale) * 0.5f;
            g->x1 = g->x0 + w * scale;
            g->y0 = center - h * scale * 0.5f;
            g->y1 = center + h * scale * 0.5f;
        }
        g->advance = cell;
    }
    return font;
failed:
    ns_font_destroy(font);
    return NULL;
}

void ns_font_discard_curves(ns_font *font)
{
    SDL_free(font->curves);
    font->curves = NULL;
    font->count = 0;
}

void ns_font_destroy(ns_font *font)
{
    if (!font) return;
    ns_font_discard_curves(font);
    SDL_free(font);
}

const ns_glyph *ns_font_glyph(const ns_font *font, uint32_t cp)
{
    if (cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) return font->glyphs;
    int id = glyph_index(&font->info, cp);
    if (id) return &font->glyphs[id];
    if (cp == 0x2011) {
        /* The non-breaking hyphen has the same shape; keep its original codepoint in layout. */
        id = glyph_index(&font->info, 0x2010);
        if (id) return &font->glyphs[id];
    }
    id = glyph_index(&font->emoji, cp);
    return id ? &font->glyphs[font->info.numGlyphs + id] : font->glyphs;
}

float ns_font_scale(const ns_font *font, float em_px)
{
    return em_px / (float)font->units_per_em;
}

const ns_curve *ns_font_curves(const ns_font *font, uint32_t *count)
{
    if (count) *count = font->count;
    return font->curves;
}

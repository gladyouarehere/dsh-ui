#include "internal.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <string.h>

void ns_batch_reset(ns_batch *batch)
{
    batch->depth = batch->op_count = batch->quad_count = 0;
    batch->job_count = batch->prepared_count = 0;
}

static bool valid_rect(const ns_rect *r)
{
    return r && isfinite(r->x) && isfinite(r->y) && isfinite(r->w) &&
        isfinite(r->h) && r->w >= 0 && r->h >= 0;
}

static bool same_clip(const ns_rect *a, const ns_rect *b)
{
    return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}

ns_status ns_quad(ns_app *app, const ns_rect *r, const ns_color *color)
{
    if (!app || !app->in_frame || !color || !valid_rect(r)) {
        SDL_SetError("Expected a valid quad inside a frame");
        return NS_ERROR;
    }
    return ns_batch_emit(app->batch, r, color, NS_SOLID) ? NS_OK : NS_ERROR;
}

static bool emit_vertices(ns_batch *batch, const float xy[4][2], const ns_color *color,
                          uint32_t pipeline, const ns_image *image, uint64_t version,
                          float u0, float u1, float v1)
{
    if (!color->a) return true;
    uint32_t quad = batch->quad_count;
    if (quad == NS_MAX_QUADS) {
        SDL_SetError("Frame quad limit exceeded (%d)", NS_MAX_QUADS);
        return false;
    }
    const ns_rect *clip = batch->depth ? &batch->scissors[batch->depth - 1] :
        &(const ns_rect){0, 0, FLT_MAX, FLT_MAX};
    const ns_draw_op *last = batch->op_count ? &batch->ops[batch->op_count - 1] : NULL;
    if (!last || last->pipeline != pipeline || last->image != image ||
        last->image_version != version || !same_clip(clip, &last->clip)) {
        batch->ops[batch->op_count++] = (ns_draw_op){*clip, quad, 0, pipeline, image, version};
    }
    ++batch->ops[batch->op_count - 1].count;
    ns_vertex *v = batch->vertices[quad];
    v[0] = (ns_vertex){xy[0][0], xy[0][1], u0, 0, *color};
    v[1] = (ns_vertex){xy[1][0], xy[1][1], u1, 0, *color};
    v[2] = (ns_vertex){xy[2][0], xy[2][1], u1, v1, *color};
    v[3] = (ns_vertex){xy[3][0], xy[3][1], u0, v1, *color};
    ++batch->quad_count;
    return true;
}

static bool emit_quad(ns_batch *batch, const ns_rect *r, const ns_color *color,
                      uint32_t pipeline, const ns_image *image, uint64_t version)
{
    float right = r->x + r->w, bottom = r->y + r->h;
    if (!isfinite(right) || !isfinite(bottom)) {
        SDL_SetError("Quad endpoints exceed drawable coordinate range");
        return false;
    }
    if (right == r->x || bottom == r->y) return true;
    const float xy[4][2] = {{r->x, r->y}, {right, r->y}, {right, bottom}, {r->x, bottom}};
    bool image_uv = pipeline == NS_IMAGE_PIPELINE;
    float job = pipeline == NS_TEXT_PIPELINE ? (float)batch->job_count : 0;
    float u0 = image_uv ? 0.0f : job, u1 = image_uv ? 1.0f : job;
    return emit_vertices(batch, xy, color, pipeline, image, version, u0, u1,
                         image_uv ? 1.0f : 0.0f);
}

bool ns_batch_emit(ns_batch *batch, const ns_rect *r, const ns_color *color, uint32_t pipeline)
{
    return emit_quad(batch, r, color, pipeline, NULL, 0);
}

bool ns_batch_emit_image(ns_batch *batch, const ns_rect *r, const ns_color *color,
                         const ns_image *image, uint64_t version)
{
    return emit_quad(batch, r, color, NS_IMAGE_PIPELINE, image, version);
}

ns_status ns_segment(ns_app *app, float x0, float y0, float x1, float y1,
                     float width, const ns_color *color)
{
    if (!app || !app->in_frame || !color || !isfinite(x0) || !isfinite(y0) ||
        !isfinite(x1) || !isfinite(y1) || !isfinite(width) || width < 0.0f) {
        SDL_SetError("Expected a finite segment inside a frame");
        return NS_ERROR;
    }
    if (width == 0.0f || !color->a) return NS_OK;
    float dx = x1 - x0, dy = y1 - y0;
    float len = hypotf(dx, dy);
    if (!(len > 1e-4f)) return NS_OK;
    float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    const float xy[4][2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny},
                            {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}};
    for (unsigned i = 0; i < 4; ++i)
        if (!isfinite(xy[i][0]) || !isfinite(xy[i][1])) {
            SDL_SetError("Segment endpoints exceed drawable coordinate range");
            return NS_ERROR;
        }
    return emit_vertices(app->batch, xy, color, NS_SOLID, NULL, 0, 0, 0, 0) ? NS_OK : NS_ERROR;
}

ns_status ns_scissor_push(ns_app *app, const ns_rect *r)
{
    if (!app || !app->in_frame || !valid_rect(r) || app->batch->depth == NS_MAX_SCISSORS) {
        SDL_SetError("Expected a valid scissor inside a frame (maximum depth %d)", NS_MAX_SCISSORS);
        return NS_ERROR;
    }
    app->batch->scissors[app->batch->depth++] = *r;
    return NS_OK;
}

ns_status ns_scissor_pop(ns_app *app)
{
    if (!app || !app->in_frame || !app->batch->depth) {
        SDL_SetError("No scissor to pop in the current frame");
        return NS_ERROR;
    }
    --app->batch->depth;
    return NS_OK;
}

static uint64_t hash_word(uint64_t hash, uint64_t word)
{
    return (hash ^ word) * UINT64_C(1099511628211);
}

static uint64_t hash_words(uint64_t hash, const void *data, size_t bytes)
{
    const uint8_t *p = data;
    while (bytes >= sizeof(uint64_t)) {
        uint64_t word;
        memcpy(&word, p, sizeof word);
        hash = hash_word(hash, word);
        p += sizeof word;
        bytes -= sizeof word;
    }
    assert(!bytes);
    return hash;
}

static uint64_t hash_quads(const ns_batch *batch, uint64_t hash, uint32_t pipeline,
                           uint32_t start, uint32_t end)
{
    if (end <= start) return hash;
    if (pipeline == NS_SOLID || pipeline == NS_IMAGE_PIPELINE)
        return hash_words(hash, batch->vertices + start, (end - start) * sizeof batch->vertices[0]);
    for (uint32_t i = start; i < end; ++i) {
        const ns_vertex *v = batch->vertices[i];
        const ns_glyph_job *job = &batch->jobs[(uint32_t)v->u];
        uint32_t color;
        memcpy(&color, &v->color, sizeof color);
        hash = hash_words(hash_word(hash, color), &job->rect, sizeof job->rect);
        hash = hash_word(hash, (uint64_t)job->first << 32 | job->count);
    }
    return hash;
}

uint64_t ns_batch_fingerprint(const ns_batch *batch, uint32_t from, uint32_t to)
{
    assert(from <= to && to <= batch->quad_count);
    uint64_t hash = hash_word(UINT64_C(14695981039346656037), batch->quad_count - (to - from));
    uint64_t clips = UINT64_C(14695981039346656037);

    // Removing the overlay can join two runs under the same clip.
    const ns_rect *clip = NULL;
    const ns_image *img = NULL;
    uint64_t img_ver = 0;
    uint32_t count = 0, pipeline = NS_SOLID;
    for (uint32_t i = 0; i < batch->op_count; ++i) {
        const ns_draw_op *op = &batch->ops[i];
        uint32_t end = op->first + op->count;
        hash = hash_quads(batch, hash, op->pipeline, op->first, SDL_min(end, from));
        hash = hash_quads(batch, hash, op->pipeline, SDL_max(op->first, to), end);
        uint32_t lo = SDL_max(op->first, from), hi = SDL_min(op->first + op->count, to);
        uint32_t kept = op->count - (hi > lo ? hi - lo : 0);
        if (!kept) continue;
        if (clip && (pipeline != op->pipeline || img != op->image || img_ver != op->image_version ||
                     !same_clip(clip, &op->clip))) {
            clips = hash_words(hash_word(hash_word(clips, pipeline), count), clip, sizeof *clip);
            if (img) clips = hash_word(hash_word(clips, (uintptr_t)img), img_ver);
            count = 0;
        }
        clip = &op->clip;
        pipeline = op->pipeline;
        img = op->image;
        img_ver = op->image_version;
        count += kept;
    }
    if (clip) {
        clips = hash_words(hash_word(hash_word(clips, pipeline), count), clip, sizeof *clip);
        if (img) clips = hash_word(hash_word(clips, (uintptr_t)img), img_ver);
    }
    return hash_word(hash, clips);
}

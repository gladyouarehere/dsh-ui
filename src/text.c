#include "internal.h"
#include "utf8.h"
#include <math.h>

static bool emit_glyph(ns_batch *batch, const ns_glyph *g, const ns_rect *r, const ns_color *color)
{
    if (!isfinite(r->x) || !isfinite(r->y) || !isfinite(r->w) || !isfinite(r->h))
        return SDL_SetError("Glyph exceeds drawable coordinate range");
    if (r->x + r->w == r->x || r->y + r->h == r->y) return true;
    if (g->count > NS_MAX_PREPARED - batch->prepared_count)
        return SDL_SetError("Frame glyph curve limit exceeded (%d)", NS_MAX_PREPARED);
    if (!ns_batch_emit(batch, r, color, NS_TEXT_PIPELINE)) return false;
    batch->jobs[batch->job_count++] = (ns_glyph_job){*r, g->first, g->count, batch->prepared_count, 0};
    batch->prepared_count += g->count;
    return true;
}

static bool walk(const ns_font *font, const uint8_t *text, size_t len, float em, float pen,
                 float y, const ns_color *color, ns_batch *batch, float *advance)
{
    if (!font || (len && !text) || !isfinite(em) || em <= 0)
        return SDL_SetError("Expected a font, UTF-8 slice and positive finite EM size");
    float scale = ns_font_scale(font, em);
    unsigned column = 0;
    while (len) {
        uint32_t cp = ns_utf8_next(&text, &len);
        if (cp == UINT32_MAX) return SDL_SetError("Invalid UTF-8 in text run");
        if (cp == '\n' || cp == '\r') return SDL_SetError("Text run must be a single line");
        unsigned cells = cp == '\t' ? 4 - column : 1;
        column = (column + cells) % 4;
        const ns_glyph *g = ns_font_glyph(font, cp == '\t' ? ' ' : cp);
        if (batch && cp != '\t' && g->count) {
            const ns_rect rect = {pen + g->x0 * scale, y - g->y1 * scale,
                                  (g->x1 - g->x0) * scale, (g->y1 - g->y0) * scale};
            if (!emit_glyph(batch, g, &rect, color)) return false;
        }
        pen += g->advance * scale * cells;
    }
    if (!isfinite(pen)) return SDL_SetError("Text run exceeds drawable coordinate range");
    if (advance) *advance = pen;
    return true;
}

ns_status ns_glyph_rect(ns_app *app, uint32_t codepoint, const ns_rect *rect, const ns_color *color)
{
    if (!app || !app->in_frame || !app->font || !rect || !color ||
        !isfinite(rect->x) || !isfinite(rect->y) || !isfinite(rect->w) || !isfinite(rect->h) ||
        rect->w < 0.0f || rect->h < 0.0f) {
        SDL_SetError("Expected a glyph rectangle inside a frame");
        return NS_ERROR;
    }
    const ns_glyph *g = ns_font_glyph(app->font, codepoint);
    if (!g->count || !color->a) return NS_OK;
    ns_batch *batch = app->batch;
    uint32_t quads = batch->quad_count, ops = batch->op_count;
    uint32_t jobs = batch->job_count, prepared = batch->prepared_count;
    uint32_t last_count = ops ? batch->ops[ops - 1].count : 0;
    if (emit_glyph(batch, g, rect, color)) return NS_OK;
    batch->quad_count = quads;
    batch->op_count = ops;
    batch->job_count = jobs;
    batch->prepared_count = prepared;
    if (ops) batch->ops[ops - 1].count = last_count;
    return NS_ERROR;
}

ns_status ns_text_measure(const ns_app *app, const uint8_t *text, size_t len, float em, float *width)
{
    if (!app || !width) {
        SDL_SetError("Expected an app and width output");
        return NS_ERROR;
    }
    return walk(app->font, text, len, em, 0, 0, NULL, NULL, width) ? NS_OK : NS_ERROR;
}

ns_status ns_text_run(ns_app *app, float x, float y, const uint8_t *text,
                      size_t len, float em, const ns_color *color)
{
    if (!app || !app->in_frame || !color || !isfinite(x) || !isfinite(y)) {
        SDL_SetError("Expected a text run inside a frame with finite coordinates and color");
        return NS_ERROR;
    }
    ns_batch *batch = app->batch;
    uint32_t quads = batch->quad_count, ops = batch->op_count;
    uint32_t jobs = batch->job_count, prepared = batch->prepared_count;
    uint32_t last_count = ops ? batch->ops[ops - 1].count : 0;
    if (walk(app->font, text, len, em, x, y, color, color->a ? batch : NULL, NULL)) return NS_OK;
    batch->quad_count = quads;
    batch->op_count = ops;
    batch->job_count = jobs;
    batch->prepared_count = prepared;
    if (ops) batch->ops[ops - 1].count = last_count;
    return NS_ERROR;
}

ns_status ns_text_set_sharpen(ns_app *app, float amount)
{
    if (!app || app->in_frame || !(amount >= 0 && amount <= 1)) {
        SDL_SetError("Set text sharpening between frames to an amount in [0,1]");
        return NS_ERROR;
    }
    if (app->text_sharpen != amount) {
        app->text_sharpen = amount;
        app->last_draw_valid = false;
        if (!app->unavailable) app->idle_wait = false;
    }
    return NS_OK;
}

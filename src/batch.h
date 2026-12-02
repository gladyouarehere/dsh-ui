#ifndef NS_BATCH_H
#define NS_BATCH_H
#include "nitrostack.h"
#include <stdbool.h>

enum { NS_MAX_QUADS = 16384, NS_MAX_SCISSORS = 16, NS_MAX_PREPARED = 524288 };
enum { NS_SOLID, NS_TEXT_PIPELINE, NS_IMAGE_PIPELINE };

typedef struct {
    float x, y, u, v;
    ns_color color;
} ns_vertex;
_Static_assert(sizeof(ns_vertex) == 20 && offsetof(ns_vertex, color) == 16,
               "quad shader vertex layout");

typedef struct {
    ns_rect clip;
    uint32_t first, count; /* in quads */
    uint32_t pipeline;
    const ns_image *image;
    uint64_t image_version;
} ns_draw_op;

typedef struct {
    ns_rect rect;
    uint32_t first, count, output, pad;
} ns_glyph_job;
_Static_assert(sizeof(ns_glyph_job) == 32 && offsetof(ns_glyph_job, first) == 16,
               "glyph shader job layout");

typedef struct {
    uint32_t quad_count, op_count, depth, job_count, prepared_count;
    ns_rect scissors[NS_MAX_SCISSORS];
    ns_draw_op ops[NS_MAX_QUADS];
    ns_vertex vertices[NS_MAX_QUADS][4];
    ns_glyph_job jobs[NS_MAX_QUADS];
} ns_batch;

void ns_batch_reset(ns_batch *batch);
bool ns_batch_emit(ns_batch *batch, const ns_rect *r, const ns_color *color, uint32_t pipeline);
bool ns_batch_emit_image(ns_batch *batch, const ns_rect *r, const ns_color *color,
                         const ns_image *image, uint64_t version);
/* from/to are quad counts at the start/end of the ignored region. */
uint64_t ns_batch_fingerprint(const ns_batch *batch, uint32_t from, uint32_t to);
#endif

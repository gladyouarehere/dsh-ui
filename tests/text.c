#include "internal.h"
#include <math.h>
#include <stdlib.h>

#define CHECK(e) do { if (!(e)) { result = __LINE__; goto done; } } while (0)
#define RUN(s, em) ns_text_run(&app, 24, 36, (const uint8_t *)(s), sizeof(s) - 1, em, &ink)
#define WIDTH(s, em, out) ns_text_measure(&app, (const uint8_t *)(s), sizeof(s) - 1, em, out)

int test_text(void)
{
    ns_app app = { .batch = malloc(sizeof(ns_batch)), .in_frame = true };
    int result = 0;
    const ns_color ink = {120, 180, 220, 255};
    CHECK(app.batch);
    CHECK(!ns_font_create(ns_font_data, 15));
    app.font = ns_font_create(ns_font_data, ns_font_size);
    CHECK(app.font);
    uint32_t curve_count;
    const ns_curve *curves_table = ns_font_curves(app.font, &curve_count);
    const ns_glyph *hole = ns_font_glyph(app.font, 'O');
    CHECK(curves_table && hole->count > 4 && hole->first + hole->count <= curve_count);
    unsigned contours = 0;
    const float *start = curves_table[hole->first].p0;
    for (uint32_t i = hole->first; i < hole->first + hole->count; ++i) {
        const ns_curve *curve = &curves_table[i];
        CHECK(curve->degree == 1 || curve->degree == 2);
        const float *end = curve->degree == 1 ? curve->p1 : curve->p2;
        if (end[0] == start[0] && end[1] == start[1]) {
            ++contours;
            if (i + 1 < hole->first + hole->count) start = curves_table[i + 1].p0;
        }
    }
    CHECK(contours == 2);
    ns_batch_reset(app.batch);
    float normal, zoomed, spaces, measured;
    CHECK(WIDTH("A\tBé", 16, &normal) == NS_OK);
    CHECK(WIDTH("A   Bé", 16, &spaces) == NS_OK && SDL_fabsf(normal - spaces) < 0.001f);
    CHECK(WIDTH("A\tBé", 44, &zoomed) == NS_OK && SDL_fabsf(zoomed - normal * 2.75f) < 0.001f);
    CHECK(WIDTH("W", 16, &measured) == NS_OK && SDL_fabsf(measured - 9.6f) < 0.001f);
    CHECK(WIDTH("\xf0\x9f\x99\x82", 16, &measured) == NS_OK && measured > 0);
    CHECK(WIDTH("x\xf0\x9f", 16, &measured) == NS_ERROR);
    CHECK(WIDTH("\xed\xa0\x80", 16, &measured) == NS_ERROR);
    CHECK(WIDTH("\xf0\x80\x80\x80", 16, &measured) == NS_ERROR);

    const ns_glyph *wave = ns_font_glyph(app.font, 0x1f44b);
    CHECK(wave != ns_font_glyph(app.font, 0x10ffff) && wave->count > 4);
    CHECK(wave->first + wave->count <= curve_count);
    CHECK(wave->advance == ns_font_glyph(app.font, ' ')->advance);
    CHECK(wave->x0 >= 0 && wave->x1 <= wave->advance);
    CHECK(ns_font_glyph(app.font, 0x2011) == ns_font_glyph(app.font, 0x2010));
    CHECK(RUN("A\xf0\x9f\x91\x8b" "B", 16) == NS_OK && app.batch->job_count == 3);
    CHECK(app.batch->jobs[1].first == wave->first);
    ns_batch_reset(app.batch);

    CHECK(RUN("A\tBé", 16) == NS_OK && app.batch->job_count == 3);
    const float ax = app.batch->jobs[0].rect.x, ay = app.batch->jobs[0].rect.y;
    CHECK(ax >= 24 && ay < 36 && app.batch->jobs[1].rect.x > ax + 36);
    CHECK(app.batch->jobs[1].output == app.batch->jobs[0].count);
    const uint32_t curves = app.batch->prepared_count;
    CHECK(RUN("AB\xff", 16) == NS_ERROR);
    CHECK(app.batch->job_count == 3 && app.batch->quad_count == 3 && app.batch->prepared_count == curves);
    CHECK(app.batch->op_count == 1 && app.batch->ops[0].count == 3);
    const uint64_t clean = ns_batch_fingerprint(app.batch, 0, 0);
    ns_batch_reset(app.batch);
    CHECK(RUN("notice", 44) == NS_OK && RUN("A\tBé", 16) == NS_OK);
    CHECK(ns_batch_fingerprint(app.batch, 0, 6) == clean);
    CHECK(ns_batch_fingerprint(app.batch, 0, 0) != clean);
    ns_batch_reset(app.batch);
    CHECK(RUN("A\tBÊ", 16) == NS_OK && ns_batch_fingerprint(app.batch, 0, 0) != clean);
    ns_batch_reset(app.batch);
    CHECK(RUN("A", 44) == NS_OK);
    CHECK(SDL_fabsf((app.batch->jobs[0].rect.x - 24) - (ax - 24) * 2.75f) < 0.001f);
    CHECK(SDL_fabsf((36 - app.batch->jobs[0].rect.y) - (36 - ay) * 2.75f) < 0.001f);
    app.batch->prepared_count = NS_MAX_PREPARED;
    CHECK(RUN("AB", 16) == NS_ERROR && app.batch->job_count == 1 && app.batch->quad_count == 1);
    CHECK(ns_text_set_sharpen(&app, 0.5f) == NS_ERROR);
    ns_batch_reset(app.batch);
    const ns_rect disc = {50, 60, 80, 80};
    CHECK(ns_glyph_rect(&app, 'O', &disc, &ink) == NS_OK);
    CHECK(app.batch->job_count == 1 && app.batch->quad_count == 1 &&
          app.batch->prepared_count == hole->count);
    CHECK(app.batch->jobs[0].rect.x == disc.x && app.batch->jobs[0].rect.w == disc.w);
    const uint64_t disc_key = ns_batch_fingerprint(app.batch, 0, 0);
    const ns_rect disc2 = {50, 60, 81, 80};
    CHECK(ns_glyph_rect(&app, 'O', &disc2, &ink) == NS_OK &&
          ns_batch_fingerprint(app.batch, 0, 0) != disc_key);
    ns_batch_reset(app.batch);
    CHECK(ns_glyph_rect(&app, ' ', &disc, &ink) == NS_OK &&
          app.batch->quad_count == 0 && app.batch->job_count == 0);
    CHECK(ns_glyph_rect(&app, 'O', &(ns_rect){NAN, 0, 1, 1}, &ink) == NS_ERROR);
    app.batch->prepared_count = NS_MAX_PREPARED;
    CHECK(ns_glyph_rect(&app, 'O', &disc, &ink) == NS_ERROR &&
          app.batch->job_count == 0 && app.batch->quad_count == 0);
    app.in_frame = false;
    CHECK(ns_glyph_rect(&app, 'O', &disc, &ink) == NS_ERROR);

done:
    ns_font_destroy(app.font);
    free(app.batch);
    return result;
}

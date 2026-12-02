#include "internal.h"
#include <math.h>
#include <stdlib.h>

bool ns_test_counting;
#define counting ns_test_counting
unsigned ns_test_allocations;
#define allocations ns_test_allocations

#define COUNT(fn, args, pass) \
    void *__real_##fn args; \
    void *__wrap_##fn args { if (counting) ++allocations; return __real_##fn pass; }
COUNT(malloc, (size_t n), (n))
COUNT(calloc, (size_t n, size_t size), (n, size))
COUNT(realloc, (void *p, size_t n), (p, n))
COUNT(SDL_malloc, (size_t n), (n))
COUNT(SDL_calloc, (size_t n, size_t size), (n, size))
COUNT(SDL_realloc, (void *p, size_t n), (p, n))

#define CHECK(expr) do { if (!(expr)) { result = __LINE__; goto done; } } while (0)

int test_batch(void)
{
    ns_app app = { .batch = malloc(sizeof(ns_batch)) };
    if (!app.batch) return __LINE__;
    const ns_rect a = {10, 20, 30, 40}, b = {80, 20, 30, 40};
    const ns_rect clip = {1, 2, 100, 200}, overlay = {5, 20, 200, 200};
    const ns_color red = {255, 0, 0, 255}, green = {0, 255, 0, 255};
    ns_batch *batch = app.batch;
    int result = 0;

    CHECK(ns_quad(&app, &a, &red) == NS_ERROR);
    app.in_frame = true;
    ns_batch_reset(batch);
    CHECK(ns_scissor_pop(&app) == NS_ERROR);
    CHECK(ns_quad(&app, &(ns_rect){NAN, 0, 1, 1}, &red) == NS_ERROR);
    for (unsigned i = 0; i < NS_MAX_SCISSORS; ++i) CHECK(ns_scissor_push(&app, &clip) == NS_OK);
    CHECK(ns_scissor_push(&app, &clip) == NS_ERROR);
    ns_batch_reset(batch);

    CHECK(ns_scissor_push(&app, &clip) == NS_OK);
    CHECK(ns_quad(&app, &a, &red) == NS_OK);
    CHECK(ns_quad(&app, &b, &green) == NS_OK);
    CHECK(batch->op_count == 1 && batch->ops[0].count == 2);
    uint64_t clean = ns_batch_fingerprint(batch, 0, 0);

    ns_batch_reset(batch);
    CHECK(ns_scissor_push(&app, &clip) == NS_OK);
    CHECK(ns_quad(&app, &a, &red) == NS_OK);
    CHECK(ns_stats_overlay_begin(&app) == NS_OK);
    CHECK(ns_scissor_push(&app, &overlay) == NS_OK);
    CHECK(ns_quad(&app, &a, &green) == NS_OK);
    CHECK(ns_quad(&app, &b, &red) == NS_OK);
    CHECK(ns_scissor_pop(&app) == NS_OK);
    CHECK(ns_stats_overlay_end(&app) == NS_OK);
    CHECK(ns_quad(&app, &b, &green) == NS_OK);
    CHECK(batch->op_count == 3 && batch->ops[1].first == 1 && batch->ops[1].count == 2 &&
          batch->ops[1].clip.w == overlay.w && batch->ops[2].clip.w == clip.w);
    CHECK(ns_batch_fingerprint(batch, 1, 3) == clean);
    CHECK(ns_batch_fingerprint(batch, 0, 0) != clean);
    /* Even a changing overlay can park the frame; normal draws after it are
       still included in the key. No GPU exists on this headless path. */
    app.last_draw_valid = true;
    app.last_fingerprint = clean;
    uint64_t submitted = 1;
    CHECK(ns_frame_end(&app, &submitted) == NS_OK && submitted == 0);
    ns_stats stats;
    CHECK(ns_app_stats(&app, &stats) == NS_OK && stats.idle_frames == 1 &&
          stats.draws_skipped == 1 && stats.presented_frames == 0 &&
          stats.frame_p50_ns == 0 && stats.input_submit_p99_ns == 0);
    app.in_frame = true;
    CHECK(ns_quad(&app, &b, &red) == NS_OK);
    CHECK(ns_batch_fingerprint(batch, app.overlay_from, app.overlay_to) != clean);

    ns_batch_reset(batch);
    CHECK(ns_quad(&app, &a, &red) == NS_OK && ns_quad(&app, &b, &green) == NS_OK);
    CHECK(ns_batch_fingerprint(batch, 0, 0) != clean);

    /* Thick segments: rotated corners, coalescing, degeneracy and rejection. */
    ns_batch_reset(batch);
    CHECK(ns_segment(&app, NAN, 0, 1, 1, 2, &red) == NS_ERROR);
    CHECK(ns_segment(&app, 0, 0, 0, 0, 2, &red) == NS_OK && batch->quad_count == 0);
    CHECK(ns_segment(&app, 0, 0, 10, 0, 0, &red) == NS_OK && batch->quad_count == 0);
    CHECK(ns_segment(&app, 0, 0, 10, 0, 2, &red) == NS_OK);
    CHECK(batch->quad_count == 1 && batch->op_count == 1 && batch->ops[0].count == 1);
    CHECK(batch->vertices[0][0].x == 0 && batch->vertices[0][0].y == 1 &&
          batch->vertices[0][2].x == 10 && batch->vertices[0][2].y == -1);
    CHECK(ns_segment(&app, 0, 0, 0, 10, 4, &green) == NS_OK);
    CHECK(batch->quad_count == 2 && batch->op_count == 1 &&
          batch->vertices[1][1].x == -2 && batch->vertices[1][1].y == 10);
    const uint64_t with_segments = ns_batch_fingerprint(batch, 0, 0);
    CHECK(ns_segment(&app, 0, 0, 0, 10, 5, &green) == NS_OK &&
          ns_batch_fingerprint(batch, 0, 0) != with_segments);

    allocations = 0;
    counting = true;
    for (unsigned frame = 0; frame < 3; ++frame) {
        ns_batch_reset(batch);
        for (unsigned i = 0; i < NS_MAX_QUADS; ++i) {
            CHECK(ns_scissor_push(&app, i % 2 ? &clip : &overlay) == NS_OK);
            CHECK(ns_quad(&app, &a, &red) == NS_OK);
            CHECK(ns_scissor_pop(&app) == NS_OK);
        }
        CHECK(batch->op_count == NS_MAX_QUADS && ns_batch_fingerprint(batch, 0, 0) != clean);
    }
    ns_batch_reset(batch);
    const ns_pane panes[] = {{1, {20, 20, 100, 100}}, {2, {150, 20, 100, 100}}};
    app.width = 600;
    app.height = 400;
    for (unsigned i = 0; i < 240; ++i) {
        ns_event motion = {.type = NS_MOTION, .x = i % 2 ? 200 : 50, .y = 50};
        ns_route route;
        CHECK(ns_focus_route(&app, &motion, panes, 2, NULL, &route) == NS_OK);
        CHECK(route.target == NS_ROUTE_PANE && route.pane == (i % 2 ? 2u : 1u));
        CHECK(ns_focus_draw(&app, panes, 2, 2, 2) == NS_OK && batch->quad_count == 4);
        CHECK(batch->vertices[0][0].x == (i % 2 ? 291 : 31) && batch->vertices[0][0].y == 31);
        ns_batch_reset(batch);
    }
    for (unsigned i = 0; i < NS_MAX_QUADS; ++i) CHECK(ns_quad(&app, &a, &red) == NS_OK);
    counting = false;
    CHECK(!allocations);
    CHECK(ns_quad(&app, &a, &red) == NS_ERROR && batch->quad_count == NS_MAX_QUADS);

    /* ABI 7: ns_frame_abort recovers from open stats overlay + scissors + double image destroy. */
    ns_batch_reset(batch);
    app.in_frame = true;
    app.overlay = NS_OVERLAY_NONE;
    CHECK(ns_scissor_push(&app, &clip) == NS_OK);
    CHECK(ns_stats_overlay_begin(&app) == NS_OK);
    ns_image *stub = SDL_calloc(1, sizeof *stub);
    CHECK(stub != NULL);
    stub->app = &app;
    stub->next = app.images;
    app.images = stub;
    ns_image_destroy(&app, stub);
    ns_image_destroy(&app, stub); /* idempotent inside frame: no cycle or double-free */
    ns_frame_abort(&app);
    CHECK(!app.in_frame && app.overlay == NS_OVERLAY_NONE && batch->depth == 0 && !app.images && !app.pending_images);
    ns_frame_abort(&app); /* no-op outside a frame */

    /* Live theme override + reset. */
    ns_color orig, custom = {1, 2, 3, 255}, readback;
    CHECK(ns_theme_color(NS_THEME_ACCENT, &orig) == NS_OK);
    CHECK(ns_theme_set_color(NS_THEME_ACCENT, &custom) == NS_OK);
    CHECK(ns_theme_color(NS_THEME_ACCENT, &readback) == NS_OK &&
          readback.r == 1 && readback.g == 2 && readback.b == 3);
    ns_theme_reset();
    CHECK(ns_theme_color(NS_THEME_ACCENT, &readback) == NS_OK &&
          readback.r == orig.r && readback.g == orig.g && readback.b == orig.b);

done:
    counting = false;
    free(batch);
    return result;
}

#ifndef NS_TEST_CHECK_H
#define NS_TEST_CHECK_H
#include "internal.h"
#include <stdlib.h>
#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)
/* Allocation counters from tests/batch.c's wrappers. */
extern bool ns_test_counting;
extern unsigned ns_test_allocations;
/* A headless app with a batch and the embedded font; no window or GPU. */
static inline ns_app *ns_test_app(void)
{
    static ns_app app;
    if (!app.batch) {
        app.batch = malloc(sizeof *app.batch);
        app.font = ns_font_create(ns_font_data, ns_font_size);
        app.width = 2560; app.height = 1600;
    }
    app.in_frame = true;
    ns_batch_reset(app.batch);
    return &app;
}
/* Event literals (pointers to compound literals, valid in the enclosing block). */
#define EV(t, X, Y) (&(ns_event){.type = (t), .x = (X), .y = (Y), .clicks = 1, \
    .button = ((t) == NS_BUTTON_DOWN || (t) == NS_BUTTON_UP) ? 1u : 0u})
#define EV2(t, X, Y) (&(ns_event){.type = (t), .x = (X), .y = (Y), .clicks = 2, .button = 1, .action = NS_ACTION_DOUBLE_CLICK})
#define EVB(t, X, Y, B) (&(ns_event){.type = (t), .x = (X), .y = (Y), .clicks = 1, .button = (B)})
#define KEY(k, m, a) (&(ns_event){.type = NS_KEY_DOWN, .key = (k), .mod = (m), .action = (a)})
#define ACT(a) KEY(0, 0, a)
#define TXT(s) (&(ns_event){.type = NS_TEXT, .text = {(const uint8_t *)(s), sizeof(s) - 1}})
#define WHEEL(X, Y, d) (&(ns_event){.type = NS_WHEEL, .x = (X), .y = (Y), .dy = (d)})
#endif

#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}

int test_notify(void)
{
    ns_app *app = ns_test_app();
    ns_toast t;
    const ns_rect area = {0, 30, 1000, 600};
    CHECK(ns_toast_show(&t, NS_TOAST_ERROR, (const uint8_t *)"main decompiled", 15, 1000) == NS_OK && t.visible);
    ns_rect r;
    CHECK(ns_toast_rect(app, &t, &area, 16, &r) == NS_OK);
    /* Top right under the given top edge. */
    CHECK(r.x + r.w <= 1000 - 3.9f && r.y == 34 && r.w >= 120);
    /* Truncation keeps whole UTF-8 characters. */
    static uint8_t big[NS_TOAST_CAPACITY + 8];
    memset(big, 'a', sizeof big);
    big[NS_TOAST_CAPACITY - 1] = 0xc3; big[NS_TOAST_CAPACITY] = 0xa9;
    ns_toast u;
    CHECK(ns_toast_show(&u, 0, big, sizeof big, 0) == NS_OK && u.len == NS_TOAST_CAPACITY - 1);
    /* Click (no drag) copies the whole message; without a clipboard it is not "copied". */
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_DOWN, r.x + 30, r.y + 5)) == NS_TOAST_CONSUMED && t.dragging);
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_UP, r.x + 30, r.y + 5)) == NS_TOAST_CONSUMED && !t.copied);
    /* Drag selects a byte range in text coordinates. */
    float tx = r.x + 7 + 2.5f + 4, cw = 16 * 0.6f;
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_DOWN, tx + 0.1f, r.y + 5)));
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_MOTION, tx + 4 * cw + 0.1f, r.y + 5)) && t.sel_start == 0 && t.sel_end == 4);
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_UP, tx + 4 * cw + 0.1f, r.y + 5)) == NS_TOAST_CONSUMED && t.sel_end == 4);
    /* Clicks outside are not consumed. */
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_DOWN, 5, 500)) == NS_TOAST_NONE);
    /* Expires after 3 s. */
    CHECK(ns_toast_draw(app, &t, &area, 16, 2, 1000 + NS_TOAST_NS - 1) == NS_OK && t.visible);
    /* Dragging past expiry stays opaque and never underflows NS_TOAST_NS - age. */
    t.dragging = 1;
    CHECK(ns_toast_draw(app, &t, &area, 16, 2, 1000 + NS_TOAST_NS + 500000000ULL) == NS_OK && t.visible);
    t.dragging = 0;
    CHECK(ns_toast_draw(app, &t, &area, 16, 2, 1000 + NS_TOAST_NS) == NS_OK && !t.visible);
    CHECK(ns_toast_event(app, &t, &area, 16, EV(NS_BUTTON_DOWN, r.x + 30, r.y + 5)) == NS_TOAST_NONE);

    /* ProgressCard: the bar eases to its target; status bar hides a centre that does not fit. */
    ns_progress c;
    ns_progress_init(&c);
    const ns_string title = S("Installing Zig language support"), detail = S("compile  step 3 of 4");
    uint64_t now = 1;
    for (int i = 0; i < 60; ++i) {
        app = ns_test_app();
        CHECK(ns_progress_draw(app, &c, &area, &title, &detail, 0.75f, 16, 2, now += 8333333) == NS_OK);
    }
    CHECK(c.bar.value > 0.7f && c.bar.value <= 0.75f);
    const ns_string left = S("1 2 3"), mid = S("main.c"), right = S("12:34");
    app = ns_test_app();
    CHECK(ns_statusbar_draw(app, &(ns_rect){0, 576, 1000, ns_statusbar_height(16)}, &left, &mid, &right, 16, 2) == NS_OK);
    uint32_t wide = app->batch->quad_count;
    app = ns_test_app();
    CHECK(ns_statusbar_draw(app, &(ns_rect){0, 576, 140, ns_statusbar_height(16)}, &left, &mid, &right, 16, 2) == NS_OK);
    CHECK(app->batch->quad_count < wide);

    ns_toast_show(&t, 0, (const uint8_t *)"saved", 5, 0);
    app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_toast_draw(app, &t, &area, 16, 2, 10) == NS_OK);
    CHECK(ns_progress_draw(app, &c, &area, &title, &detail, -1, 16, 2, now) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    return 0;
}

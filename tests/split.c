#include "check.h"
#include <string.h>

int test_split(void)
{
    /* Zig split.zig oracle cases. */
    ns_split s;
    ns_split_parts p;
    ns_rect b = {100, 0, 1000, 500};
    ns_split_init(&s, NS_SPLIT_COLUMNS, 0.3f);
    s.auto_min = 320; s.auto_max = 520;
    ns_split_layout(&s, &b, &p);
    CHECK(p.first.w == 320 && p.second.w == 680 && p.divider.x == 420);
    s.min_second = 900;
    ns_split_layout(&s, &b, &p);
    CHECK(p.first.w == 100 && p.second.w == 900);

    ns_split_init(&s, NS_SPLIT_ROWS, 0.5f);
    s.gap = 16; s.min_second = 100;
    ns_split_layout(&s, &(ns_rect){0, 0, 300, 516}, &p);
    CHECK(p.first.h == 250 && p.second.y == 266 && p.second.h == 250 && p.divider.y == 258);

    b = (ns_rect){0, 0, 800, 600};
    ns_split_init(&s, NS_SPLIT_COLUMNS, 0.4f);
    s.sized = NS_SPLIT_SIZED_SECOND; s.min_first = 200; s.min_second = 240; s.gap = 20;
    s.hit_first = s.hit_second = 10;
    ns_event e = *EV(NS_BUTTON_DOWN, 800 - 312 - 10, 300);
    CHECK(ns_split_event(&s, &b, &(ns_event){.type = NS_BUTTON_DOWN, .x = 0, .y = 300, .button = 1}) == NS_SPLIT_NONE);
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_STARTED && s.manual == 312 && s.dragging);
    e.type = NS_MOTION; e.x = 800 - 240 - 10;
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_RESIZED && s.manual == 240);
    e.x = 0;
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_RESIZED && s.manual == 580);
    e.x = 800;
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_RESIZED && s.manual == 240);
    e.type = NS_BUTTON_UP;
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_ENDED && !s.dragging);
    /* Clamping on window shrink keeps both minimums, then never goes negative. */
    s.manual = 500;
    ns_split_layout(&s, &(ns_rect){0, 0, 600, 600}, &p);
    CHECK(p.first.w == 200 && p.second.w == 380);
    ns_split_init(&s, NS_SPLIT_COLUMNS, 0.5f);
    s.min_first = s.min_second = 300; s.gap = 20;
    ns_split_layout(&s, &(ns_rect){0, 0, 100, 50}, &p);
    CHECK(p.first.w >= 0 && p.second.w >= 0 && p.first.w + p.second.w == 80);
    /* Non-resizable: lays out, no handle. */
    ns_split_init(&s, NS_SPLIT_COLUMNS, 0.25f);
    s.resizable = 0;
    ns_split_layout(&s, &(ns_rect){0, 0, 400, 300}, &p);
    CHECK(p.first.w == 100);
    CHECK(ns_split_event(&s, &(ns_rect){0, 0, 400, 300}, EV(NS_BUTTON_DOWN, 100, 150)) == NS_SPLIT_NONE);

    /* Hover brightens without consuming; per-side hit widths; focus loss ends a drag. */
    ns_split_init(&s, NS_SPLIT_COLUMNS, 0.25f);
    s.hit_first = NS_SPLIT_HIT_LIST;
    b = (ns_rect){0, 0, 400, 300};
    CHECK(ns_split_event(&s, &b, EV(NS_MOTION, 100 - NS_SPLIT_HIT_LIST + 1, 10)) == NS_SPLIT_NONE && s.hovered);
    CHECK(ns_split_event(&s, &b, EV(NS_MOTION, 100 + NS_SPLIT_HIT_CONTENT + 1, 10)) == NS_SPLIT_NONE && !s.hovered);
    CHECK(ns_split_event(&s, &b, EV(NS_BUTTON_DOWN, 102, 10)) == NS_SPLIT_STARTED);
    CHECK(ns_split_event(&s, &b, &(ns_event){.type = NS_FOCUS_LOST}) == NS_SPLIT_ENDED && !s.dragging);
    /* A double-click on the divider does not reset the share (decision). */
    e = *EV(NS_BUTTON_DOWN, 100, 10);
    e.clicks = 2;
    float kept = s.manual;
    CHECK(ns_split_event(&s, &b, &e) == NS_SPLIT_STARTED && s.manual == kept);

    /* Drawing allocates nothing and emits rail + grip. */
    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    for (int i = 0; i < 100; ++i) {
        ns_batch_reset(app->batch);
        CHECK(ns_split_draw(app, &s, &b, 2) == NS_OK);
    }
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0 && app->batch->quad_count >= 2);
    return 0;
}

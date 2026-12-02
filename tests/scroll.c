#include "check.h"

int test_scroll(void)
{
    ns_scroll s;
    ns_rect r = {0, 0, 100, 155};
    ns_scroll_init(&s);
    ns_scroll_set_extent(&s, 3000, 155);
    /* Zig oracle: fractional accumulation, end clamp, reclamp, reveal. */
    CHECK(ns_scroll_event(&s, &r, WHEEL(10, 10, -0.125f), 30) == NS_SCROLL_MOVED && s.spring.target == 11.25f);
    CHECK(ns_scroll_event(&s, &r, WHEEL(10, 10, -1000), 30) && s.spring.target == 2845);
    uint64_t t = 1;
    for (int i = 0; i < 200; ++i) ns_scroll_step(&s, t += 8333333);
    CHECK(!ns_scroll_step(&s, t += 8333333) && ns_scroll_offset(&s) == 2845);
    ns_scroll_set_extent(&s, 60, 155);
    CHECK(ns_scroll_offset(&s) == 0 && s.spring.target == 0);
    ns_scroll_set_extent(&s, 3000, 155);
    ns_scroll_reveal(&s, 99 * 30, 30, 0);
    CHECK(s.spring.target == 2845);
    /* Margin of one row; minimum movement; already visible does nothing. */
    ns_scroll_snap(&s, 300);
    CHECK(ns_scroll_offset(&s) == 300 && ns_spring_at_rest(&s.spring));
    ns_scroll_reveal(&s, 330, 30, 30);
    CHECK(s.spring.target == 300);
    ns_scroll_reveal(&s, 300, 30, 30);
    CHECK(s.spring.target == 270);
    ns_scroll_reveal(&s, 500, 30, 30);
    CHECK(s.spring.target == 560 - 155);
    /* Wheel outside the rect or with Ctrl (zoom) is not consumed. */
    CHECK(!ns_scroll_event(&s, &r, WHEEL(200, 10, -1), 30));
    ns_event z = *WHEEL(10, 10, -1);
    z.action = NS_ACTION_ZOOM_WHEEL;
    CHECK(!ns_scroll_event(&s, &r, &z, 30));
    /* A notch moves slower in its first frame than fractional input. */
    ns_scroll a, b;
    ns_scroll_init(&a); ns_scroll_init(&b);
    ns_scroll_set_extent(&a, 3000, 100); ns_scroll_set_extent(&b, 3000, 100);
    ns_scroll_event(&a, &r, WHEEL(1, 1, -1), 30);
    ns_scroll_event(&b, &r, WHEEL(1, 1, -1.0f / 3), 90);
    ns_scroll_step(&a, 1); ns_scroll_step(&b, 1);
    ns_scroll_step(&a, 1 + 16666667); ns_scroll_step(&b, 1 + 16666667);
    CHECK(a.spring.value > 0 && a.spring.value < 20 && b.spring.value > a.spring.value);
    /* Never scrolls past either end, horizontal axis uses dx. */
    ns_scroll h;
    ns_scroll_init(&h);
    h.horizontal = 1;
    ns_scroll_set_extent(&h, 50, 100);
    CHECK(ns_scroll_event(&h, &r, &(ns_event){.type = NS_WHEEL, .x = 1, .y = 1, .dx = -5}, 10) && h.spring.target == 0);
    return 0;
}

#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}
#define L(x) (const uint8_t *)(x), sizeof(x) - 1

int test_tabs(void)
{
    const ns_tab tabs[] = {{S("main.c"), 0}, {S("a-very-long-file-name-that-clips.c"), NS_TAB_MODIFIED}, {S("x.h"), NS_TAB_CLOSABLE}};
    const ns_rect row = {0, 0, 600, 24};
    ns_tabstrip s;
    ns_tabstrip_init(&s);
    size_t i = 99;
    float w0 = 6 * 16 * 0.62f + 10, w1 = 110;
#define TE(e) ns_tabstrip_event(&s, tabs, 3, &row, 16, (e), &i)
    /* Gaps, the top padding and 3 px below the row still select. */
    CHECK(TE(EV(NS_BUTTON_DOWN, 1, 12)) == NS_TABS_SELECTED && i == 0);
    CHECK(TE(EV(NS_BUTTON_DOWN, 4 + w0 + 1.5f, 1)) == NS_TABS_SELECTED && i == 0);
    CHECK(TE(EV(NS_BUTTON_DOWN, 4 + w0 + 2.5f, 26)) == NS_TABS_SELECTED && i == 1);
    CHECK(TE(EV(NS_BUTTON_DOWN, 30, 28)) == NS_TABS_NONE);
    /* Middle click closes only closable tabs; the × requests close. */
    float x2 = 4 + w0 + 4 + w1 + 4;
    CHECK(TE(EVB(NS_BUTTON_DOWN, 20, 10, SDL_BUTTON_MIDDLE)) == NS_TABS_CONSUMED);
    CHECK(TE(EVB(NS_BUTTON_DOWN, x2 + 5, 10, SDL_BUTTON_MIDDLE)) == NS_TABS_CLOSE_REQUESTED && i == 2);
    float w2 = 3 * 16 * 0.62f + 10 + 16 * 0.9f;
    w2 = SDL_max(32.0f, w2);
    CHECK(TE(EV(NS_BUTTON_DOWN, x2 + w2 - 3, 10)) == NS_TABS_CLOSE_REQUESTED && i == 2);
    CHECK(TE(EV(NS_BUTTON_DOWN, x2 + 2, 10)) == NS_TABS_SELECTED && i == 2);
    /* Overflow: tabs that do not fit are not hit. */
    const ns_rect narrow = {0, 0, 120, 24};
    CHECK(ns_tabstrip_event(&s, tabs, 3, &narrow, 16, EV(NS_BUTTON_DOWN, 110, 10), &i) == NS_TABS_NONE);
    CHECK(TE(EV(NS_MOTION, 10, 10)) == NS_TABS_NONE && s.hovered == 0);

    /* TabStack: home is permanent; reopening selects; cycle wraps; close rules. */
    ns_tabstack ts;
    ns_tabstack_init(&ts, NS_TABSTACK_HOME, 1, L("Assembly"));
    uint32_t at = 0;
    uint64_t key = 0;
    CHECK(ts.count == 1 && ns_tabstack_active_key(&ts, &key) && key == 1);
    CHECK(ns_tabstack_open(&ts, 10, L("calls main"), 1, &at) == NS_OK && at == 1 && ts.active == 1);
    CHECK(ns_tabstack_open(&ts, 11, L("trace len"), 1, &at) == NS_OK && at == 2);
    CHECK(ns_tabstack_open(&ts, 12, L("calls parse"), 1, &at) == NS_OK && at == 3);
    CHECK(ns_tabstack_open(&ts, 10, L("dup"), 1, &at) == NS_OK && at == 1 && ts.count == 4 && ts.active == 1);
    ns_tabstack_cycle(&ts, -1);
    ns_tabstack_cycle(&ts, -1);
    CHECK(ts.active == 3);
    ns_tabstack_cycle(&ts, 1);
    CHECK(ts.active == 0);
    CHECK(ns_tabstack_close(&ts, 0) == NS_ERROR && ts.count == 4); /* home never closes */
    ns_tabstack_select(&ts, 1);
    CHECK(ns_tabstack_close(&ts, 1) == NS_OK && ts.active == 1 && ns_tabstack_active_key(&ts, &key) && key == 11);
    CHECK(ns_tabstack_close(&ts, 2) == NS_OK && ts.active == 1); /* inactive close keeps the active tab */
    CHECK(ns_tabstack_close(&ts, 1) == NS_OK && ts.active == 0 && ts.count == 1); /* falls back to home */
    /* Without home: closing the last leaves none. Labels are copied whole. */
    ns_tabstack_init(&ts, 0, 0, NULL, 0);
    CHECK(!ns_tabstack_active_key(&ts, &key));
    ns_tabstack_open(&ts, 5, L("é"), 1, NULL);
    CHECK(ts.tabs[0].label_len == 2);
    CHECK(ns_tabstack_close(&ts, 0) == NS_OK && !ns_tabstack_active_key(&ts, &key));
    for (uint64_t k = 0; k < NS_TABSTACK_MAX; ++k) CHECK(ns_tabstack_open(&ts, k + 100, L("t"), 1, NULL) == NS_OK);
    CHECK(ns_tabstack_open(&ts, 999, L("t"), 1, NULL) == NS_ERROR);
    /* Event: click selects with the key; middle click closes. */
    ns_tabstack_init(&ts, NS_TABSTACK_HOME, 1, L("Asm"));
    ns_tabstack_open(&ts, 7, L("calls"), 1, NULL);
    ns_tabstack_outcome o;
    CHECK(ns_tabstack_event(&ts, &row, 16, EV(NS_BUTTON_DOWN, 5, 10), &o) == NS_TABSTACK_SELECTED && o.key == 1 && o.home_active);
    float home_w = SDL_max(32.0f, 3 * 16 * 0.62f + 10);
    CHECK(ns_tabstack_event(&ts, &row, 16, EVB(NS_BUTTON_DOWN, 4 + home_w + 4 + 5, 10, SDL_BUTTON_MIDDLE), &o) == NS_TABSTACK_CLOSED &&
          o.key == 7 && ts.count == 1 && o.home_active);

    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_tabstrip_draw(app, &s, tabs, 3, 1, &row, 16, 2) == NS_OK);
    CHECK(ns_tabstrip_draw(app, &s, tabs, 3, 1, &narrow, 16, 2) == NS_OK);
    CHECK(ns_tabstack_draw(app, &ts, &row, 16, 2) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    return 0;
}

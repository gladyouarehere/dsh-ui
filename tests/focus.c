#include "internal.h"

#define CHECK(c) do { if (!(c)) return __LINE__; } while (0)

int test_focus(void)
{
    ns_app app = {0};
    ns_pane panes[] = {{1, {0, 0, 100, 100}}, {2, {100, 0, 100, 100}}};
    const ns_rect overlay = {20, 20, 50, 50};
    ns_route r;
    ns_event e = {.type = NS_MOTION, .x = 50, .y = 50};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK);
    CHECK(r.target == NS_ROUTE_PANE && r.pane == 1 && ns_focus_get(&app) == 1);

    /* Reflow under a stationary pointer must not take keyboard ownership. */
    panes[0].id = 2;
    panes[1].id = 1;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && ns_focus_get(&app) == 1);
    panes[0].id = 1;
    panes[1].id = 2;
    CHECK(ns_focus_text(&app, 1) == NS_OK);
    e.x = 150;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1 && ns_focus_get(&app) == 1);
    e.type = NS_WHEEL;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 2 && ns_focus_get(&app) == 1);
    e = (ns_event){.type = NS_TEXT};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1);
    e = (ns_event){.type = NS_COMPOSITION, .text = {(const uint8_t *)"x", 1}};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1);
    e = (ns_event){.type = NS_KEY_DOWN, .action = NS_ACTION_ACCEPT};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1);
    e = (ns_event){.type = NS_MOTION, .x = 153, .y = 50};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && ns_focus_get(&app) == 1);
    e = (ns_event){.type = NS_COMPOSITION};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1);
    e = (ns_event){.type = NS_KEY_DOWN, .action = NS_ACTION_ACCEPT};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1);
    e = (ns_event){.type = NS_MOTION, .x = 151, .y = 50};
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && ns_focus_get(&app) == 2);

    CHECK(ns_focus_set(&app, 1) == NS_OK);
    CHECK(ns_focus_drag(&app, SDL_BUTTON_LEFT) == NS_OK);
    CHECK(ns_focus_set(&app, 2) == NS_OK && ns_focus_get(&app) == 1);
    e.x = 152;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1 && ns_focus_get(&app) == 1);
    e.type = NS_BUTTON_UP;
    e.button = SDL_BUTTON_LEFT;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1 && ns_focus_get(&app) == 2);
    CHECK(ns_focus_drag(&app, SDL_BUTTON_LEFT) == NS_OK);
    e.x = 50;
    e.cancelled = 1;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 2 && ns_focus_get(&app) == 2);

    CHECK(ns_focus_text(&app, 1) == NS_OK);
    e = (ns_event){.type = NS_KEY_DOWN, .action = NS_ACTION_CANCEL};
    CHECK(ns_focus_route(&app, &e, panes, 2, &overlay, &r) == NS_OK && r.target == NS_ROUTE_OVERLAY);
    e = (ns_event){.type = NS_BUTTON_DOWN, .x = 10, .y = 10};
    CHECK(ns_focus_route(&app, &e, panes, 2, &overlay, &r) == NS_OK && r.target == NS_ROUTE_OVERLAY && r.outside);
    e.x = e.y = 30;
    CHECK(ns_focus_route(&app, &e, panes, 2, &overlay, &r) == NS_OK && !r.outside);
    e.type = NS_MOTION;
    e.x = 40;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && ns_focus_get(&app) == 2);
    e.type = NS_BUTTON_DOWN;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.pane == 1 && ns_focus_get(&app) == 1);
    e.type = NS_POINTER_LEFT;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && ns_focus_get(&app) == 1);
    CHECK(ns_focus_set(&app, 0) == NS_OK);
    e.type = NS_KEY_DOWN;
    CHECK(ns_focus_route(&app, &e, panes, 2, NULL, &r) == NS_OK && r.target == NS_ROUTE_APP);
    return 0;
}

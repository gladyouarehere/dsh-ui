#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}
#define T(e) ns_tree_event(NULL, &t, rows, 6, &rect, 16, (e), &o)
#define K(k) KEY(k, 0, 0)

int test_tree(void)
{
    const ns_tree_row rows[] = {
        {10, 0, NS_TREE_GROUP | NS_TREE_EXPANDED, 0, S("src")},
        {11, 1, 0, 0, S("main.c")},
        {12, 1, NS_TREE_GROUP, 0, S("util")},
        {13, 0, NS_TREE_CURRENT, 0, S("README.md")},
        {14, 0, NS_TREE_GROUP | NS_TREE_EXPANDED, 0, S("include")},
        {15, 1, 0, 0, S("ns.h")},
    };
    const ns_rect rect = {0, 0, 300, 400};
    const float row = ns_tree_row_height(16);
    ns_tree t;
    ns_tree_outcome o;
    ns_tree_init(&t, 0);
    CHECK(row == 26);
    /* Down from nothing selects the first row; clamps at the ends. */
    CHECK(T(ACT(NS_ACTION_NEXT)) == NS_TREE_CONSUMED && t.selected == 10);
    CHECK(T(ACT(NS_ACTION_PREVIOUS)) == NS_TREE_CONSUMED && t.selected == 10);
    CHECK(T(ACT(NS_ACTION_LAST)) && t.selected == 15);
    CHECK(T(ACT(NS_ACTION_NEXT)) && t.selected == 15);
    /* Left on a leaf moves to its parent; Left on an expanded group collapses. */
    CHECK(T(K(SDLK_LEFT)) == NS_TREE_CONSUMED && t.selected == 14);
    CHECK(T(K(SDLK_LEFT)) == NS_TREE_TOGGLED && o.id == 14 && o.expand == 0);
    /* Right on an expanded group moves to its first child; on a collapsed group expands. */
    CHECK(T(K(SDLK_RIGHT)) == NS_TREE_CONSUMED && t.selected == 15);
    ns_tree_select(&t, 12);
    CHECK(T(K(SDLK_RIGHT)) == NS_TREE_TOGGLED && o.id == 12 && o.expand == 1);
    /* Enter: group toggles, leaf opens. */
    CHECK(T(ACT(NS_ACTION_ACCEPT)) == NS_TREE_TOGGLED && o.id == 12);
    ns_tree_select(&t, 11);
    CHECK(T(ACT(NS_ACTION_ACCEPT)) == NS_TREE_OPENED && o.id == 11);
    CHECK(T(ACT(NS_ACTION_FIRST)) && t.selected == 10);
    CHECK(T(ACT(NS_ACTION_PAGE_DOWN)) && t.selected == 15);
    /* Clicks: triangle always toggles; group row toggles + selects; double-click opens without a second toggle. */
    CHECK(T(EV(NS_BUTTON_DOWN, 12, 13)) == NS_TREE_TOGGLED && o.id == 10 && t.selected == 10);
    CHECK(T(EV(NS_BUTTON_DOWN, 150, 4 * row + 5)) == NS_TREE_TOGGLED && o.id == 14);
    CHECK(T(EV2(NS_BUTTON_DOWN, 150, 4 * row + 5)) == NS_TREE_OPENED && o.id == 14);
    CHECK(T(EV2(NS_BUTTON_DOWN, 12, 4 * row + 5)) == NS_TREE_TOGGLED); /* triangle wins */
    /* A double press on a different row is a single click there. */
    CHECK(T(EV2(NS_BUTTON_DOWN, 150, 3 * row + 5)) == NS_TREE_ACTIVATED && o.id == 13);
    CHECK(T(EV(NS_BUTTON_DOWN, 150, 1 * row + 5)) == NS_TREE_ACTIVATED && o.id == 11);
    CHECK(T(EV2(NS_BUTTON_DOWN, 150, 1 * row + 5)) == NS_TREE_OPENED && o.id == 11);
    CHECK(T(EVB(NS_BUTTON_DOWN, 150, 5 * row + 5, 3)) == NS_TREE_CONTEXT && o.id == 15 && t.selected == 15);
    CHECK(T(EV(NS_BUTTON_DOWN, 150, 390)) == NS_TREE_NONE); /* footer */
    /* Hover highlights without consuming. */
    CHECK(T(EV(NS_MOTION, 150, 2 * row + 1)) == NS_TREE_NONE && t.has_hover && t.hovered == 12);
    /* Selection identity: follows the id when rows are rebuilt in another order. */
    ns_tree_select(&t, 13);
    const ns_tree_row moved[] = {rows[3], rows[0], rows[1]};
    CHECK(ns_tree_event(NULL, &t, moved, 3, &rect, 16, ACT(NS_ACTION_NEXT), &o) && t.selected == 10);

    /* Type-to-find: selects the next visible match ignoring case; Up/Down between matches;
       Backspace edits; Escape restores. */
    ns_tree_select(&t, 11);
    CHECK(T(TXT("N")) == NS_TREE_CONSUMED && t.selected == 11 && t.find_len == 1);
    CHECK(T(TXT("s")) && t.selected == 15);
    CHECK(T(K(SDLK_BACKSPACE)) && t.find_len == 1);
    CHECK(T(KEY(SDLK_DOWN, 0, NS_ACTION_NEXT)) && t.selected == 11); /* wraps over matches: main.c, include, ns.h... */
    CHECK(T(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_TREE_CONSUMED && t.selected == 11 && !t.find_len);
    CHECK(T(TXT("read")) && t.selected == 13);
    CHECK(T(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) && t.selected == 11);
    CHECK(T(TXT("read")) && T(ACT(NS_ACTION_ACCEPT)) == NS_TREE_OPENED && o.id == 13 && !t.find_len);

    /* Filter field: text goes to the field; empty Escape falls through; navigation still works. */
    ns_tree_init(&t, NS_TREE_FILTER_FIELD);
    CHECK(T(TXT("ma")) == NS_TREE_FILTER_CHANGED && t.filter.len == 2);
    CHECK(T(K(SDLK_LEFT)) == NS_TREE_CONSUMED && t.filter.caret == 1);
    CHECK(T(ACT(NS_ACTION_NEXT)) == NS_TREE_CONSUMED && t.has_selection);
    CHECK(T(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_TREE_FILTER_CHANGED && t.filter.len == 0);
    CHECK(T(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_TREE_NONE);
    CHECK(T(K(SDLK_RIGHT)) != NS_TREE_NONE);

    /* Wheel scrolls (consumed); drawing allocates nothing and only one fill shows. */
    ns_tree_row many[200];
    for (int i = 0; i < 200; ++i) many[i] = (ns_tree_row){(uint64_t)i + 1, 0, 0, 0, S("row")};
    ns_tree_init(&t, 0);
    CHECK(ns_tree_event(NULL, &t, many, 200, &rect, 16, WHEEL(10, 10, -1), &o) == NS_TREE_CONSUMED && t.scroll.spring.target == 3 * row);
    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_tree_draw(app, &t, many, 200, &rect, 16, 2, 1, 1) == NS_OK);
    CHECK(ns_tree_draw(app, &t, rows, 6, &rect, 16, 2, 0, 2) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    return 0;
}

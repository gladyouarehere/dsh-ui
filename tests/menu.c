#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}
#define ME(e) ns_menu_event(app, &m, items, 5, &bounds, 16, (e), &action)

int test_menu(void)
{
    ns_app *app = ns_test_app();
    const ns_menu_item items[] = {
        {S("Open in File Explorer"), {0}, 1, 0}, {S("Open in Terminal"), S("C-t"), 2, 0},
        {{0}, {0}, 0, NS_MENU_SEPARATOR}, {S("Copy Path"), {0}, 3, NS_MENU_DISABLED}, {S("Delete (Trash)"), {0}, 4, 0},
    };
    const ns_rect bounds = {0, 0, 800, 600};
    ns_menu m;
    uint32_t action = 0;
    /* Opens at the pointer, clamped inside the window; nothing preselected. */
    ns_menu_open(&m, 790, 590);
    ns_rect r;
    CHECK(ns_menu_rect(app, &m, items, 5, &bounds, 16, &r) == NS_OK);
    CHECK(r.x + r.w <= 800 && r.y + r.h <= 600 && m.selected == -1);
    ns_menu_open(&m, 100, 100);
    CHECK(ns_menu_rect(app, &m, items, 5, &bounds, 16, &r) == NS_OK && r.x == 100 && r.y == 100);
    /* Enter with nothing selected does nothing; Down selects the first; wrap; skips separator + disabled. */
    CHECK(ME(ACT(NS_ACTION_ACCEPT)) == NS_MENU_CONSUMED && m.open);
    CHECK(ME(ACT(NS_ACTION_NEXT)) == NS_MENU_CONSUMED && m.selected == 0);
    CHECK(ME(ACT(NS_ACTION_PREVIOUS)) && m.selected == 4);
    CHECK(ME(ACT(NS_ACTION_NEXT)) && m.selected == 0);
    CHECK(ME(ACT(NS_ACTION_NEXT)) && ME(ACT(NS_ACTION_NEXT)) && m.selected == 4);
    /* Tab activates like Enter. */
    CHECK(ME(ACT(NS_ACTION_TAB)) == NS_MENU_CHOSEN && action == 4 && !m.open);
    /* Hover selects the enabled row under the pointer; click chooses it. */
    ns_menu_open(&m, 100, 100);
    float row = 16 * 1.6f;
    CHECK(ME(EV(NS_MOTION, 120, 104 + row * 1.5f)) == NS_MENU_CONSUMED && m.selected == 1);
    CHECK(ME(EV(NS_MOTION, 120, 104 + row * 2 + 12)) && m.selected == 1); /* disabled row */
    CHECK(ME(EV(NS_BUTTON_DOWN, 120, 104 + row * 2 + 12)) == NS_MENU_CONSUMED && m.open);
    CHECK(ME(EV(NS_BUTTON_DOWN, 120, 104 + row * 0.5f)) == NS_MENU_CHOSEN && action == 1);
    /* Escape, any other key, typed text and outside clicks close, consumed. Modifiers alone do not. */
    ns_menu_open(&m, 100, 100);
    CHECK(ME(KEY(SDLK_LCTRL, SDL_KMOD_LCTRL, 0)) == NS_MENU_CONSUMED && m.open);
    CHECK(ME(KEY(SDLK_C, SDL_KMOD_LCTRL, 0)) == NS_MENU_CLOSED && !m.open); /* RE Ctrl+C no longer copies */
    ns_menu_open(&m, 100, 100);
    CHECK(ME(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_MENU_CLOSED);
    ns_menu_open(&m, 100, 100);
    CHECK(ME(TXT("x")) == NS_MENU_CLOSED);
    ns_menu_open(&m, 100, 100);
    CHECK(ME(EV(NS_BUTTON_DOWN, 5, 5)) == NS_MENU_CLOSED && !m.open);
    CHECK(ME(EV(NS_BUTTON_DOWN, 5, 5)) == NS_MENU_NONE);
    ns_menu_open(&m, 100, 100);
    CHECK(ME(EV(NS_BUTTON_UP, 120, 110)) == NS_MENU_CONSUMED && m.open);

    /* MenuBar: click opens/closes; hover switches while open; Left/Right move; chosen carries both ids. */
    const ns_menu_item file_items[] = {{S("New"), S("C-n"), 10, 0}, {S("Quit"), {0}, 11, 0}};
    const ns_menu_item view_items[] = {{S("Zoom in"), {0}, 20, 0}};
    const ns_menubar_menu menus[] = {{S("File"), file_items, 2, 1}, {S("View"), view_items, 1, 2}};
    const ns_rect strip = {0, 0, 800, 28};
    ns_menubar bar;
    ns_menubar_init(&bar);
    uint32_t menu_id = 0;
#define MB(e) ns_menubar_event(app, &bar, menus, 2, &strip, &bounds, 16, (e), &menu_id, &action)
    float file_w = 0;
    ns_text_measure(app, (const uint8_t *)"File", 4, 16, &file_w);
    file_w += 20;
    CHECK(MB(EV(NS_MOTION, 300, 300)) == NS_MENU_NONE);
    CHECK(MB(EV(NS_BUTTON_DOWN, 10, 10)) == NS_MENU_CONSUMED && bar.open_index == 0);
    CHECK(MB(EV(NS_MOTION, file_w + 5, 10)) == NS_MENU_CONSUMED && bar.open_index == 1);
    CHECK(MB(KEY(SDLK_RIGHT, 0, 0)) && bar.open_index == 0);
    CHECK(MB(KEY(SDLK_LEFT, 0, 0)) && bar.open_index == 1);
    CHECK(MB(EV(NS_BUTTON_DOWN, file_w + 5, 10)) == NS_MENU_CLOSED && bar.open_index == -1);
    CHECK(MB(EV(NS_BUTTON_DOWN, 10, 10)) && bar.open_index == 0);
    CHECK(MB(ACT(NS_ACTION_NEXT)) && MB(ACT(NS_ACTION_NEXT)) && MB(ACT(NS_ACTION_ACCEPT)) == NS_MENU_CHOSEN &&
          menu_id == 1 && action == 11 && bar.open_index == -1);
    CHECK(MB(EV(NS_BUTTON_DOWN, 10, 10)) && MB(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_MENU_CLOSED && bar.open_index == -1);

    ns_menu_open(&m, 100, 100);
    m.selected = 1;
    bar.open_index = 0;
    ns_menu_open(&bar.menu, 0, 28);
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_menu_draw(app, &m, items, 5, &bounds, 16, 2) == NS_OK);
    CHECK(ns_menubar_draw(app, &bar, menus, 2, &strip, &bounds, 16, 2) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    return 0;
}

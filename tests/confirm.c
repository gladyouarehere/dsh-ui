#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}
#define CE(e) ns_confirm_event(&d, &v, (e), &button)
#define K(k) KEY(k, 0, 0)

int test_confirm(void)
{
    ns_confirm_button yn[] = {{S("Yes"), SDLK_Y, 0}, {S("No"), SDLK_N, NS_CONFIRM_DESTRUCTIVE}, {S("Never"), SDLK_V, 0}};
    ns_confirm_view v = {S("Save Changes ?"), S("main.c has unsaved changes"), yn, 2, {0, 0, 800, 600}, 16};
    ns_confirm d;
    uint32_t button = 99;
    ns_confirm_open(&d, 0);
    /* Movement keys: Left/Right/Up/Down/h/l clamp; Tab/Shift+Tab wrap. */
    CHECK(CE(K(SDLK_RIGHT)) == NS_CONFIRM_CONSUMED && d.selected == 1);
    CHECK(CE(K(SDLK_RIGHT)) && d.selected == 1);
    CHECK(CE(K(SDLK_H)) && d.selected == 0);
    CHECK(CE(K(SDLK_DOWN)) && d.selected == 1 && CE(K(SDLK_UP)) && d.selected == 0);
    CHECK(CE(K(SDLK_L)) && d.selected == 1 && CE(K(SDLK_LEFT)) && d.selected == 0);
    CHECK(CE(KEY(SDLK_TAB, 0, NS_ACTION_TAB)) && d.selected == 1 && CE(KEY(SDLK_TAB, 0, NS_ACTION_TAB)) && d.selected == 0);
    CHECK(CE(KEY(SDLK_TAB, SDL_KMOD_LSHIFT, NS_ACTION_TAB)) && d.selected == 1);
    /* Destructive letter only selects; Enter applies it. */
    ns_confirm_open(&d, 0);
    CHECK(CE(K(SDLK_N)) == NS_CONFIRM_CONSUMED && d.selected == 1 && d.open);
    CHECK(CE(KEY(SDLK_RETURN, 0, NS_ACTION_ACCEPT)) == NS_CONFIRM_CHOSEN && button == 1 && !d.open);
    /* Non-destructive letter applies immediately. */
    ns_confirm_open(&d, 1);
    CHECK(CE(K(SDLK_Y)) == NS_CONFIRM_CHOSEN && button == 0);
    CHECK(CE(K(SDLK_Y)) == NS_CONFIRM_NONE); /* closed */
    /* Escape and an outside click cancel (neither yes nor no). */
    ns_confirm_open(&d, 0);
    CHECK(CE(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_CONFIRM_CANCELLED && !d.open);
    ns_confirm_open(&d, 0);
    CHECK(CE(EV(NS_BUTTON_DOWN, 2, 2)) == NS_CONFIRM_CANCELLED);
    /* Hover selects, click applies; other keys are consumed without effect. */
    v.count = 3;
    ns_confirm_open(&d, 0);
    ns_rect r;
    CHECK(ns_confirm_rect(&v, &r) == NS_OK);
    float by = r.y + 10 + 48 + 4, third = (r.w - 20) / 3;
    CHECK(CE(EV(NS_MOTION, r.x + 5 + 2 * (third + 5) + 4, by)) == NS_CONFIRM_CONSUMED && d.selected == 2);
    CHECK(CE(K(SDLK_F5)) == NS_CONFIRM_CONSUMED && d.open && d.selected == 2);
    CHECK(CE(EV(NS_BUTTON_DOWN, r.x + 5 + third + 5 + 4, by)) == NS_CONFIRM_CHOSEN && button == 1);
    ns_confirm_open(&d, 0);
    CHECK(CE(K(SDLK_V)) == NS_CONFIRM_CHOSEN && button == 2);
    ns_confirm_open(&d, 0);
    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_confirm_draw(app, &d, &v, 2) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0 && app->batch->quad_count > 10);
    return 0;
}

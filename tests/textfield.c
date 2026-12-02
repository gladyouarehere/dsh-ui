#include "check.h"
#include <string.h>

#define IS(f, s) ((f).len == sizeof(s) - 1 && memcmp((f).text, s, (f).len) == 0)
#define K(k) KEY(k, 0, 0)
#define C(k) KEY(k, SDL_KMOD_LCTRL, 0)
#define M(k) KEY(k, SDL_KMOD_LALT, 0)

int test_text_rules(void)
{
    const uint8_t *t = (const uint8_t *)"let count = 1;";
    size_t a, b;
    CHECK(ns_word_at(t, 14, 6, &a, &b) && a == 4 && b == 9);
    CHECK(ns_word_at(t, 14, 0, &a, &b) && a == 0 && b == 3);
    CHECK(!ns_word_at(t, 14, 3, &a, &b) && !ns_word_at(t, 14, 14, &a, &b));
    const uint8_t *l = (const uint8_t *)"len lenx xlen len_ len";
    CHECK(ns_word_find(l, 22, (const uint8_t *)"len", 3, 0) == 0);
    CHECK(ns_word_find(l, 22, (const uint8_t *)"len", 3, 1) == 19);
    CHECK(ns_word_find(l, 22, (const uint8_t *)"zz", 2, 0) == SIZE_MAX);
    CHECK(ns_word_find(l, 22, (const uint8_t *)"len", 3, SIZE_MAX - 1) == SIZE_MAX);
    uint64_t next;
    CHECK(ns_caret_visible(0, &next) && next == NS_CARET_BLINK_NS);
    CHECK(!ns_caret_visible(NS_CARET_BLINK_NS + 1, &next) && next == NS_CARET_BLINK_NS - 1);
    CHECK(ns_caret_visible(NS_CARET_SETTLE_NS, &next) && next == 0);
    CHECK(ns_jump_flash_alpha(0) == 1 && ns_jump_flash_alpha(100000000) == 1);
    float mid = ns_jump_flash_alpha(450000000);
    CHECK(mid > 0 && mid < 1 && ns_jump_flash_alpha(NS_JUMP_FLASH_NS) == 0);
    /* Zoom steps (§0): x1.125 rounded, at least 1 px, clamped 8..96. */
    CHECK(ns_zoom_step(16, 1) == 18 && ns_zoom_step(16, -1) == 14 && ns_zoom_step(8, -1) == 8 && ns_zoom_step(96, 1) == 96);
    CHECK(ns_zoom_step(9, -1) == 8 && ns_zoom_step(8, 1) == 9);
    /* Hover word: lights after 350 ms, follows the pointer not the text. */
    ns_hover_word h;
    ns_hover_word_clear(&h);
    const uint8_t *w;
    size_t wl;
    uint64_t wake;
    ns_hover_word_point(&h, t, 14, 5, 1000);
    CHECK(!ns_hover_word_lit(&h, 1000 + NS_HOVER_DELAY_NS - 1, &w, &wl, &wake) && wake == 1000 + NS_HOVER_DELAY_NS);
    CHECK(ns_hover_word_lit(&h, 1000 + NS_HOVER_DELAY_NS, &w, &wl, &wake) && wl == 5 && memcmp(w, "count", 5) == 0 && !wake);
    ns_hover_word_point(&h, t, 14, 7, 2000000000); /* same word */
    CHECK(ns_hover_word_lit(&h, 2000000001, &w, &wl, NULL) && wl == 5);
    ns_hover_word_point(&h, t, 14, 3, 2100000000); /* whitespace: keep */
    CHECK(ns_hover_word_lit(&h, 2100000001, &w, &wl, NULL) && wl == 5);
    /* After a scroll the same position holds other text: the pointer did not move, keep. */
    ns_hover_word_point(&h, t, 14, 1, 2200000000); /* moved onto "let": replace, restart */
    CHECK(!ns_hover_word_lit(&h, 2200000001, &w, &wl, NULL));
    CHECK(ns_hover_word_lit(&h, 2200000000 + NS_HOVER_DELAY_NS, &w, &wl, NULL) && wl == 3);
    ns_hover_word_clear(&h);
    CHECK(!ns_hover_word_lit(&h, UINT64_MAX / 2, &w, &wl, NULL));
    return 0;
}

int test_textfield(void)
{
    ns_textfield f;
    ns_textfield_init(&f, 0);
    CHECK(ns_textfield_event(NULL, &f, TXT("héllo world"), NULL, 0) == NS_TEXTFIELD_EDITED && IS(f, "héllo world"));
    /* Readline: C-a, C-f over a multi-byte char, C-d, C-e, C-b. */
    ns_textfield_event(NULL, &f, C(SDLK_A), NULL, 0);
    CHECK(f.caret == 0);
    ns_textfield_event(NULL, &f, C(SDLK_F), NULL, 0);
    ns_textfield_event(NULL, &f, C(SDLK_F), NULL, 0);
    CHECK(f.caret == 3);
    CHECK(ns_textfield_event(NULL, &f, K(SDLK_BACKSPACE), NULL, 0) == NS_TEXTFIELD_EDITED && IS(f, "hllo world"));
    ns_textfield_event(NULL, &f, C(SDLK_D), NULL, 0);
    CHECK(IS(f, "hlo world") && f.caret == 1);
    ns_textfield_event(NULL, &f, C(SDLK_E), NULL, 0);
    CHECK(f.caret == f.len);
    ns_textfield_event(NULL, &f, C(SDLK_B), NULL, 0);
    CHECK(f.caret == f.len - 1);
    /* Meta word motion and deletion. */
    ns_textfield_event(NULL, &f, M(SDLK_B), NULL, 0);
    CHECK(f.caret == 4);
    ns_textfield_event(NULL, &f, M(SDLK_D), NULL, 0);
    CHECK(IS(f, "hlo "));
    ns_textfield_event(NULL, &f, M(SDLK_BACKSPACE), NULL, 0);
    CHECK(IS(f, ""));
    ns_textfield_event(NULL, &f, TXT("abc def"), NULL, 0);
    ns_textfield_event(NULL, &f, K(SDLK_HOME), NULL, 0);
    ns_textfield_event(NULL, &f, M(SDLK_F), NULL, 0);
    CHECK(f.caret == 3);
    ns_textfield_event(NULL, &f, K(SDLK_DELETE), NULL, 0);
    CHECK(IS(f, "abcdef"));
    ns_textfield_event(NULL, &f, K(SDLK_LEFT), NULL, 0);
    ns_textfield_event(NULL, &f, K(SDLK_RIGHT), NULL, 0);
    ns_textfield_event(NULL, &f, K(SDLK_END), NULL, 0);
    CHECK(f.caret == 6);
    /* Enter / Escape outcomes; Up/Down/Tab fall through. */
    CHECK(ns_textfield_event(NULL, &f, KEY(SDLK_RETURN, 0, NS_ACTION_ACCEPT), NULL, 0) == NS_TEXTFIELD_SUBMITTED);
    CHECK(ns_textfield_event(NULL, &f, KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL), NULL, 0) == NS_TEXTFIELD_CANCELLED);
    CHECK(ns_textfield_event(NULL, &f, K(SDLK_UP), NULL, 0) == NS_TEXTFIELD_NONE);
    CHECK(ns_textfield_event(NULL, &f, K(SDLK_TAB), NULL, 0) == NS_TEXTFIELD_NONE);
    /* Control characters and overflow are refused without partial edits. */
    CHECK(ns_textfield_event(NULL, &f, TXT("a\nb"), NULL, 0) == NS_TEXTFIELD_MOVED && IS(f, "abcdef"));
    static char big[NS_TEXTFIELD_CAPACITY + 1];
    memset(big, 'x', NS_TEXTFIELD_CAPACITY);
    ns_event e = {.type = NS_TEXT, .text = {(const uint8_t *)big, NS_TEXTFIELD_CAPACITY}};
    CHECK(ns_textfield_event(NULL, &f, &e, NULL, 0) == NS_TEXTFIELD_MOVED && f.len == 6);

    /* select_all_on_open: the first typed character replaces it (RE rename). */
    ns_textfield_init(&f, NS_TEXTFIELD_SELECT_ALL_ON_OPEN);
    CHECK(ns_textfield_set(&f, (const uint8_t *)"FUN_401020", 10) == NS_OK && f.anchor == 0 && f.caret == 10);
    ns_textfield_event(NULL, &f, TXT("p"), NULL, 0);
    CHECK(IS(f, "p"));
    ns_textfield_set(&f, (const uint8_t *)"name", 4);
    ns_textfield_event(NULL, &f, K(SDLK_RIGHT), NULL, 0);
    CHECK(f.anchor == f.caret && f.caret == 4);

    /* History: C-p older, C-n newer, back to the draft. */
    const ns_string hist[] = {{(const uint8_t *)"host-b", 6}, {(const uint8_t *)"host-a", 6}};
    ns_textfield_init(&f, NS_TEXTFIELD_HISTORY);
    ns_textfield_event(NULL, &f, TXT("dr"), hist, 2);
    ns_textfield_event(NULL, &f, C(SDLK_P), hist, 2);
    CHECK(IS(f, "host-b"));
    ns_textfield_event(NULL, &f, C(SDLK_P), hist, 2);
    ns_textfield_event(NULL, &f, C(SDLK_P), hist, 2);
    CHECK(IS(f, "host-a"));
    ns_textfield_event(NULL, &f, C(SDLK_N), hist, 2);
    ns_textfield_event(NULL, &f, C(SDLK_N), hist, 2);
    CHECK(IS(f, "dr"));
    /* Without the option C-p is consumed and does nothing. */
    ns_textfield_init(&f, 0);
    CHECK(ns_textfield_event(NULL, &f, C(SDLK_P), hist, 2) == NS_TEXTFIELD_MOVED && f.len == 0);

    /* Overflow keeps the caret visible; drawing allocates nothing; caret only when focused. */
    ns_app *app = ns_test_app();
    ns_textfield_init(&f, 0);
    for (int i = 0; i < 8; ++i) ns_textfield_event(NULL, &f, TXT("a long query "), NULL, 0);
    ns_rect r = {0, 0, 200, 32};
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_textfield_draw(app, &f, &r, 15, 2, 1, 1) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0 && f.scroll_x > 0);
    float right = f.scroll_x;
    ns_textfield_event(NULL, &f, K(SDLK_HOME), NULL, 0);
    app = ns_test_app();
    CHECK(ns_textfield_draw(app, &f, &r, 15, 2, 1, 1) == NS_OK && f.scroll_x == 0 && right > 0);
    uint32_t focused = app->batch->quad_count;
    app = ns_test_app();
    CHECK(ns_textfield_draw(app, &f, &r, 15, 2, 0, 1) == NS_OK && app->batch->quad_count < focused);
    /* History > 512 bytes truncates on a UTF-8 scalar boundary and draws cleanly. */
    static uint8_t long_hist[NS_TEXTFIELD_CAPACITY + 4];
    memset(long_hist, 'a', sizeof long_hist);
    long_hist[NS_TEXTFIELD_CAPACITY - 1] = 0xc3;
    long_hist[NS_TEXTFIELD_CAPACITY] = 0xa9;
    const ns_string over[] = {{long_hist, NS_TEXTFIELD_CAPACITY + 1}};
    ns_textfield_init(&f, NS_TEXTFIELD_HISTORY);
    CHECK(ns_textfield_event(NULL, &f, C(SDLK_P), over, 1) == NS_TEXTFIELD_EDITED &&
          f.len == NS_TEXTFIELD_CAPACITY - 1);
    app = ns_test_app();
    CHECK(ns_textfield_draw(app, &f, &r, 15, 2, 1, 1) == NS_OK);
    return 0;
}

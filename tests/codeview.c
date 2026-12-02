#include "check.h"

#define S(x) {(const uint8_t *)(x), sizeof(x) - 1}
#define CV(e) ns_codeview_event(&cv, &v, rows, first, count, (e), &o)

int test_codeview(void)
{
    static ns_code_row all[300];
    static const ns_code_span spans[] = {{0, 4, NS_THEME_SYNTAX_KEYWORD, -1}, {5, 8, NS_THEME_SYNTAX_TYPE, 2}};
    for (int i = 0; i < 300; ++i)
        all[i] = (ns_code_row){S("0x401000"), S("push rbp ; len"), spans, 2, i == 3 ? NS_CODE_ROW_DIM : 0};
    all[1].text = (ns_string)S("mov\teax, len");
    ns_codeview cv;
    ns_codeview_init(&cv, 16);
    const float lh = ns_codeview_row_height(&cv), cw = 16 * 0.6f;
    ns_codeview_view v = {300, {100, 50, 600, 400}, 10, 40};
    const float tx = 100 + 10 * cw + 12; /* gutter: 10 cells + 2 * 6 px */
    uint64_t first;
    size_t count;
    ns_codeview_visible(&cv, &v, &first, &count);
    CHECK(lh == 22 && first == 0 && count == (size_t)SDL_ceilf(400 / lh) + 1);
    const ns_code_row *rows = all;
    ns_code_outcome o;
    /* Click: row, byte column and span; a plain click clears the selection and starts a drag. */
    CHECK(CV(EV(NS_BUTTON_DOWN, tx + 6 * cw, 50 + 2 * lh + 3)) == NS_CODE_CLICKED && o.point.row == 2 &&
          o.point.column == 6 && o.span == 1 && cv.selecting && !cv.has_selection);
    CHECK(CV(EV(NS_MOTION, tx + 3 * cw, 50 + 4 * lh + 3)) == NS_CODE_SELECTION_CHANGED && cv.has_selection);
    CHECK(CV(EV(NS_BUTTON_UP, tx + 3 * cw, 50 + 4 * lh + 3)) == NS_CODE_SELECTION_CHANGED && !cv.selecting);
    CHECK(CV(KEY(SDLK_C, SDL_KMOD_LCTRL, 0)) == NS_CODE_COPY);
    CHECK(CV(EV(NS_BUTTON_DOWN, tx + 1, 50 + 3)) == NS_CODE_CLICKED && !cv.has_selection);
    CHECK(CV(EV(NS_BUTTON_UP, tx + 1, 50 + 3)) == NS_CODE_CONSUMED);
    CHECK(CV(KEY(SDLK_C, SDL_KMOD_LCTRL, 0)) == NS_CODE_CONSUMED);
    /* Tabs advance to 4-column stops: column 4 of "mov\teax" is 'e'. */
    CHECK(CV(EV(NS_BUTTON_DOWN, tx + 4 * cw + 1, 50 + lh + 3)) == NS_CODE_CLICKED && o.point.column == 4);
    /* Double-click selects the word (alnum/_ rule). */
    CHECK(CV(EV2(NS_BUTTON_DOWN, tx + 9 * cw + 1, 50 + lh + 3)) == NS_CODE_SELECTION_CHANGED &&
          cv.anchor.column == 9 && cv.cursor.column == 12 && cv.has_selection);
    /* Right click: context with the point and span; gutter clicks are inside, column 0. */
    CHECK(CV(EVB(NS_BUTTON_DOWN, tx + 1, 50 + 3, SDL_BUTTON_RIGHT)) == NS_CODE_CONTEXT && o.span == 0);
    CHECK(CV(EV(NS_BUTTON_DOWN, 50, 60)) == NS_CODE_NONE);
    /* Hover: lights after 350 ms and follows the pointer. */
    ns_event m = *EV(NS_MOTION, tx + 12 * cw + 1, 50 + 3);
    m.timestamp_ns = 1000;
    CHECK(CV(&m) == NS_CODE_NONE && cv.hover.len == 3);
    const uint8_t *w;
    size_t wl;
    CHECK(!ns_hover_word_lit(&cv.hover, 1000 + NS_HOVER_DELAY_NS - 1, &w, &wl, NULL));
    CHECK(ns_hover_word_lit(&cv.hover, 1000 + NS_HOVER_DELAY_NS, &w, &wl, NULL) && wl == 3);
    /* Wheel scrolls (pointer-owned); keys scroll; Ctrl+= zooms this pane keeping the top row. */
    CHECK(CV(WHEEL(200, 100, -1)) == NS_CODE_CONSUMED && cv.scroll.spring.target == 3 * lh);
    CHECK(CV(WHEEL(10, 10, -1)) == NS_CODE_NONE);
    ns_scroll_snap(&cv.scroll, 10 * lh);
    CHECK(CV(KEY(SDLK_EQUALS, SDL_KMOD_LCTRL, NS_ACTION_ZOOM_IN)) == NS_CODE_CONSUMED && cv.font_px == 18);
    CHECK(SDL_fabsf(ns_scroll_offset(&cv.scroll) / ns_codeview_row_height(&cv) - 10) < 0.001f);
    CHECK(CV(KEY(SDLK_0, SDL_KMOD_LCTRL, NS_ACTION_ZOOM_RESET)) && cv.font_px == 16);
    CHECK(CV(ACT(NS_ACTION_LAST)) == NS_CODE_CONSUMED && cv.scroll.spring.target == 300 * lh - 400);
    /* Jump landing: centred (snapped on a document switch) and flashing for 700 ms. */
    ns_codeview_jump(&cv, &v, 150, 1, 5000);
    CHECK(ns_scroll_offset(&cv.scroll) == 150 * lh + lh / 2 - 200 && cv.flashing && cv.flash_row == 150);
    ns_codeview_visible(&cv, &v, &first, &count);
    CHECK(first <= 150 && first + count > 150);
    rows = all + first;
    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_codeview_draw(app, &cv, &v, rows, first, count, 1, 2, 5000 + NS_JUMP_FLASH_NS / 2) == NS_OK && cv.flashing);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    app = ns_test_app();
    CHECK(ns_codeview_draw(app, &cv, &v, rows, first, count, 1, 2, 5000 + NS_JUMP_FLASH_NS) == NS_OK && !cv.flashing);
    /* Copy without a clipboard fails cleanly; rows must cover the selection. */
    cv.anchor = (ns_code_point){150, 0};
    cv.cursor = (ns_code_point){151, 4};
    cv.has_selection = 1;
    size_t copied = 1;
    CHECK(ns_codeview_copy(NULL, &cv, rows, first, count, &copied) == NS_ERROR && copied == 0);
    CHECK(ns_codeview_copy(NULL, &cv, all, 0, 10, &copied) == NS_ERROR);
    ns_codeview_reset(&cv);
    CHECK(ns_scroll_offset(&cv.scroll) == 0 && !cv.has_selection && !cv.flashing);
    return 0;
}

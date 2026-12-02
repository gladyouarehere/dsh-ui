#include "internal.h"
#include <math.h>
#include <string.h>

static ns_event ta_key(uint32_t key, uint32_t mod)
{
    ns_event e = {0};
    e.type = NS_KEY_DOWN;
    e.key = key;
    e.mod = mod;
    return e;
}

static ns_event ta_text_ev(const char *s)
{
    ns_event e = {0};
    e.type = NS_TEXT;
    e.text.data = (const uint8_t *)s;
    e.text.len = strlen(s);
    return e;
}

int test_textarea(void)
{
    ns_textarea ta;
    ns_textarea_init(&ta);
    const ns_rect r = {0, 0, 300, 120};
    const float em = 16.0f;

    /* Insert text, newline, second line */
    ns_event e = ta_text_ev("hello");
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
    e = ta_key(SDLK_RETURN, 0);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
    e = ta_text_ev("world");
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
    if (ta.len != 11 || memcmp(ta.text, "hello\nworld", 11) != 0) return __LINE__;

    /* Up arrow moves to line 1, same column (col 5 = end of "hello") */
    e = ta_key(SDLK_UP, 0);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
    if (ta.caret != 5) return __LINE__;

    /* Shift+Home selects "hello", Backspace deletes it */
    e = ta_key(SDLK_HOME, SDL_KMOD_SHIFT);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
    if (ta.caret != 0 || ta.anchor != 5) return __LINE__;
    e = ta_key(SDLK_BACKSPACE, 0);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
    if (ta.len != 6 || memcmp(ta.text, "\nworld", 6) != 0) return __LINE__;

    /* Ctrl+Enter submits, Escape cancels */
    e = ta_key(SDLK_RETURN, SDL_KMOD_CTRL);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_SUBMITTED) return __LINE__;
    e = ta_key(SDLK_ESCAPE, 0);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_CANCELLED) return __LINE__;

    /* Ctrl+A selects all */
    e = ta_key(SDLK_A, SDL_KMOD_CTRL);
    if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
    if (ta.anchor != 0 || ta.caret != 6) return __LINE__;

    /* Invalid or truncated UTF-8 is refused without disturbing the buffer. */
    {
        const uint8_t truncated[] = {'o', 'k', 0xe2, 0x82};
        const uint8_t stray[] = {'a', 0x80, 'b'};
        if (ns_textarea_set(&ta, truncated, sizeof truncated) != NS_ERROR) return __LINE__;
        if (ta.len != 6 || memcmp(ta.text, "\nworld", 6) != 0) return __LINE__;
        if (ns_textarea_set(&ta, stray, sizeof stray) != NS_ERROR) return __LINE__;
        if (ta.len != 6 || memcmp(ta.text, "\nworld", 6) != 0) return __LINE__;
    }

    /* Multibyte scalars are navigated and erased as units. */
    {
        static const char u8[] = "\xc3\xa9\n\xf0\x9f\x98\x80x";
        if (ns_textarea_set(&ta, (const uint8_t *)u8, sizeof u8 - 1) != NS_OK) return __LINE__;
        if (ta.len != 8) return __LINE__;
        e = ta_key(SDLK_BACKSPACE, 0);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
        e = ta_key(SDLK_BACKSPACE, 0);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_EDITED) return __LINE__;
        if (ta.len != 3 || memcmp(ta.text, "\xc3\xa9\n", 3) != 0) return __LINE__;
        if (ta.caret != 3 || ta.anchor != 3) return __LINE__;

        const uint8_t partial[] = {0xf0, 0x9f};
        ns_event text = {0};
        text.type = NS_TEXT;
        text.text.data = partial;
        text.text.len = sizeof partial;
        if (ns_textarea_event(NULL, &ta, &r, em, &text) != NS_TEXTAREA_NONE) return __LINE__;
        if (ta.len != 3) return __LINE__;
    }

    /* Cut with no clipboard must not destroy the selection. */
    {
        if (ns_textarea_set(&ta, (const uint8_t *)"abcdef", 6) != NS_OK) return __LINE__;
        e = ta_key(SDLK_A, SDL_KMOD_CTRL);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
        e = ta_key(SDLK_X, SDL_KMOD_CTRL);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_NONE) return __LINE__;
        if (ta.len != 6 || memcmp(ta.text, "abcdef", 6) != 0) return __LINE__;
        if (ta.caret != 6 || ta.anchor != 0) return __LINE__;
    }

    /* Caret stays inside the visible columns, and clicks use that offset. */
    {
        static uint8_t long_line[64];
        memset(long_line, 'x', sizeof long_line);
        if (ns_textarea_set(&ta, long_line, sizeof long_line) != NS_OK) return __LINE__;
        if (ta.scroll_x != 0.0f) return __LINE__;
        e = ta_key(SDLK_END, 0);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
        float caret_x = (float)sizeof long_line * em * 0.6f;
        if (!(ta.scroll_x > 0.0f) || caret_x - ta.scroll_x > r.w - 16.0f) return __LINE__;

        ns_event click = {0};
        click.type = NS_BUTTON_DOWN;
        click.button = SDL_BUTTON_LEFT;
        click.x = r.x + 8.0f + em * 0.6f;
        click.y = r.y + 8.0f;
        if (ns_textarea_event(NULL, &ta, &r, em, &click) != NS_TEXTAREA_MOVED) return __LINE__;
        if (ta.caret < 35 || ta.caret > 37) return __LINE__;
        e = ta_key(SDLK_HOME, 0);
        if (ns_textarea_event(NULL, &ta, &r, em, &e) != NS_TEXTAREA_MOVED) return __LINE__;
        if (ta.scroll_x != 0.0f) return __LINE__;
    }

    /* Overlong input truncates at a scalar boundary and stays valid. */
    {
        static uint8_t big[NS_TEXTAREA_CAPACITY + 4];
        memset(big, 'a', sizeof big);
        big[NS_TEXTAREA_CAPACITY] = 0xf0;
        big[NS_TEXTAREA_CAPACITY + 1] = 0x9f;
        big[NS_TEXTAREA_CAPACITY + 2] = 0x98;
        big[NS_TEXTAREA_CAPACITY + 3] = 0x80;
        if (ns_textarea_set(&ta, big, sizeof big) != NS_OK) return __LINE__;
        if (ta.len != NS_TEXTAREA_CAPACITY || ta.caret != NS_TEXTAREA_CAPACITY) return __LINE__;
    }

    /* CRLF and lone CR normalize to LF so ns_textarea_draw never rejects them. */
    {
        static const uint8_t crlf[] = "one\r\ntwo\rthree";
        if (ns_textarea_set(&ta, crlf, sizeof crlf - 1) != NS_OK) return __LINE__;
        if (ta.len != 13 || memcmp(ta.text, "one\ntwo\nthree", 13) != 0) return __LINE__;
        ns_app *app = &(ns_app){ .batch = SDL_calloc(1, sizeof(ns_batch)),
                                 .font = ns_font_create(ns_font_data, ns_font_size),
                                 .in_frame = true, .width = 800, .height = 600 };
        if (!app->batch || !app->font) return __LINE__;
        ns_status st = ns_textarea_draw(app, &ta, &r, em, 1.0f, 1, 100);
        ns_status bad_inf = ns_textarea_draw(app, &ta, &r, INFINITY, 1.0f, 1, 100);
        ns_font_destroy(app->font);
        SDL_free(app->batch);
        if (st != NS_OK || bad_inf != NS_ERROR) return __LINE__;

        /* Shift+Click extends selection from existing anchor. */
        ns_event click = { .type = NS_BUTTON_DOWN, .button = SDL_BUTTON_LEFT,
                           .x = r.x + 8.0f, .y = r.y + 8.0f };
        if (ns_textarea_event(NULL, &ta, &r, em, &click) != NS_TEXTAREA_MOVED) return __LINE__;
        if (ta.caret != 0 || ta.anchor != 0) return __LINE__;
        ns_event sclick = { .type = NS_BUTTON_DOWN, .button = SDL_BUTTON_LEFT,
                            .mod = SDL_KMOD_SHIFT, .x = r.x + 8.0f + 3.0f * em * 0.6f, .y = r.y + 8.0f };
        if (ns_textarea_event(NULL, &ta, &r, em, &sclick) != NS_TEXTAREA_MOVED) return __LINE__;
        if (ta.anchor != 0 || ta.caret != 3) return __LINE__;
    }

    return 0;
}

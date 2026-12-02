#include "events.h"
#include <SDL3/SDL.h>
#include <float.h>
#include <math.h>

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)

int test_actions(void)
{
    static const uint32_t palette[] = {
        [NS_THEME_BACKGROUND] = 0x171b23ff, [NS_THEME_SURFACE] = 0x202631ff,
        [NS_THEME_BORDER] = 0x2c3441ff, [NS_THEME_TEXT] = 0xd8d8dcff,
        [NS_THEME_TEXT_MUTED] = 0x8794a6ff, [NS_THEME_ACCENT] = 0x8fb4f6ff,
        [NS_THEME_SELECTION] = 0x2b3a51ff, [NS_THEME_HOVER] = 0x222a37ff,
        [NS_THEME_CARET] = 0xe8e8ecff, [NS_THEME_FOCUS] = 0x6a788c70,
        [NS_THEME_FIELD_FOCUS] = 0x6791cfff, [NS_THEME_DOCUMENT] = 0x4b4b55ff,
        [NS_THEME_TOOLBAR_SURFACE] = 0x1e2530ff, [NS_THEME_TOOLBAR_HOVER] = 0x303d52ff,
        [NS_THEME_TOOLBAR_SHADOW] = 0x0b0e14ff, [NS_THEME_TOOLBAR_DISABLED] = 0x464e5bff,
        [NS_THEME_CONNECTION_SURFACE] = 0x242e3fff, [NS_THEME_CONNECTION_HOVER] = 0x32435bff,
        [NS_THEME_CONNECTION_ACTIVE] = 0x304463ff, [NS_THEME_CONNECTION_SELECTED] = 0x3c547aff,
        [NS_THEME_CONNECTION_BORDER] = 0x698bbeff, [NS_THEME_CREATE_ACCENT] = 0x99e6adff,
        [NS_THEME_DOCKER_ACCENT] = 0x67b5e0ff, [NS_THEME_SYNTAX_COMMENT] = 0x6a737dff,
        [NS_THEME_SYNTAX_KEYWORD] = 0xc792eaff, [NS_THEME_SYNTAX_TYPE] = 0xe5c07bff,
        [NS_THEME_SYNTAX_STRING] = 0x89ca78ff, [NS_THEME_SYNTAX_NUMBER] = 0xf78c6cff,
        [NS_THEME_SYNTAX_FUNCTION] = 0x61afefff, [NS_THEME_SYNTAX_CONSTANT] = 0xe07bbeff,
        [NS_THEME_HOVER_MATCH] = 0x2e3544ff,
        [NS_THEME_MARK_AMBER] = 0xb0842c78, [NS_THEME_MARK_GREEN] = 0x4e9a4a78, [NS_THEME_MARK_PINK] = 0xb04a7c78,
        [NS_THEME_MARK_CYAN] = 0x2c8ca078, [NS_THEME_MARK_VIOLET] = 0x7a5ac078, [NS_THEME_MARK_ORANGE] = 0xc0603078,
    };
    ns_color color;
    for (uint32_t i = 0; i < sizeof(palette) / sizeof(*palette); ++i) {
        CHECK(ns_theme_color(i, &color) == NS_OK);
        uint32_t rgba = (uint32_t)color.r << 24 | (uint32_t)color.g << 16 | (uint32_t)color.b << 8 | color.a;
        CHECK(rgba == palette[i]);
    }
    CHECK(ns_theme_color(UINT32_MAX, &color) == NS_ERROR);
    CHECK(ns_theme_color(NS_THEME_TEXT, NULL) == NS_ERROR && NS_THEME_SYNTAX_NONE == NS_THEME_TEXT);
    CHECK(NS_DOCUMENT_CLEAR_LINEAR_R == 0.07f && NS_DOCUMENT_CLEAR_LINEAR_G == 0.07f && NS_DOCUMENT_CLEAR_LINEAR_B == 0.09f);
    CHECK(NS_HOVER_DELAY_NS == UINT64_C(350000000));

    static const struct { uint32_t key, mod, action; } keys[] = {
        {SDLK_UP, 0, NS_ACTION_PREVIOUS}, {SDLK_P, SDL_KMOD_RCTRL, NS_ACTION_PREVIOUS},
        {SDLK_DOWN, 0, NS_ACTION_NEXT}, {SDLK_N, SDL_KMOD_LCTRL, NS_ACTION_NEXT},
        {SDLK_PAGEUP, 0, NS_ACTION_PAGE_UP}, {SDLK_PAGEDOWN, 0, NS_ACTION_PAGE_DOWN},
        {SDLK_HOME, SDL_KMOD_CAPS, NS_ACTION_FIRST}, {SDLK_END, 0, NS_ACTION_LAST},
        {SDLK_RETURN, 0, NS_ACTION_ACCEPT}, {SDLK_KP_ENTER, SDL_KMOD_NUM, NS_ACTION_ACCEPT},
        {SDLK_ESCAPE, 0, NS_ACTION_CANCEL}, {SDLK_TAB, 0, NS_ACTION_TAB}, {SDLK_TAB, SDL_KMOD_SHIFT, NS_ACTION_TAB},
        {SDLK_EQUALS, SDL_KMOD_LCTRL, NS_ACTION_ZOOM_IN}, {SDLK_MINUS, SDL_KMOD_LCTRL, NS_ACTION_ZOOM_OUT},
        {SDLK_0, SDL_KMOD_LCTRL, NS_ACTION_ZOOM_RESET},
        {SDLK_PLUS, SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT, NS_ACTION_ZOOM_ALL_IN},
        {SDLK_MINUS, SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT, NS_ACTION_ZOOM_ALL_OUT},
        {SDLK_0, SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT, NS_ACTION_ZOOM_ALL_RESET},
        {SDLK_P, 0, NS_ACTION_NONE}, {SDLK_P, SDL_KMOD_CTRL | SDL_KMOD_ALT, NS_ACTION_NONE},
        {SDLK_P, SDL_KMOD_CTRL | SDL_KMOD_SHIFT, NS_ACTION_NONE}, {SDLK_EQUALS, 0, NS_ACTION_NONE},
    };
    ns_click_state state = {0};
    for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); ++i) {
        ns_event event = { .type = NS_KEY_DOWN, .key = keys[i].key, .mod = keys[i].mod, .repeat = 1 };
        ns_translate_action(&state, &event);
        CHECK(event.action == keys[i].action);
        CHECK(event.type == NS_KEY_DOWN && event.key == keys[i].key && event.mod == keys[i].mod && event.repeat);
        event.type = NS_KEY_UP;
        event.action = 0;
        ns_translate_action(&state, &event);
        CHECK(event.action == NS_ACTION_NONE);
    }

    static const struct { uint64_t ns; float x, y; uint32_t button, count; } clicks[] = {
        {0, 10, 10, SDL_BUTTON_LEFT, 1},
        {400000000, 14, 6, SDL_BUTTON_LEFT, 2}, /* Inclusive time and logical-coordinate boundaries. */
        {400000001, 14, 6, SDL_BUTTON_LEFT, 1},
        {800000002, 14, 6, SDL_BUTTON_LEFT, 1},
        {810000000, 18.25f, 6, SDL_BUTTON_LEFT, 1},
        {820000000, 18.25f, 6, SDL_BUTTON_RIGHT, 1},
        {819999999, 18.25f, 6, SDL_BUTTON_RIGHT, 1},
        {830000000, 18.25f, 6, SDL_BUTTON_RIGHT, 2},
    };
    for (size_t i = 0; i < sizeof(clicks) / sizeof(*clicks); ++i) {
        ns_event event = { .type = NS_BUTTON_DOWN, .button = clicks[i].button, .clicks = 3 - clicks[i].count,
                           .timestamp_ns = clicks[i].ns, .x = clicks[i].x, .y = clicks[i].y };
        ns_translate_action(&state, &event);
        CHECK(event.clicks == clicks[i].count);
        CHECK(event.action == (clicks[i].count == 2 ? NS_ACTION_DOUBLE_CLICK : NS_ACTION_NONE));
    }

    ns_event wheel = { .type = NS_WHEEL, .mod = SDL_KMOD_RCTRL, .dx = -0.25f, .dy = 0.5f };
    ns_translate_action(&state, &wheel);
    CHECK(wheel.action == NS_ACTION_ZOOM_WHEEL && wheel.dx == -0.25f && wheel.dy == 0.5f);
    wheel = (ns_event){ .type = NS_WHEEL, .mod = SDL_KMOD_LCTRL, .dx = 0.5f };
    ns_translate_action(&state, &wheel);
    CHECK(wheel.action == NS_ACTION_NONE && wheel.dx == 0.5f);
    float remainder = 0.0f;
    CHECK(ns_wheel_rows(&remainder, -0.25f) == 0 && remainder == 0.75f);
    CHECK(ns_wheel_rows(&remainder, -0.25f) == 1 && remainder == 0.5f);
    CHECK(ns_wheel_rows(&remainder, 0.5f) == -1 && remainder == 0.0f);
    CHECK(ns_wheel_rows(&remainder, NAN) == 0 && remainder == 0.0f);
    CHECK(ns_wheel_rows(&remainder, -FLT_MAX) == INT32_MAX);
    CHECK(ns_zoom_step(20.0f, 1) == 23.0f && ns_zoom_step(20.0f, -1) == 18.0f);
    CHECK(ns_zoom_step(8.5f, 1) == 10.0f && ns_zoom_step(8.0f, -1) == 8.0f);
    CHECK(ns_zoom_step(96.0f, 1) == 96.0f && ns_zoom_step(22.25f, 0) == 22.25f);
    CHECK(isnan(ns_zoom_step(NAN, 1)));
    return 0;
}

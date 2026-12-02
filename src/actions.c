#include "events.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

static const ns_color default_theme_colors[] = {
    [NS_THEME_BACKGROUND] = {23, 27, 35, 255},
    [NS_THEME_SURFACE] = {32, 38, 49, 255},
    [NS_THEME_BORDER] = {44, 52, 65, 255},
    [NS_THEME_TEXT] = {0xd8, 0xd8, 0xdc, 255},
    [NS_THEME_TEXT_MUTED] = {135, 148, 166, 255},
    [NS_THEME_ACCENT] = {143, 180, 246, 255},
    [NS_THEME_SELECTION] = {43, 58, 81, 255},
    [NS_THEME_HOVER] = {34, 42, 55, 255},
    [NS_THEME_CARET] = {0xe8, 0xe8, 0xec, 255},
    [NS_THEME_FOCUS] = {0x6a, 0x78, 0x8c, 0x70},
    [NS_THEME_FIELD_FOCUS] = {103, 145, 207, 255},
    [NS_THEME_DOCUMENT] = {75, 75, 85, 255},
    [NS_THEME_TOOLBAR_SURFACE] = {30, 37, 48, 255},
    [NS_THEME_TOOLBAR_HOVER] = {48, 61, 82, 255},
    [NS_THEME_TOOLBAR_SHADOW] = {11, 14, 20, 255},
    [NS_THEME_TOOLBAR_DISABLED] = {70, 78, 91, 255},
    [NS_THEME_CONNECTION_SURFACE] = {36, 46, 63, 255},
    [NS_THEME_CONNECTION_HOVER] = {50, 67, 91, 255},
    [NS_THEME_CONNECTION_ACTIVE] = {48, 68, 99, 255},
    [NS_THEME_CONNECTION_SELECTED] = {60, 84, 122, 255},
    [NS_THEME_CONNECTION_BORDER] = {105, 139, 190, 255},
    [NS_THEME_CREATE_ACCENT] = {153, 230, 173, 255},
    [NS_THEME_DOCKER_ACCENT] = {103, 181, 224, 255},
    [NS_THEME_SYNTAX_COMMENT] = {0x6a, 0x73, 0x7d, 255},
    [NS_THEME_SYNTAX_KEYWORD] = {0xc7, 0x92, 0xea, 255},
    [NS_THEME_SYNTAX_TYPE] = {0xe5, 0xc0, 0x7b, 255},
    [NS_THEME_SYNTAX_STRING] = {0x89, 0xca, 0x78, 255},
    [NS_THEME_SYNTAX_NUMBER] = {0xf7, 0x8c, 0x6c, 255},
    [NS_THEME_SYNTAX_FUNCTION] = {0x61, 0xaf, 0xef, 255},
    [NS_THEME_SYNTAX_CONSTANT] = {0xe0, 0x7b, 0xbe, 255},
    [NS_THEME_HOVER_MATCH] = {0x2e, 0x35, 0x44, 255},
    [NS_THEME_MARK_AMBER] = {0xb0, 0x84, 0x2c, 0x78}, [NS_THEME_MARK_GREEN] = {0x4e, 0x9a, 0x4a, 0x78},
    [NS_THEME_MARK_PINK] = {0xb0, 0x4a, 0x7c, 0x78}, [NS_THEME_MARK_CYAN] = {0x2c, 0x8c, 0xa0, 0x78},
    [NS_THEME_MARK_VIOLET] = {0x7a, 0x5a, 0xc0, 0x78}, [NS_THEME_MARK_ORANGE] = {0xc0, 0x60, 0x30, 0x78},
};

static ns_color theme_colors[] = {
    [NS_THEME_BACKGROUND] = {23, 27, 35, 255},
    [NS_THEME_SURFACE] = {32, 38, 49, 255},
    [NS_THEME_BORDER] = {44, 52, 65, 255},
    [NS_THEME_TEXT] = {0xd8, 0xd8, 0xdc, 255},
    [NS_THEME_TEXT_MUTED] = {135, 148, 166, 255},
    [NS_THEME_ACCENT] = {143, 180, 246, 255},
    [NS_THEME_SELECTION] = {43, 58, 81, 255},
    [NS_THEME_HOVER] = {34, 42, 55, 255},
    [NS_THEME_CARET] = {0xe8, 0xe8, 0xec, 255},
    [NS_THEME_FOCUS] = {0x6a, 0x78, 0x8c, 0x70},
    [NS_THEME_FIELD_FOCUS] = {103, 145, 207, 255},
    [NS_THEME_DOCUMENT] = {75, 75, 85, 255},
    [NS_THEME_TOOLBAR_SURFACE] = {30, 37, 48, 255},
    [NS_THEME_TOOLBAR_HOVER] = {48, 61, 82, 255},
    [NS_THEME_TOOLBAR_SHADOW] = {11, 14, 20, 255},
    [NS_THEME_TOOLBAR_DISABLED] = {70, 78, 91, 255},
    [NS_THEME_CONNECTION_SURFACE] = {36, 46, 63, 255},
    [NS_THEME_CONNECTION_HOVER] = {50, 67, 91, 255},
    [NS_THEME_CONNECTION_ACTIVE] = {48, 68, 99, 255},
    [NS_THEME_CONNECTION_SELECTED] = {60, 84, 122, 255},
    [NS_THEME_CONNECTION_BORDER] = {105, 139, 190, 255},
    [NS_THEME_CREATE_ACCENT] = {153, 230, 173, 255},
    [NS_THEME_DOCKER_ACCENT] = {103, 181, 224, 255},
    [NS_THEME_SYNTAX_COMMENT] = {0x6a, 0x73, 0x7d, 255},
    [NS_THEME_SYNTAX_KEYWORD] = {0xc7, 0x92, 0xea, 255},
    [NS_THEME_SYNTAX_TYPE] = {0xe5, 0xc0, 0x7b, 255},
    [NS_THEME_SYNTAX_STRING] = {0x89, 0xca, 0x78, 255},
    [NS_THEME_SYNTAX_NUMBER] = {0xf7, 0x8c, 0x6c, 255},
    [NS_THEME_SYNTAX_FUNCTION] = {0x61, 0xaf, 0xef, 255},
    [NS_THEME_SYNTAX_CONSTANT] = {0xe0, 0x7b, 0xbe, 255},
    [NS_THEME_HOVER_MATCH] = {0x2e, 0x35, 0x44, 255},
    [NS_THEME_MARK_AMBER] = {0xb0, 0x84, 0x2c, 0x78}, [NS_THEME_MARK_GREEN] = {0x4e, 0x9a, 0x4a, 0x78},
    [NS_THEME_MARK_PINK] = {0xb0, 0x4a, 0x7c, 0x78}, [NS_THEME_MARK_CYAN] = {0x2c, 0x8c, 0xa0, 0x78},
    [NS_THEME_MARK_VIOLET] = {0x7a, 0x5a, 0xc0, 0x78}, [NS_THEME_MARK_ORANGE] = {0xc0, 0x60, 0x30, 0x78},
};

ns_status ns_theme_color(uint32_t token, ns_color *out)
{
    if (!out || token >= sizeof(theme_colors) / sizeof(*theme_colors)) {
        SDL_SetError("Expected a theme token and color output");
        return NS_ERROR;
    }
    *out = theme_colors[token];
    return NS_OK;
}

ns_status ns_theme_set_color(uint32_t token, const ns_color *color)
{
    if (!color || token >= sizeof(theme_colors) / sizeof(*theme_colors)) {
        SDL_SetError("Expected a theme token and color");
        return NS_ERROR;
    }
    theme_colors[token] = *color;
    return NS_OK;
}

void ns_theme_reset(void)
{
    memcpy(theme_colors, default_theme_colors, sizeof theme_colors);
}

float ns_zoom_step(float current_px, int32_t direction)
{
    if (!direction || !isfinite(current_px)) return current_px;
    float factor = direction > 0 ? 1.125f : 1.0f / 1.125f;
    float next = SDL_roundf(current_px * factor), current = SDL_roundf(current_px);
    if (next == current) next += direction > 0 ? 1.0f : -1.0f;
    return next < 8.0f ? 8.0f : next > 96.0f ? 96.0f : next;
}

int32_t ns_wheel_rows(float *remainder, float delta)
{
    if (!remainder || !isfinite(*remainder) || !isfinite(delta)) return 0;
    double rows;
    *remainder = (float)SDL_modf(*remainder - 3.0 * delta, &rows);
    return rows < INT32_MIN ? INT32_MIN : rows > INT32_MAX ? INT32_MAX : (int32_t)rows;
}

static uint32_t key_action(uint32_t key, uint32_t mod)
{
    enum { CTRL = 1, SHIFT = 2 };
    static const struct { uint32_t key, mods, action; } bindings[] = {
        {SDLK_UP, 0, NS_ACTION_PREVIOUS}, {SDLK_P, CTRL, NS_ACTION_PREVIOUS},
        {SDLK_DOWN, 0, NS_ACTION_NEXT}, {SDLK_N, CTRL, NS_ACTION_NEXT},
        {SDLK_PAGEUP, 0, NS_ACTION_PAGE_UP}, {SDLK_PAGEDOWN, 0, NS_ACTION_PAGE_DOWN},
        {SDLK_HOME, 0, NS_ACTION_FIRST}, {SDLK_END, 0, NS_ACTION_LAST},
        {SDLK_RETURN, 0, NS_ACTION_ACCEPT}, {SDLK_KP_ENTER, 0, NS_ACTION_ACCEPT},
        {SDLK_ESCAPE, 0, NS_ACTION_CANCEL}, {SDLK_TAB, 0, NS_ACTION_TAB},
        {SDLK_TAB, SHIFT, NS_ACTION_TAB},
        {SDLK_EQUALS, CTRL, NS_ACTION_ZOOM_IN}, {SDLK_MINUS, CTRL, NS_ACTION_ZOOM_OUT},
        {SDLK_0, CTRL, NS_ACTION_ZOOM_RESET},
        {SDLK_EQUALS, CTRL | SHIFT, NS_ACTION_ZOOM_ALL_IN},
        {SDLK_PLUS, CTRL | SHIFT, NS_ACTION_ZOOM_ALL_IN},
        {SDLK_MINUS, CTRL | SHIFT, NS_ACTION_ZOOM_ALL_OUT},
        {SDLK_0, CTRL | SHIFT, NS_ACTION_ZOOM_ALL_RESET},
    };
    uint32_t mods = ((mod & SDL_KMOD_CTRL) ? CTRL : 0) | ((mod & SDL_KMOD_SHIFT) ? SHIFT : 0);
    for (size_t i = 0; i < sizeof(bindings) / sizeof(*bindings); ++i)
        if (bindings[i].key == key && bindings[i].mods == mods) return bindings[i].action;
    return NS_ACTION_NONE;
}

void ns_translate_action(ns_click_state *click, ns_event *event)
{
    switch (event->type) {
    case NS_KEY_DOWN:
    case NS_WHEEL:
        if (event->mod & (SDL_KMOD_ALT | SDL_KMOD_GUI | SDL_KMOD_MODE)) break;
        if (event->type == NS_KEY_DOWN) event->action = key_action(event->key, event->mod);
        else if ((event->mod & SDL_KMOD_CTRL) && event->dy) event->action = NS_ACTION_ZOOM_WHEEL;
        break;
    case NS_BUTTON_DOWN:
        event->clicks = 1;
        if (click->button && click->button == event->button &&
            event->timestamp_ns >= click->ns && event->timestamp_ns - click->ns <= UINT64_C(400000000) &&
            SDL_fabsf(event->x - click->x) <= 4 && SDL_fabsf(event->y - click->y) <= 4) {
            click->button = 0;
            event->clicks = 2;
            event->action = NS_ACTION_DOUBLE_CLICK;
        } else {
            *click = (ns_click_state){event->timestamp_ns, event->button, event->x, event->y};
        }
        break;
    case NS_BUTTON_UP:
        if (event->cancelled && click->button == event->button) click->button = 0;
        break;
    case NS_FOCUS_LOST:
        click->button = 0;
        break;
    }
}

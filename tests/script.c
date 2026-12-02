#include "script.h"
#include <SDL3/SDL.h>
#include <float.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { result = __LINE__; goto done; } } while (0)

static bool init(ns_script *script, const char *text)
{
    return ns_script_init(script, &(ns_string){ (const uint8_t *)text, strlen(text) });
}

int test_script(void)
{
    int result = 0;
    ns_script script = {0};
    ns_event event;
    CHECK(!ns_script_pending(&script) && !ns_script_peek(&script, &event, NULL, NULL));
    ns_script_advance(&script);
    CHECK(ns_script_init(&script, &(ns_string){0}));
    CHECK(init(&script, "||type:|wait:-0|"));
    CHECK(!ns_script_pending(&script));
    ns_script_free(&script);

    char input[] = "||enter|C-p|M-H|A-C-pipe|S-backslash|plus|C-=|pageup|pagedown|down|wait|wait:+0_3|type:A\0"
                   "\xc2\xa2\xe6\x97\xa5\xf0\x9f\x98\x80\xef\xbf\xbd|resize:+8_00x6_00|"
                   "click:1.25,-2|dclick:.5,0x1p2|rightclick:4,5|down:10,20|move:1_5,2.5e1|"
                   "up:17,26|wheel:9,8,-1.5,2.5|C-wheel:9,8,0,-.25|move:12,7||";
    CHECK(ns_script_init(&script, &(ns_string){ (const uint8_t *)input, sizeof(input) - 1 }));
    memset(input, '!', sizeof(input));
    CHECK(ns_script_peek(&script, &event, NULL, NULL) && event.type == NS_KEY_DOWN && event.key == SDLK_RETURN);
    static const struct { ns_event event; int w, h; } schedule[] = {
        {{ .type = NS_KEY_DOWN, .key = SDLK_RETURN }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_P, .mod = SDL_KMOD_LCTRL }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_H, .mod = SDL_KMOD_LALT | SDL_KMOD_LSHIFT }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_BACKSLASH,
           .mod = SDL_KMOD_LALT | SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_BACKSLASH, .mod = SDL_KMOD_LSHIFT }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_EQUALS }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_EQUALS, .mod = SDL_KMOD_LCTRL }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_PAGEUP }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_PAGEDOWN }, 0, 0},
        {{ .type = NS_KEY_DOWN, .key = SDLK_DOWN }, 0, 0},
        {{0}, 0, 0}, {{0}, 0, 0}, {{0}, 0, 0}, {{0}, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"A", 1 } }, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"\0", 1 } }, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"\xc2\xa2", 2 } }, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"\xe6\x97\xa5", 3 } }, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"\xf0\x9f\x98\x80", 4 } }, 0, 0},
        {{ .type = NS_TEXT, .text = { (const uint8_t *)"\xef\xbf\xbd", 3 } }, 0, 0},
        {{ .type = NS_RESIZE }, 800, 600},
        {{ .type = NS_BUTTON_DOWN, .x = 1.25f, .y = -2, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_BUTTON_UP, .x = 1.25f, .y = -2, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_BUTTON_DOWN, .x = 0.5f, .y = 4, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_BUTTON_UP, .x = 0.5f, .y = 4, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_BUTTON_DOWN, .x = 4, .y = 5, .button = SDL_BUTTON_RIGHT }, 0, 0},
        {{ .type = NS_BUTTON_UP, .x = 4, .y = 5, .button = SDL_BUTTON_RIGHT }, 0, 0},
        {{ .type = NS_BUTTON_DOWN, .x = 10, .y = 20, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_MOTION, .x = 15, .y = 25, .dx = 5, .dy = 5 }, 0, 0},
        {{ .type = NS_BUTTON_UP, .x = 17, .y = 26, .button = SDL_BUTTON_LEFT }, 0, 0},
        {{ .type = NS_WHEEL, .x = 9, .y = 8, .dx = -1.5f, .dy = 2.5f }, 0, 0},
        {{ .type = NS_WHEEL, .x = 9, .y = 8, .dy = -0.25f, .mod = SDL_KMOD_LCTRL }, 0, 0},
        {{ .type = NS_MOTION, .x = 12, .y = 7, .dx = 3, .dy = -1 }, 0, 0},
    };
    for (size_t i = 0; i < sizeof(schedule) / sizeof(*schedule); ++i) {
        int w = 0, h = 0;
        CHECK(ns_script_pending(&script) && ns_script_peek(&script, &event, &w, &h));
        const ns_event *want = &schedule[i].event;
        CHECK(event.type == want->type && event.key == want->key && event.mod == want->mod &&
              event.button == want->button && event.clicks == want->clicks && !event.repeat);
        CHECK(event.x == want->x && event.y == want->y && event.dx == want->dx && event.dy == want->dy);
        CHECK(w == schedule[i].w && h == schedule[i].h && event.text.len == want->text.len);
        CHECK(!event.text.len || !memcmp(event.text.data, want->text.data, event.text.len));
        ns_script_advance(&script);
    }
    CHECK(!ns_script_pending(&script) && !ns_script_peek(&script, &event, NULL, NULL));
    ns_script_free(&script);

    CHECK(init(&script, "move:-0x1.fffffep127,0x1.fffffep127|move:0x1.fffffep127,-0x1.fffffep127|wait:4294967295"));
    CHECK(script.count == 3);
    CHECK(ns_script_peek(&script, &event, NULL, NULL) && event.dx == -FLT_MAX && event.dy == FLT_MAX);
    ns_script_advance(&script);
    CHECK(ns_script_peek(&script, &event, NULL, NULL) && event.dx == FLT_MAX && event.dy == -FLT_MAX);
    ns_script_advance(&script);
    CHECK(ns_script_peek(&script, &event, NULL, NULL) && !event.type);
    ns_script_advance(&script);
    CHECK(ns_script_peek(&script, &event, NULL, NULL) && !event.type);
    ns_script_free(&script);

    static const char *const invalid[] = {
        "enter|not-a-key", "X-p", "C-", " enter", "F12", "click", "wait:", "wait: 1", "wait:1 ",
        "wait:-1", "wait:4294967296", "wait:_1", "wait:1_", "resize:0x4", "resize:2X3", "resize:1x",
        "resize:2147483648x1", "resize:1x2x3", "click:1", "down:1,,2", "up:1,2,", "move: 1,2",
        "move:1,2 ", "move:1e+,2", "move:0x_1,2", "move:1_e1,2", "move:1__0,2", "move:1e300,2",
        "click:nan,0", "dclick:0,-inf", "rightclick:0,+infinity", "wheel:1,2,3", "wheel:1,2,3,4,5",
        "type:\xc0\xaf", "type:\xed\xa0\x80", "type:\xf4\x90\x80\x80", "type:\x80", "type:\xe6\x97|wait",
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        CHECK(!init(&script, invalid[i]) && !ns_script_pending(&script));
    }
    CHECK(!ns_script_init(&script, &(ns_string){ NULL, 3 }));
    CHECK(!ns_script_init(&script, &(ns_string){ (const uint8_t *)"wait\0garbage", 12 }));
done:
    ns_script_free(&script);
    return result;
}

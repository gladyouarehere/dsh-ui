#include "nitrostack.h"

#include <SDL3/SDL_error.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)

int test_args(void)
{
    ns_app_options o;
    ns_app_options_init(&o);
    o.frames_in_flight = 1;
    const char *all[] = {"demo", "--frames", "120", "--window", "1280x800",
                         "--capture", "clear shot.png", "--capture-frame", "0", "--font", "font.ttf",
                         "--script", "enter|type:a"};
    CHECK(ns_args_parse((int)(sizeof all / sizeof *all), all, &o) == NS_OK);
    CHECK(o.frames == 120 && o.width == 1280 && o.height == 800 && o.capture_frame == 0);
    CHECK(o.frames_in_flight == 1);
    CHECK(o.capture_path.data == (const uint8_t *)all[6] && o.capture_path.len == strlen(all[6]));
    CHECK(o.font_path.data == (const uint8_t *)all[10] && o.font_path.len == strlen(all[10]));
    CHECK(o.script.data == (const uint8_t *)all[12] && o.script.len == strlen(all[12]));

    char dimensions[64];
    snprintf(dimensions, sizeof dimensions, "%dx1", INT_MAX);
    const char *bounds[] = {"demo", "--frames", "18446744073709551615", "--capture-frame",
                            "18446744073709551614", "--window", dimensions};
    CHECK(ns_args_parse((int)(sizeof bounds / sizeof *bounds), bounds, &o) == NS_OK);
    CHECK(o.frames == UINT64_MAX && o.capture_frame == UINT64_MAX - 1);
    CHECK(o.width == (uint32_t)INT_MAX && o.height == 1);

    char too_wide[64];
    snprintf(too_wide, sizeof too_wide, "%ux1", (unsigned)INT_MAX + 1);
    const struct { const char *flag, *value; } invalid[] = {
        {"--frames", NULL}, {"--frames", "0"}, {"--frames", "-1"}, {"--frames", "+1"},
        {"--frames", " 1"}, {"--frames", "18446744073709551616"}, {"--frames", "1x"},
        {"--window", "0x1"}, {"--window", "2x0"}, {"--window", "x4"}, {"--window", "1x"},
        {"--window", "2 3"}, {"--window", "2x3x4"}, {"--window", too_wide},
        {"--capture-frame", "-1"}, {"--capture-frame", "18446744073709551615"},
        {"--font", ""}, {"--capture", ""}, {"--unknown", "1"},
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i) {
        const char *args[] = {"demo", "--frames", "7", invalid[i].flag, invalid[i].value};
        SDL_ClearError();
        CHECK(ns_args_parse(invalid[i].value ? 5 : 4, args, &o) == NS_ERROR);
        CHECK(*SDL_GetError());
        CHECK(o.frames == UINT64_MAX);
    }
    CHECK(ns_args_parse(0, NULL, &o) == NS_OK);
    CHECK(ns_args_parse(1, NULL, &o) == NS_ERROR);
    CHECK(ns_args_parse(-1, NULL, &o) == NS_ERROR);
    CHECK(ns_args_parse(0, NULL, NULL) == NS_ERROR);
    return 0;
}

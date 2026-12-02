#include "internal.h"
#include <stdio.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "events:%d: %s (%s)\n", __LINE__, #test, SDL_GetError()); \
    goto done; \
} } while (0)

int test_events(void)
{
    ns_app app = {0};
    ns_frame frame;
    int result = 1;
    CHECK(SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "dummy", SDL_HINT_OVERRIDE));
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    app.window = SDL_CreateWindow("input test", 30, 20, SDL_WINDOW_HIDDEN);
    CHECK(app.window && ns_pump(&app, &frame));
    CHECK(frame.width == 30 && frame.height == 20 &&
          frame.logical_width == 30 && frame.logical_height == 20);

    SDL_WindowID id = SDL_GetWindowID(app.window);
    char burst[2049];
    memset(burst, 'x', sizeof(burst) - 1);
    burst[sizeof(burst) - 1] = 0;
    SDL_Event inputs[] = {
        { .window = { .type = SDL_EVENT_WINDOW_CLOSE_REQUESTED, .windowID = id + 1 } },
        { .key = { .type = SDL_EVENT_KEY_UP, .windowID = id + 1 } },
        { .key = { .type = SDL_EVENT_KEY_DOWN, .timestamp = 42, .windowID = id,
                   .key = SDLK_A, .mod = SDL_KMOD_SHIFT, .repeat = true } },
        { .edit = { .type = SDL_EVENT_TEXT_EDITING, .windowID = id, .text = "日本", .start = 1, .length = 1 } },
        { .text = { .type = SDL_EVENT_TEXT_INPUT, .windowID = id, .text = burst } },
        { .edit = { .type = SDL_EVENT_TEXT_EDITING, .windowID = id, .text = "" } },
        { .wheel = { .type = SDL_EVENT_MOUSE_WHEEL, .windowID = id, .x = 2, .y = -1,
                     .mouse_x = 3.5f, .mouse_y = 4, .direction = SDL_MOUSEWHEEL_FLIPPED } },
        { .button = { .type = SDL_EVENT_MOUSE_BUTTON_DOWN, .windowID = id, .button = SDL_BUTTON_LEFT } },
        { .window = { .type = SDL_EVENT_WINDOW_FOCUS_LOST, .windowID = id } },
    };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(*inputs); ++i) CHECK(SDL_PushEvent(&inputs[i]));
    for (int i = 0; i < 32; ++i) CHECK(SDL_PushEvent(&inputs[4]));
    CHECK(ns_pump(&app, &frame));
    const ns_event *e = frame.events;
    CHECK(frame.event_count == 40);
    CHECK(e[0].type == NS_KEY_DOWN && e[0].key == SDLK_A && e[0].mod == SDL_KMOD_SHIFT &&
          e[0].repeat && e[0].timestamp_ns == 42);
    CHECK(e[1].type == NS_COMPOSITION && e[1].start == 1 && e[1].length == 1 &&
          e[1].text.len == strlen("日本") && !memcmp(e[1].text.data, "日本", e[1].text.len));
    CHECK(e[2].type == NS_TEXT && e[2].text.len == sizeof(burst) - 1 &&
          !memcmp(e[2].text.data, burst, e[2].text.len));
    CHECK(e[3].type == NS_COMPOSITION && !e[3].text.len);
    CHECK(e[4].type == NS_WHEEL && e[4].x == 3.5f && e[4].y == 4 && e[4].dx == -2 && e[4].dy == 1);
    CHECK(e[5].type == NS_BUTTON_DOWN && e[6].type == NS_BUTTON_UP && e[7].type == NS_FOCUS_LOST);
    for (size_t i = 8; i < frame.event_count; ++i)
        CHECK(e[i].text.len == sizeof(burst) - 1 && !memcmp(e[i].text.data, burst, e[i].text.len));

    /* An unrelated queued notification cannot short-circuit a real refresh wait. */
    SDL_Event noise = { .type = SDL_EVENT_USER };
    CHECK(SDL_PushEvent(&noise));
    app.input.period_ns = 2 * SDL_NS_PER_MS;
    uint64_t deadline = SDL_GetTicksNS() + app.input.period_ns;
    app.input.target_ns = deadline;
    CHECK(ns_pump(&app, &frame) && !frame.event_count && SDL_GetTicksNS() >= deadline);
    /* Even with queued input, a long-overdue deadline is rebased, not incremented. */
    app.input.target_ns = 0;
    app.input.period_ns = 1;
    uint64_t before = SDL_GetTicksNS();
    CHECK(SDL_PushEvent(&inputs[2]) && ns_pump(&app, &frame));
    CHECK(frame.event_count == 1 && frame.events == e && app.input.target_ns >= before);

    /* An unchanged frame sleeps to its deadline, not the next refresh. */
    app.idle_wait = true;
    app.input.period_ns = SDL_NS_PER_MS;
    deadline = SDL_GetTicksNS() + 10 * SDL_NS_PER_MS;
    app.wake_ns = deadline;
    CHECK(SDL_PushEvent(&noise) && ns_pump(&app, &frame));
    CHECK(!frame.event_count && frame.now_ns >= deadline);
    /* A native input event still wakes an otherwise sleeping app. */
    app.wake_ns = 0;
    CHECK(SDL_PushEvent(&noise) && SDL_PushEvent(&inputs[2]) && ns_pump(&app, &frame));
    CHECK(frame.event_count == 1 && frame.events[0].key == SDLK_A);

    SDL_SetModState(SDL_KMOD_LCTRL);
    SDL_Event canonical[] = {
        {.key = {.type = SDL_EVENT_KEY_DOWN, .windowID = id, .key = SDLK_P, .mod = SDL_KMOD_RCTRL}},
        {.wheel = {.type = SDL_EVENT_MOUSE_WHEEL, .windowID = id, .y = -0.25f, .mouse_x = 4}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .windowID = id,
                    .timestamp = 100, .button = SDL_BUTTON_RIGHT, .clicks = 2, .x = 4, .y = 4}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_UP, .windowID = id,
                    .timestamp = 101, .button = SDL_BUTTON_RIGHT, .x = 4, .y = 4}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .windowID = id,
                    .timestamp = 200, .button = SDL_BUTTON_RIGHT, .clicks = 1, .x = 8, .y = 8}},
        {.window = {.type = SDL_EVENT_WINDOW_MOUSE_LEAVE, .windowID = id}},
    };
    for (size_t i = 0; i < sizeof canonical / sizeof *canonical; ++i)
        CHECK(SDL_PushEvent(&canonical[i]));
    CHECK(ns_pump(&app, &frame) && frame.event_count == 6);
    e = frame.events;
    CHECK(e[0].action == NS_ACTION_PREVIOUS && !e[0].scripted);
    CHECK(e[1].action == NS_ACTION_ZOOM_WHEEL && e[1].dy == -0.25f);
    CHECK(e[2].clicks == 1 && e[3].type == NS_BUTTON_UP);
    CHECK((e[2].mod & SDL_KMOD_RCTRL) != 0);
    CHECK(e[4].clicks == 2 && e[4].action == NS_ACTION_DOUBLE_CLICK);
    CHECK(e[5].type == NS_POINTER_LEFT);
    SDL_SetModState(SDL_KMOD_NONE);

    /* ns_app_wake wakes an idle ns_pump from another thread and invalidates last_draw_valid. */
    app.idle_wait = true;
    app.wake_ns = 0;
    app.last_draw_valid = true;
    CHECK(ns_app_wake(&app) == NS_OK);
    CHECK(ns_pump(&app, &frame) && !app.last_draw_valid);
    result = 0;
done:
    ns_events_free(&app);
    if (app.window) SDL_DestroyWindow(app.window);
    SDL_Quit();
    SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
    return result;
}

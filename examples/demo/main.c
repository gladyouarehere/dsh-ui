#include "nitrostack.h"
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    float x, y, vx, vy, size;
    ns_color color;
} ball;

static const ball initial[] = {
    {120, 140, 190, 150, 54, {0x7a, 0xb8, 0xf0, 255}},
    {420, 260, -140, 210, 72, {0x8a, 0xd8, 0xb4, 255}},
    {700, 180, 230, -170, 44, {0xd6, 0xb4, 0x62, 255}},
    {880, 420, -210, -120, 66, {0xc8, 0x8a, 0xd8, 255}},
    {260, 480, 160, -220, 38, {0xe8, 0x8a, 0x8a, 255}},
};

static void bounce(float *x, float *velocity, float limit, float dt)
{
    float next = *x + *velocity * dt;
    if (next < 0) *velocity = SDL_fabsf(*velocity);
    else if (next > limit) *velocity = -SDL_fabsf(*velocity);
    *x = SDL_clamp(next, 0, limit);
}

static ns_status draw_text(ns_app *app, float baseline, float em, const char *s, const ns_color *color)
{
    return ns_text_run(app, 24, baseline, (const uint8_t *)s, SDL_strlen(s), em, color);
}

int main(int argc, char **argv)
{
    if (ns_api_version() != NS_API_VERSION) {
        fputs("nitrostack ABI mismatch\n", stderr);
        return 1;
    }
    ns_app_options options;
    ns_app_options_init(&options);
    options.title = (ns_string){(const uint8_t *)"Nitrostack demo", 15};
    options.app_id = (ns_string){(const uint8_t *)"nitrostack-demo", 15};
    bool stationary = argc > 1 && strcmp(argv[1], "--static") == 0;
    if (stationary) { ++argv; --argc; }
    if (ns_args_parse(argc, (const char *const *)argv, &options) != NS_OK) {
        fprintf(stderr, "%s\nusage: nitrostack-demo [--static] [--frames N] [--window WxH] [--capture PATH] [--capture-frame M] [--font PATH] [--script SPEC]\n", ns_last_error(NULL));
        return 2;
    }
    ns_app *app = ns_app_create(&options);
    if (!app) {
        fprintf(stderr, "nitrostack-demo: %s\n", ns_last_error(NULL));
        return 1;
    }
    uint64_t frames = 0;
    uint64_t previous_ns = 0;
    ball balls[SDL_arraysize(initial)];
    SDL_memcpy(balls, initial, sizeof balls);
    ns_spring scroll;
    if (ns_spring_init(&scroll, 0, 6.0f) != NS_OK) {
        fprintf(stderr, "nitrostack-demo: %s\n", ns_last_error(app));
        ns_app_destroy(app);
        return 1;
    }
    int result = 0;
    while (!options.frames || frames < options.frames) {
        ns_frame frame;
        if (ns_frame_begin(app, &frame) != NS_OK) goto failed;
        uint64_t now = frame.now_ns;
        uint64_t period = frame.refresh_period_ns ? frame.refresh_period_ns : SDL_NS_PER_SECOND / 60;
        float dt = previous_ns ? SDL_min((now - previous_ns) / 1e9f, 0.1f) : 0;
        previous_ns = now;
        for (size_t i = 0; i < frame.event_count; ++i) {
            const ns_event *event = &frame.events[i];
            if (event->type == NS_QUIT || (event->type == NS_KEY_DOWN && event->key == SDLK_ESCAPE)) goto done;
            if (event->type == NS_WHEEL) {
                if (ns_spring_at_rest(&scroll)) dt = SDL_min(dt, period / 1e9f);
                if (ns_spring_retarget(&scroll, SDL_clamp(scroll.target - 32 * event->dy, -200, 200)) != NS_OK)
                    goto failed;
            }
        }
        ns_spring_step(&scroll, dt);
        if (!ns_spring_at_rest(&scroll) && ns_frame_wake_at(app, now + period) != NS_OK) goto failed;
        for (size_t i = 0; i < SDL_arraysize(balls); ++i) {
            ball *b = &balls[i];
            if (!stationary) {
                bounce(&b->x, &b->vx, SDL_max(0.0f, frame.width - b->size), dt);
                bounce(&b->y, &b->vy, SDL_max(0.0f, frame.height - b->size), dt);
            }
            if (ns_quad(app, &(ns_rect){b->x, b->y - scroll.value, b->size, b->size}, &b->color) != NS_OK)
                goto failed;
        }
        char status[96];
        SDL_snprintf(status, sizeof status, "frame %" PRIu64 "  %ux%u  %.1f fps",
                     frames, frame.width, frame.height, dt > 0 ? (double)(1.0f / dt) : 0.0);
        if (draw_text(app, 36, 16, "nitro framework", &(ns_color){0xe8, 0xe8, 0xec, 255}) != NS_OK ||
            ns_stats_overlay_begin(app) != NS_OK ||
            draw_text(app, 60, 16, status, &(ns_color){0x78, 0x82, 0x91, 255}) != NS_OK ||
            ns_stats_overlay_end(app) != NS_OK)
            goto failed;
        uint64_t submitted;
        if (ns_frame_end(app, &submitted) != NS_OK) goto failed;
        if (submitted) ++frames;
    }
    goto done;
failed:
    fprintf(stderr, "nitrostack-demo: %s\n", ns_last_error(app));
    result = 1;
done: {
    ns_stats stats;
    if (ns_app_stats(app, &stats) == NS_OK)
        fprintf(stderr, "demo frames=%" PRIu64 " frame_ms p50/p99=%.3f/%.3f"
                        " input_to_submit_ms p50/p99=%.3f/%.3f idle_frames=%" PRIu64
                        " draws_skipped=%" PRIu64 "\n",
                stats.presented_frames, stats.frame_p50_ns / 1e6, stats.frame_p99_ns / 1e6,
                stats.input_submit_p50_ns / 1e6, stats.input_submit_p99_ns / 1e6,
                stats.idle_frames, stats.draws_skipped);
    ns_app_destroy(app);
}
    return result;
}

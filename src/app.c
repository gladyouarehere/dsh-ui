#include "internal.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

uint32_t ns_api_version(void) { return NS_API_VERSION; }

void ns_app_options_init(ns_app_options *options)
{
    if (options) *options = (ns_app_options){
        .title = {(const uint8_t *)"Nitrostack", 10},
        .app_id = {(const uint8_t *)"nitrostack", 10},
        .width = 1280, .height = 800, .frames_in_flight = 1,
        .capture_frame = UINT64_MAX
    };
}

const char *ns_last_error(const ns_app *app)
{
    (void)app;
    return SDL_GetError();
}

static char *as_c_string(const ns_string *s)
{
    if (!s->data || !s->len || s->len == SIZE_MAX || memchr(s->data, 0, s->len)) {
        SDL_SetError("Expected nonempty text without embedded NUL");
        return NULL;
    }
    char *copy = malloc(s->len + 1);
    if (!copy) { SDL_OutOfMemory(); return NULL; }
    memcpy(copy, s->data, s->len);
    copy[s->len] = 0;
    return copy;
}

void ns_app_destroy(ns_app *app)
{
    if (!app) return;
    ns_images_invalidate(app);
    ns_meshes_invalidate(app);
    ns_events_free(app);
    ns_script_free(&app->script);
    ns_quads_destroy(app);
    free(app->batch);
    ns_font_destroy(app->font);
    if (app->claimed) SDL_ReleaseWindowFromGPUDevice(app->device, app->window);
    if (app->device) SDL_DestroyGPUDevice(app->device);
    if (app->window) SDL_DestroyWindow(app->window);
    if (app->video) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    SDL_free(app->loaded_font);
    free(app->capture_path);
    free(app);
}

ns_app *ns_app_create_color(const ns_app_options *opts, const ns_color_options *color)
{
    if (!opts || !opts->width || !opts->height || opts->width > INT_MAX ||
        opts->height > INT_MAX || opts->frames_in_flight < 1 || opts->frames_in_flight > 3 ||
        (opts->capture_frame != UINT64_MAX && (!opts->capture_path.len ||
         (opts->frames && opts->capture_frame >= opts->frames)))) {
        SDL_SetError("Invalid window, frames-in-flight or capture options");
        return NULL;
    }
    ns_color_options chosen;
    ns_color_options_init(&chosen);
    if (color) {
        if (ns_color_options_check(color) != NS_OK) return NULL;
        chosen = *color;
    }
    ns_app *app = calloc(1, sizeof *app);
    if (!app) { SDL_OutOfMemory(); return NULL; }
    app->batch = malloc(sizeof *app->batch);
    if (!app->batch) {
        free(app);
        SDL_OutOfMemory();
        return NULL;
    }
    char *id = NULL, *title = NULL, *font_path = NULL;
    if (!(title = as_c_string(&opts->title)) || !(id = as_c_string(&opts->app_id))) goto failed;
    if (opts->capture_path.len && !(app->capture_path = as_c_string(&opts->capture_path))) goto failed;
    app->capture_frame = opts->capture_frame == UINT64_MAX ?
        (opts->frames ? opts->frames - 1 : 0) : opts->capture_frame;
    app->frame_limit = opts->frames;
    if (!ns_script_init(&app->script, &opts->script)) goto failed;
    const uint8_t *font_bytes = ns_font_data;
    size_t font_len = ns_font_size;
    if (opts->font_path.len) {
        if (!(font_path = as_c_string(&opts->font_path))) goto failed;
        app->loaded_font = SDL_LoadFile(font_path, &font_len);
        if (!app->loaded_font) goto failed;
        font_bytes = app->loaded_font;
    }
    app->font = ns_font_create(font_bytes, font_len);
    if (!app->font) goto failed;
    app->text_sharpen = 0.4f;
    if (!SDL_SetAppMetadata(title, NULL, id)) goto failed;
#ifdef __linux__
    SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "wayland,x11", SDL_HINT_DEFAULT);
#endif
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) goto failed;
    app->video = true;
    (void)ns_wake_event_type();
    app->window = SDL_CreateWindow(title, (int)opts->width, (int)opts->height,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!app->window || !SDL_StartTextInput(app->window)) goto failed;
#ifdef NDEBUG
    const bool debug = false;
#else
    const bool debug = true;
#endif
    app->device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debug, NULL);
    if (!app->device || !SDL_ClaimWindowForGPUDevice(app->device, app->window)) goto failed;
    app->claimed = true;
    SDL_GPUPresentMode mode = SDL_WindowSupportsGPUPresentMode(app->device, app->window,
        SDL_GPU_PRESENTMODE_MAILBOX) ? SDL_GPU_PRESENTMODE_MAILBOX : SDL_GPU_PRESENTMODE_VSYNC;
    uint32_t hdr = 0;
    bool hdr_supported = SDL_WindowSupportsGPUSwapchainComposition(app->device, app->window,
        SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR);
    if (ns_color_negotiate(chosen.hdr, hdr_supported, &hdr) != NS_OK) goto failed;
    SDL_GPUSwapchainComposition composition = hdr ?
        SDL_GPU_SWAPCHAINCOMPOSITION_HDR_EXTENDED_LINEAR : SDL_GPU_SWAPCHAINCOMPOSITION_SDR_LINEAR;
    if (!SDL_SetGPUSwapchainParameters(app->device, app->window, composition, mode) ||
        !SDL_SetGPUAllowedFramesInFlight(app->device, opts->frames_in_flight)) goto failed;
    if (!ns_quads_create(app)) goto failed;
    ns_color_options active = chosen;
    active.hdr = hdr;
    app->color.hdr = hdr;
    app->color.composition = (uint32_t)composition;
    app->color.sdr_white_nits = chosen.sdr_white_nits ? chosen.sdr_white_nits : NS_SDR_WHITE_DEFAULT_NITS;
    app->color.luminance_scale = ns_color_luminance_scale(hdr, app->color.sdr_white_nits);
    if (ns_color_clear_linear(&active, hdr, app->color.clear_linear) != NS_OK) goto failed;
    app->clear = (SDL_FColor){app->color.clear_linear[0], app->color.clear_linear[1],
        app->color.clear_linear[2], app->color.clear_linear[3]};
    free(id); free(title); free(font_path);
    return app;
failed: {
        char error[1024];
        SDL_strlcpy(error, SDL_GetError(), sizeof error);
        free(id); free(title); free(font_path);
        ns_app_destroy(app);
        SDL_SetError("%s", error);
        return NULL;
    }
}

ns_app *ns_app_create(const ns_app_options *opts)
{
    return ns_app_create_color(opts, NULL);
}

ns_status ns_frame_begin(ns_app *app, ns_frame *frame)
{
    if (!app || !frame || app->in_frame) {
        SDL_SetError("Expected a new frame");
        return NS_ERROR;
    }
    if (!ns_pump(app, frame)) return NS_ERROR;
    app->wake_ns = 0;
    app->overlay = NS_OVERLAY_NONE;
    app->overlay_from = app->overlay_to = 0;
    app->input_start_ns = 0;
    for (size_t i = 0; i < frame->event_count; ++i) {
        if (frame->events[i].type >= NS_KEY_DOWN && frame->events[i].type <= NS_WHEEL) {
            app->input_start_ns = frame->now_ns;
            break;
        }
    }
    ns_batch_reset(app->batch);
    app->in_frame = true;
    return NS_OK;
}

ns_status ns_frame_wake_at(ns_app *app, uint64_t deadline_ns)
{
    if (!app || !app->in_frame || !deadline_ns) {
        SDL_SetError("Expected a nonzero wake deadline inside a frame");
        return NS_ERROR;
    }
    if (!app->wake_ns || deadline_ns < app->wake_ns) app->wake_ns = deadline_ns;
    return NS_OK;
}

void ns_frame_abort(ns_app *app)
{
    if (!app || !app->in_frame) return;
    app->in_frame = false;
    app->overlay = NS_OVERLAY_NONE;
    app->overlay_from = app->overlay_to = 0;
    app->wake_ns = 0;
    ns_batch_reset(app->batch);
    ns_images_release_pending(app);
    ns_meshes_release_pending(app);
    app->last_draw_valid = false;
    app->idle_wait = true;
    app->previous_submit_ns = 0;
    ++app->draws_skipped;
}

ns_status ns_window_set_title(ns_app *app, const uint8_t *utf8, size_t len)
{
    if (!app || !app->window) {
        SDL_SetError("Expected an initialized app");
        return NS_ERROR;
    }
    const ns_string s = {utf8, len};
    char *copy = as_c_string(&s);
    if (!copy) return NS_ERROR;
    bool ok = SDL_SetWindowTitle(app->window, copy);
    free(copy);
    return ok ? NS_OK : NS_ERROR;
}

ns_status ns_stats_overlay_begin(ns_app *app)
{
    if (!app || !app->in_frame || app->overlay != NS_OVERLAY_NONE) {
        SDL_SetError("Expected at most one stats overlay inside a frame");
        return NS_ERROR;
    }
    app->overlay_from = app->batch->quad_count;
    app->overlay = NS_OVERLAY_OPEN;
    return NS_OK;
}

ns_status ns_stats_overlay_end(ns_app *app)
{
    if (!app || !app->in_frame || app->overlay != NS_OVERLAY_OPEN) {
        SDL_SetError("No open stats overlay to end");
        return NS_ERROR;
    }
    app->overlay_to = app->batch->quad_count;
    app->overlay = NS_OVERLAY_CLOSED;
    return NS_OK;
}

static void record(ns_timing *timing, uint64_t time_ns)
{
    timing->samples[timing->next] = time_ns;
    timing->next = (timing->next + 1) % NS_STATS_WINDOW;
    if (timing->count < NS_STATS_WINDOW) ++timing->count;
}

ns_status ns_frame_end(ns_app *app, uint64_t *submitted_ns)
{
    if (submitted_ns) *submitted_ns = 0;
    if (!app || !app->in_frame) {
        SDL_SetError("Cannot present without beginning a frame");
        return NS_ERROR;
    }
    if (app->overlay == NS_OVERLAY_OPEN) {
        SDL_SetError("End the stats overlay before ending the frame");
        return NS_ERROR;
    }
    app->in_frame = false;
    bool capture_pending = app->capture_path && app->present_count <= app->capture_frame;
    bool forced = app->frame_limit || capture_pending || ns_script_pending(&app->script);
    uint64_t fingerprint = app->frame_limit ? 0 :
        ns_batch_fingerprint(app->batch, app->overlay_from, app->overlay_to);
    if (!app->frame_limit) {
        uint64_t mesh_fp = ns_mesh_fingerprint(app);
        if (mesh_fp) fingerprint = (fingerprint ^ mesh_fp) * UINT64_C(1099511628211);
    }
    bool unchanged = app->last_draw_valid && app->last_fingerprint == fingerprint;
    app->idle_wait = app->unavailable || (!forced && unchanged);
    bool presented = false;
    bool present_ok = app->idle_wait ||
        ns_present(app, capture_pending && app->present_count == app->capture_frame, &presented);
    ns_images_release_pending(app);
    ns_meshes_release_pending(app);
    if (!present_ok) return NS_ERROR;
    if (!presented) {
        ++app->draws_skipped;
        if (!app->unavailable && app->idle_wait) ++app->idle_frames;
        else app->last_draw_valid = false;
        app->previous_submit_ns = 0;
        return NS_OK;
    }

    ++app->present_count;
    app->last_draw_valid = true;
    app->last_fingerprint = fingerprint;
    if (app->script_emitted) {
        ns_script_advance(&app->script);
        app->script_emitted = false;
    }
    if (app->previous_submit_ns) record(&app->frame_times, app->submitted_ns - app->previous_submit_ns);
    app->previous_submit_ns = app->submitted_ns;
    if (app->input_start_ns) record(&app->input_times, app->submitted_ns - app->input_start_ns);
    if (submitted_ns) *submitted_ns = app->submitted_ns;
    return NS_OK;
}

static int compare_time(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void percentiles(const ns_timing *timing, uint64_t *p50, uint64_t *p99)
{
    if (!timing->count) { *p50 = *p99 = 0; return; }
    uint64_t sorted[NS_STATS_WINDOW];
    unsigned n = timing->count;
    memcpy(sorted, timing->samples, n * sizeof sorted[0]);
    SDL_qsort(sorted, n, sizeof sorted[0], compare_time);
    *p50 = sorted[(50 * n + 99) / 100 - 1];
    *p99 = sorted[(99 * n + 99) / 100 - 1];
}

ns_status ns_app_stats(const ns_app *app, ns_stats *stats)
{
    if (!app || !stats) {
        SDL_SetError("Expected an app and stats output");
        return NS_ERROR;
    }
    *stats = (ns_stats){
        .presented_frames = app->present_count, .idle_frames = app->idle_frames,
        .draws_skipped = app->draws_skipped,
    };
    percentiles(&app->frame_times, &stats->frame_p50_ns, &stats->frame_p99_ns);
    percentiles(&app->input_times, &stats->input_submit_p50_ns, &stats->input_submit_p99_ns);
    return NS_OK;
}

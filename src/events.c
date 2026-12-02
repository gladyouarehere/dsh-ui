#include "internal.h"
#include <limits.h>
#include <string.h>

#define NS_WAKE_CODE 0x4E53574B /* "NSWK" */
static SDL_AtomicInt g_wake_event;

uint32_t ns_wake_event_type(void)
{
    int t = SDL_GetAtomicInt(&g_wake_event);
    if (t > 0) return (uint32_t)t;
    uint32_t reg = SDL_RegisterEvents(1);
    if (reg == UINT32_MAX || reg == 0) return UINT32_MAX;
    if (SDL_CompareAndSwapAtomicInt(&g_wake_event, 0, (int)reg)) return reg;
    return (uint32_t)SDL_GetAtomicInt(&g_wake_event);
}

ns_status ns_app_wake(ns_app *app)
{
    if (!app) {
        SDL_SetError("Expected an app to wake");
        return NS_ERROR;
    }
    uint32_t type = ns_wake_event_type();
    if (type == UINT32_MAX) {
        SDL_SetError("Could not register wake event");
        return NS_ERROR;
    }
    SDL_SetAtomicInt(&app->wake_requested, 1);
    if (SDL_CompareAndSwapAtomicInt(&app->wake_queued, 0, 1)) {
        SDL_Event ev;
        SDL_zero(ev);
        ev.user.type = type;
        ev.user.code = NS_WAKE_CODE;
        ev.user.data1 = app;
        if (!SDL_PushEvent(&ev)) {
            SDL_SetAtomicInt(&app->wake_queued, 0);
            return NS_ERROR;
        }
    }
    return NS_OK;
}

static void *grow(void *ptr, size_t *capacity, size_t need, size_t stride)
{
    size_t max = SIZE_MAX / stride;
    if (need > max) {
        SDL_OutOfMemory();
        return NULL;
    }
    size_t n = *capacity ? *capacity : 16;
    while (n < need) n = n > max / 2 ? need : 2 * n;
    ptr = SDL_realloc(ptr, n * stride);
    if (ptr) *capacity = n;
    else SDL_OutOfMemory();
    return ptr;
}

static bool append(ns_event_buffer *b, const ns_event *event)
{
    if (b->count == b->capacity) {
        ns_event *p = grow(b->events, &b->capacity, b->count + 1, sizeof(*p));
        if (!p) return false;
        b->events = p;
    }
    ns_event *queued = &b->events[b->count++];
    *queued = *event;
    ns_translate_action(&b->click[queued->scripted != 0], queued);
    return true;
}

static bool copy_text(ns_event_buffer *b, ns_string *text, const char *src)
{
    size_t len = strlen(src);
    if (!len) return true;
    if (len > SIZE_MAX - b->used) return SDL_OutOfMemory();
    if (b->used + len > b->text_capacity) {
        uint8_t *p = grow(b->text, &b->text_capacity, b->used + len, 1);
        if (!p) return false;
        b->text = p;
        /* Rebuild slices from lengths; realloc invalidates every old pointer. */
        size_t offset = 0;
        for (size_t i = 0; i < b->count; ++i) {
            ns_string *s = &b->events[i].text;
            if (s->len) {
                s->data = p + offset;
                offset += s->len;
            }
        }
    }
    memcpy(b->text + b->used, src, len);
    *text = (ns_string){ b->text + b->used, len };
    b->used += len;
    return true;
}

static void refresh_period(ns_app *app)
{
    SDL_DisplayID id = SDL_GetDisplayForWindow(app->window);
    const SDL_DisplayMode *mode = id ? SDL_GetCurrentDisplayMode(id) : NULL;
    double hz = mode ? mode->refresh_rate : 60.0;
    uint64_t period = hz > 1 && hz <= 1000 ? (uint64_t)(1e9 / hz) : 0;
    if (app->input.period_ns != period) {
        app->input.period_ns = period;
        app->input.target_ns = SDL_GetTicksNS();
    }
}

static bool cancel_drag(ns_event_buffer *b, float x, float y, uint64_t ns)
{
    b->left_down = false;
    return append(b, &(ns_event){ .type = NS_BUTTON_UP, .button = SDL_BUTTON_LEFT,
                                  .x = x, .y = y, .timestamp_ns = ns, .cancelled = 1 });
}

static bool translate(ns_app *app, const SDL_Event *ev, bool script_resize)
{
    ns_event_buffer *b = &app->input;
    ns_event e = { .timestamp_ns = ev->common.timestamp };
    if (ev->type >= SDL_EVENT_WINDOW_FIRST && ev->type <= SDL_EVENT_WINDOW_LAST &&
        ev->window.windowID != b->window_id) return true;
    uint32_t wake_type = (uint32_t)SDL_GetAtomicInt(&g_wake_event);
    if (wake_type && ev->type == wake_type &&
        ev->user.code == NS_WAKE_CODE && ev->user.data1 == app) {
        SDL_SetAtomicInt(&app->wake_queued, 0);
        b->woken = true;
        return true;
    }
    switch (ev->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (ev->key.windowID != b->window_id) return true;
        e.type = ev->type == SDL_EVENT_KEY_DOWN ? NS_KEY_DOWN : NS_KEY_UP;
        e.key = ev->key.key;
        e.mod = ev->key.mod;
        b->mod = e.mod;
        e.repeat = ev->key.repeat;
        break;
    case SDL_EVENT_TEXT_INPUT:
        if (ev->text.windowID != b->window_id || !ev->text.text) return true;
        e.type = NS_TEXT;
        if (!copy_text(b, &e.text, ev->text.text)) return false;
        break;
    case SDL_EVENT_TEXT_EDITING:
        if (ev->edit.windowID != b->window_id || !ev->edit.text) return true;
        e.type = NS_COMPOSITION;
        e.start = ev->edit.start;
        e.length = ev->edit.length;
        if (!copy_text(b, &e.text, ev->edit.text)) return false;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ev->button.windowID != b->window_id) return true;
        e.type = ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN ? NS_BUTTON_DOWN : NS_BUTTON_UP;
        e.mod = b->mod;
        e.button = ev->button.button;
        e.x = ev->button.x;
        e.y = ev->button.y;
        if (e.button == SDL_BUTTON_LEFT) {
            /* Only a real release, never cancellation, supplies a final drag point. */
            if (b->left_down && e.type == NS_BUTTON_UP &&
                !append(b, &(ns_event){ .type = NS_MOTION, .mod = b->mod, .x = e.x, .y = e.y,
                                        .timestamp_ns = e.timestamp_ns })) return false;
            b->left_down = e.type == NS_BUTTON_DOWN;
            b->drag_x = e.x;
            b->drag_y = e.y;
        }
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (ev->motion.windowID != b->window_id) return true;
        e.type = NS_MOTION;
        e.mod = b->mod;
        e.x = ev->motion.x;
        e.y = ev->motion.y;
        e.dx = ev->motion.xrel;
        e.dy = ev->motion.yrel;
        if (b->left_down && !(ev->motion.state & SDL_BUTTON_LMASK) &&
            !cancel_drag(b, e.x, e.y, e.timestamp_ns)) return false;
        b->drag_x = e.x;
        b->drag_y = e.y;
        break;
    case SDL_EVENT_MOUSE_WHEEL: {
        if (ev->wheel.windowID != b->window_id || (!ev->wheel.x && !ev->wheel.y)) return true;
        float sign = ev->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        e.type = NS_WHEEL;
        e.mod = b->mod;
        e.x = ev->wheel.mouse_x;
        e.y = ev->wheel.mouse_y;
        e.dx = ev->wheel.x * sign;
        e.dy = ev->wheel.y * sign;
        break;
    }
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        b->surface_invalidated = true;
        e.type = NS_RESIZE;
        e.scripted = script_resize;
        break;
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_RESTORED:
    case SDL_EVENT_WINDOW_MAXIMIZED:
    case SDL_EVENT_WINDOW_MINIMIZED:
    case SDL_EVENT_WINDOW_HIDDEN:
        b->surface_invalidated = true;
        return true;
    case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
    case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        if (ev->display.displayID != SDL_GetDisplayForWindow(app->window)) return true;
        /* fall through */
    case SDL_EVENT_WINDOW_SHOWN:
    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        b->surface_invalidated = true;
        e.type = NS_DISPLAY_CHANGED;
        refresh_period(app);
        break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED:
        e.type = NS_FOCUS_GAINED;
        b->mod = SDL_GetModState();
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (b->left_down && !cancel_drag(b, b->drag_x, b->drag_y, e.timestamp_ns)) return false;
        e.type = NS_FOCUS_LOST;
        b->mod = 0;
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        e.type = NS_POINTER_LEFT;
        break;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
    case SDL_EVENT_QUIT:
        e.type = NS_QUIT;
        break;
    default:
        return true;
    }
    return append(b, &e);
}

static bool wait_for_frame(ns_app *app)
{
    ns_event_buffer *b = &app->input;
    uint64_t now = SDL_GetTicksNS(), deadline = app->wake_ns;
    bool locked = !app->idle_wait && (app->frame_limit || ns_script_pending(&app->script));
    if (!app->idle_wait) {
        if (!b->period_ns) return true;
        if (now >= b->target_ns) {
            if (now - b->target_ns > b->period_ns) b->target_ns = now;
            b->target_ns += b->period_ns;
        }
        if (locked || !deadline || b->target_ns < deadline) deadline = b->target_ns;
    }
    if (!locked && SDL_GetAtomicInt(&app->wake_requested)) return true;
    /* Uninteresting compositor events must not short-circuit pacing or idle waits. */
    while (!deadline || now < deadline) {
        SDL_Event ev;
        if (!deadline) {
            if (!SDL_WaitEvent(&ev)) return false;
        } else {
            uint64_t ns = deadline - now;
            uint64_t ms = ns / SDL_NS_PER_MS + (ns % SDL_NS_PER_MS != 0);
            if (!SDL_WaitEventTimeout(&ev, (int)SDL_min(ms, INT_MAX))) {
                now = SDL_GetTicksNS();
                continue;
            }
        }
        if (!translate(app, &ev, false)) return false;
        if (b->count && b->events[b->count - 1].type == NS_QUIT) break;
        if (!locked && (b->count || b->surface_invalidated || b->woken)) break;
        now = SDL_GetTicksNS();
    }
    return true;
}

static bool drain(ns_app *app, bool script_resize)
{
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        if (!translate(app, &ev, script_resize)) return false;
    }
    return true;
}

static bool script_input(ns_app *app)
{
    ns_event e;
    int w, h;
    if (app->unavailable || app->script_emitted ||
        !ns_script_peek(&app->script, &e, &w, &h)) return true;
    if (e.type == NS_RESIZE) {
        if (!SDL_SetWindowSize(app->window, w, h) || !SDL_SyncWindow(app->window) ||
            !drain(app, true)) return false;
    } else if (e.type) {
        e.timestamp_ns = SDL_GetTicksNS();
        e.scripted = 1;
        if (!append(&app->input, &e)) return false;
    }
    /* Do not replay an action if a swapchain acquire returns no drawable. */
    app->script_emitted = true;
    return true;
}

bool ns_pump(ns_app *app, ns_frame *frame)
{
    ns_event_buffer *b = &app->input;
    b->count = b->used = 0;
    b->surface_invalidated = false;
    b->woken = false;
    if (!b->window_id) {
        b->window_id = SDL_GetWindowID(app->window);
        if (!b->window_id) return false;
        b->mod = SDL_GetModState();
        refresh_period(app);
    } else if (!wait_for_frame(app)) return false;
    bool was_woken = SDL_SetAtomicInt(&app->wake_requested, 0) != 0;
    if (!drain(app, false)) return false;
    if (was_woken || b->woken) app->last_draw_valid = false;
    if (b->left_down && SDL_GetMouseFocus() == app->window) {
        float x, y;
        if (!(SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK)) {
            if (!cancel_drag(b, x, y, SDL_GetTicksNS())) return false;
        } else if (x != b->drag_x || y != b->drag_y) {
            if (!append(b, &(ns_event){ .type = NS_MOTION, .x = x, .y = y,
                                        .dx = x - b->drag_x, .dy = y - b->drag_y,
                                        .timestamp_ns = SDL_GetTicksNS() })) return false;
            b->drag_x = x;
            b->drag_y = y;
        }
    }
    app->unavailable = (SDL_GetWindowFlags(app->window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) != 0;
    if (!script_input(app)) return false;
    int w, h, logical_w, logical_h;
    if (!SDL_GetWindowSizeInPixels(app->window, &w, &h) ||
        !SDL_GetWindowSize(app->window, &logical_w, &logical_h)) return false;
    if (b->surface_invalidated || app->width != (uint32_t)w || app->height != (uint32_t)h)
        app->last_draw_valid = false;
    app->width = (uint32_t)w;
    app->height = (uint32_t)h;
    app->unavailable |= w <= 0 || h <= 0;
    *frame = (ns_frame){ .events = b->events, .event_count = b->count,
                         .width = app->width, .height = app->height,
                         .logical_width = (uint32_t)logical_w, .logical_height = (uint32_t)logical_h,
                         .now_ns = SDL_GetTicksNS(), .refresh_period_ns = b->period_ns };
    return true;
}

void ns_events_free(ns_app *app)
{
    SDL_free(app->input.events);
    SDL_free(app->input.text);
    app->input = (ns_event_buffer){0};
}

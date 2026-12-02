#ifndef NS_EVENTS_H
#define NS_EVENTS_H
#include "nitrostack.h"
#include <stdbool.h>

typedef struct {
    uint64_t ns;
    uint32_t button;
    float x, y;
} ns_click_state;

void ns_translate_action(ns_click_state *click, ns_event *event);

typedef struct {
    ns_event *events;
    size_t count, capacity;
    uint8_t *text;
    size_t used, text_capacity;
    uint64_t target_ns, period_ns;
    uint32_t window_id, mod;
    bool left_down, surface_invalidated, woken;
    float drag_x, drag_y;
    ns_click_state click[2]; /* separate native and scripted press history */
} ns_event_buffer;
#endif

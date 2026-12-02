#include "internal.h"
#include <math.h>

static bool contains(const ns_rect *r, const ns_event *e)
{
    return e->x >= r->x && e->x < r->x + r->w &&
           e->y >= r->y && e->y < r->y + r->h;
}

static const ns_rect *find_pane(const ns_pane *panes, size_t count, uint32_t id)
{
    if (id) for (size_t i = 0; i < count; ++i)
        if (panes[i].id == id) return &panes[i].rect;
    return NULL;
}

static void select_pane(ns_app *app, uint32_t pane)
{
    app->focused_pane = pane;
    app->text_entry = app->preedit = false;
}

ns_status ns_focus_set(ns_app *app, uint32_t pane)
{
    if (!app) return SDL_InvalidParamError("app"), NS_ERROR;
    if (!app->drag_button) select_pane(app, pane);
    return NS_OK;
}

uint32_t ns_focus_get(const ns_app *app)
{
    return app ? app->focused_pane : 0;
}

ns_status ns_focus_text(ns_app *app, uint32_t active)
{
    if (!app || (active && !app->focused_pane))
        return SDL_SetError("Text entry needs a focused pane"), NS_ERROR;
    app->text_entry = active != 0;
    if (!active) app->preedit = false;
    return NS_OK;
}

ns_status ns_focus_drag(ns_app *app, uint32_t button)
{
    if (!app || (button && app->drag_button))
        return SDL_SetError("Cannot start pane capture"), NS_ERROR;
    app->drag_button = button;
    app->drag_pane = button ? app->focused_pane : 0;
    return NS_OK;
}

ns_status ns_focus_route(ns_app *app, const ns_event *e, const ns_pane *panes,
                         size_t count, const ns_rect *overlay, ns_route *out)
{
    if (!app || !e || (!panes && count) || !out)
        return SDL_SetError("Invalid focus routing arguments"), NS_ERROR;
    bool motion = e->type == NS_MOTION, press = e->type == NS_BUTTON_DOWN;
    bool release = e->type == NS_BUTTON_UP, wheel = e->type == NS_WHEEL;
    bool moved = motion && (!app->pointer_known || app->pointer_x != e->x || app->pointer_y != e->y);
    if (motion || press || (release && !e->cancelled)) {
        app->pointer_known = true;
        app->pointer_x = e->x;
        app->pointer_y = e->y;
    }
    bool dragging = app->drag_button != 0;
    bool dropped = release && dragging && app->drag_button == e->button;
    uint32_t captured = app->drag_pane;
    if (dropped || e->type == NS_FOCUS_LOST) ns_focus_drag(app, 0);
    if (e->type == NS_FOCUS_LOST) app->preedit = false;
    if (e->type == NS_POINTER_LEFT) app->pointer_known = false;
    if (overlay) {
        app->preedit = false;
        *out = (ns_route){ .target = NS_ROUTE_OVERLAY, .outside = press && !contains(overlay, e) };
        return NS_OK;
    }

    uint32_t hit = 0;
    if (motion || press || release || wheel) for (size_t i = 0; i < count; ++i) {
        if (panes[i].id && contains(&panes[i].rect, e)) { hit = panes[i].id; break; }
    }
    if ((press && !dragging) || (moved && !dragging && !app->text_entry) ||
        (dropped && !e->cancelled)) {
        if (hit && hit != app->focused_pane) select_pane(app, hit);
        else if (press && !hit) ns_focus_text(app, 0);
    }
    if (e->type == NS_COMPOSITION && app->text_entry) app->preedit = e->text.len != 0;
    if (!app->preedit && (e->action == NS_ACTION_ACCEPT || e->action == NS_ACTION_CANCEL))
        ns_focus_text(app, 0);

    uint32_t recipient = app->focused_pane;
    if (wheel) recipient = hit;
    else if (dragging && (motion || press || release)) recipient = captured;
    if (recipient != hit && !find_pane(panes, count, recipient)) recipient = 0;
    *out = (ns_route){ .target = recipient ? NS_ROUTE_PANE : NS_ROUTE_APP, .pane = recipient };
    return NS_OK;
}

ns_status ns_focus_draw(ns_app *app, const ns_pane *panes, size_t count, float sx, float sy)
{
    if (!app || !app->in_frame || (!panes && count) || !isfinite(sx) || !isfinite(sy) ||
        sx <= 0 || sy <= 0) return SDL_SetError("Invalid focus draw arguments"), NS_ERROR;
    const ns_rect *r = find_pane(panes, count, app->focused_pane);
    if (!r) return NS_OK;
    const float pad = NS_PANE_FOCUS_PAD_PX, t = NS_PANE_FOCUS_PX;
    float x = SDL_max(0, r->x * sx - pad), y = SDL_max(0, r->y * sy - pad);
    float w = SDL_min(app->width, (r->x + r->w) * sx + pad) - x;
    float h = SDL_min(app->height, (r->y + r->h) * sy + pad) - y;
    if (w < 2 * t || h < 2 * t) return NS_OK;
    ns_color color;
    ns_theme_color(NS_THEME_FOCUS, &color);
    const ns_rect sides[] = {
        { x, y, w, t }, { x, y + h - t, w, t },
        { x, y + t, t, h - 2 * t }, { x + w - t, y + t, t, h - 2 * t },
    };
    for (size_t i = 0; i < sizeof sides / sizeof *sides; ++i)
        if (ns_quad(app, &sides[i], &color) != NS_OK) return NS_ERROR;
    return NS_OK;
}

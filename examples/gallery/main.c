#include "nitrostack.h"
#include <SDL3/SDL.h>
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

enum { PALETTE, FOCUS, OVERLAY, WIDGET_FIRST };
enum { LEFT = 1, RIGHT };

typedef struct { const char *name, *title, *hint; } scene_desc;
static const scene_desc scenes[] = {
    {"palette", "01 / Theme palette", "Shared sRGB tokens for chrome, document and syntax."},
    {"focus", "02 / Pane focus", "Move to focus. Type to pin. Enter releases text focus; Tab switches panes."},
    {"overlay", "03 / Overlay routing", "O opens the overlay. An outside click or Escape dismisses it without reaching a pane."},
};

static const char *const token_names[] = {
    [NS_THEME_BACKGROUND] = "Background", [NS_THEME_SURFACE] = "Surface",
    [NS_THEME_BORDER] = "Border", [NS_THEME_TEXT] = "Text",
    [NS_THEME_TEXT_MUTED] = "Muted text", [NS_THEME_ACCENT] = "Accent",
    [NS_THEME_SELECTION] = "Selection", [NS_THEME_HOVER] = "Hover",
    [NS_THEME_CARET] = "Caret", [NS_THEME_FOCUS] = "Pane focus",
    [NS_THEME_FIELD_FOCUS] = "Field focus", [NS_THEME_DOCUMENT] = "Document",
    [NS_THEME_TOOLBAR_SURFACE] = "Toolbar", [NS_THEME_TOOLBAR_HOVER] = "Toolbar hover",
    [NS_THEME_TOOLBAR_SHADOW] = "Toolbar shadow", [NS_THEME_TOOLBAR_DISABLED] = "Toolbar disabled",
    [NS_THEME_CONNECTION_SURFACE] = "Connection", [NS_THEME_CONNECTION_HOVER] = "Connection hover",
    [NS_THEME_CONNECTION_ACTIVE] = "Connection active", [NS_THEME_CONNECTION_SELECTED] = "Connection selected",
    [NS_THEME_CONNECTION_BORDER] = "Connection border", [NS_THEME_CREATE_ACCENT] = "Create accent",
    [NS_THEME_DOCKER_ACCENT] = "Docker accent", [NS_THEME_SYNTAX_COMMENT] = "Syntax comment",
    [NS_THEME_SYNTAX_KEYWORD] = "Syntax keyword", [NS_THEME_SYNTAX_TYPE] = "Syntax type",
    [NS_THEME_SYNTAX_STRING] = "Syntax string", [NS_THEME_SYNTAX_NUMBER] = "Syntax number",
    [NS_THEME_SYNTAX_FUNCTION] = "Syntax function", [NS_THEME_SYNTAX_CONSTANT] = "Syntax constant",
    [NS_THEME_HOVER_MATCH] = "Hover match", [NS_THEME_MARK_AMBER] = "Mark amber",
    [NS_THEME_MARK_GREEN] = "Mark green", [NS_THEME_MARK_PINK] = "Mark pink", [NS_THEME_MARK_CYAN] = "Mark cyan",
    [NS_THEME_MARK_VIOLET] = "Mark violet", [NS_THEME_MARK_ORANGE] = "Mark orange",
};

#include "widgets.inc.c"

static const ns_rect pane_bounds[] = {{80, 228, 550, 274}, {650, 228, 550, 274}};
static const ns_rect overlay_bounds = {408, 302, 464, 140};

typedef struct { float x, y, sx, sy; } transform;
typedef struct { ns_app *app; const ns_color *colors; transform pixels; } view;
typedef struct {
    uint32_t sticky, drag_motion, wheel, navigation;
    bool dragging, overlay_open, outside_consumed, overlay_accepted, quit;
} gallery_state;

static ns_rect map_rect(transform t, ns_rect r)
{
    return (ns_rect){t.x + r.x * t.sx, t.y + r.y * t.sy, r.w * t.sx, r.h * t.sy};
}

static ns_status fill(const view *v, ns_rect r, uint32_t token)
{
    r = map_rect(v->pixels, r);
    return ns_quad(v->app, &r, &v->colors[token]);
}

static ns_status label(const view *v, float x, float y, float em, const char *s, uint32_t token)
{
    return ns_text_run(v->app, v->pixels.x + x * v->pixels.sx, v->pixels.y + y * v->pixels.sy,
                       (const uint8_t *)s, strlen(s), em * v->pixels.sy, &v->colors[token]);
}

static ns_status draw_palette(const view *v)
{
    for (size_t i = 0; i < SDL_arraysize(token_names); ++i) {
        float x = 80 + 162 * (float)(i % 7), y = 206 + 88 * (float)(i / 7);
        if (fill(v, (ns_rect){x, y, 150, 42}, NS_THEME_BORDER) != NS_OK ||
            fill(v, (ns_rect){x + 1, y + 1, 148, 40}, (uint32_t)i) != NS_OK ||
            label(v, x, y + 62, 13.5f, token_names[i], NS_THEME_TEXT) != NS_OK) return NS_ERROR;
    }
    return NS_OK;
}

static const char *pane_name(uint32_t id)
{
    return id == LEFT ? "Left pane" : id == RIGHT ? "Right pane" : "None";
}

static ns_status indicator(const view *v, float x, const char *title, const char *value)
{
    if (fill(v, (ns_rect){x, 570, 360, 108}, NS_THEME_SURFACE) != NS_OK ||
        label(v, x + 20, 605, 15, title, NS_THEME_TEXT_MUTED) != NS_OK) return NS_ERROR;
    return label(v, x + 20, 647, 26, value, NS_THEME_ACCENT);
}

static ns_status draw_routing(const view *v, size_t scene, const gallery_state *g,
                              const ns_pane *panes, float sx, float sy)
{
    uint32_t focused = ns_focus_get(v->app);
    for (size_t i = 0; i < SDL_arraysize(pane_bounds); ++i) {
        ns_rect r = pane_bounds[i];
        uint32_t id = panes[i].id;
        if (fill(v, r, NS_THEME_SURFACE) != NS_OK ||
            label(v, r.x + 28, r.y + 64, 30, pane_name(id), NS_THEME_TEXT) != NS_OK ||
            fill(v, (ns_rect){r.x + 28, r.y + 91, r.w - 56, 1}, NS_THEME_BORDER) != NS_OK ||
            label(v, r.x + 28, r.y + 236, 18,
                  g->sticky == id ? "Text entry owns focus" : focused == id ? "Keyboard owner" : "Unfocused",
                  focused == id ? NS_THEME_ACCENT : NS_THEME_TEXT_MUTED) != NS_OK) return NS_ERROR;
    }
    if (ns_focus_draw(v->app, panes, SDL_arraysize(pane_bounds), sx, sy) != NS_OK) return NS_ERROR;
    if (scene == FOCUS) {
        if (indicator(v, 80, "DRAG MOTION ROUTE", pane_name(g->drag_motion)) != NS_OK ||
            indicator(v, 460, "WHEEL ROUTE", pane_name(g->wheel)) != NS_OK ||
            indicator(v, 840, "NAVIGATION ROUTE", pane_name(g->navigation)) != NS_OK) return NS_ERROR;
    } else {
        if (indicator(v, 80, "OUTSIDE PRESS", g->outside_consumed ? "Consumed" : "None") != NS_OK ||
            indicator(v, 460, "OVERLAY ACCEPT", g->overlay_accepted ? "Consumed" : "None") != NS_OK ||
            indicator(v, 840, "KEYBOARD PANE", pane_name(focused)) != NS_OK) return NS_ERROR;
        if (g->overlay_open &&
            (fill(v, overlay_bounds, NS_THEME_CONNECTION_BORDER) != NS_OK ||
             fill(v, (ns_rect){409, 303, 462, 138}, NS_THEME_TOOLBAR_SURFACE) != NS_OK ||
             label(v, 432, 355, 25, "Overlay owns input", NS_THEME_TEXT) != NS_OK ||
             label(v, 432, 398, 17, "Enter is handled here, not by a pane.", NS_THEME_ACCENT) != NS_OK)) return NS_ERROR;
    }
    return NS_OK;
}

static ns_status handle(ns_app *app, size_t scene, gallery_state *g, const ns_event *event,
                        const ns_pane *panes, const ns_rect *overlay)
{
    uint32_t action = event->action;
    if (scene != PALETTE) {
        ns_route route;
        if (ns_focus_route(app, event, panes, SDL_arraysize(pane_bounds),
                           g->overlay_open ? overlay : NULL, &route) != NS_OK) return NS_ERROR;
        if (event->type == NS_FOCUS_LOST || (event->type == NS_BUTTON_UP && event->button == SDL_BUTTON_LEFT))
            g->dragging = false;
        if (route.target == NS_ROUTE_OVERLAY) {
            if (route.outside) g->outside_consumed = true;
            if (route.outside || action == NS_ACTION_CANCEL) g->overlay_open = false;
            if (action == NS_ACTION_ACCEPT) g->overlay_accepted = true;
            return NS_OK;
        }
        bool press = event->type == NS_BUTTON_DOWN && !g->dragging;
        bool pane_press = false;
        if (press && route.target == NS_ROUTE_PANE) {
            const ns_rect *r = &panes[route.pane == RIGHT].rect;
            pane_press = event->x >= r->x && event->x < r->x + r->w &&
                         event->y >= r->y && event->y < r->y + r->h;
        }
        if (g->sticky && (g->sticky != ns_focus_get(app) || (press && !pane_press))) g->sticky = 0;
        if (route.target == NS_ROUTE_PANE) {
            if (pane_press && event->button == SDL_BUTTON_LEFT) {
                g->dragging = true;
                return ns_focus_drag(app, event->button);
            }
            if (event->type == NS_MOTION && g->dragging) {
                g->drag_motion = route.pane;
                return NS_OK;
            }
            if (event->type == NS_WHEEL) {
                g->wheel = route.pane;
                return NS_OK;
            }
            if (action == NS_ACTION_NEXT || action == NS_ACTION_PREVIOUS) {
                g->navigation = route.pane;
                return NS_OK;
            }
            if (scene == FOCUS && event->type == NS_TEXT) {
                g->sticky = route.pane;
                return ns_focus_text(app, 1);
            }
            if (g->sticky && (action == NS_ACTION_ACCEPT || action == NS_ACTION_CANCEL)) {
                g->sticky = 0;
                return ns_focus_text(app, 0);
            }
        }
        /* Unhandled pane events fall through to the app's commands. */
        if (action == NS_ACTION_TAB && !g->dragging) {
            g->sticky = 0;
            return ns_focus_set(app, ns_focus_get(app) == LEFT ? RIGHT : LEFT);
        }
        if (scene == OVERLAY && event->type == NS_KEY_DOWN && event->key == SDLK_O && !event->repeat)
            g->overlay_open = true;
    }
    if (action == NS_ACTION_CANCEL) g->quit = true;
    return NS_OK;
}

int main(int argc, char **argv)
{
    if (ns_api_version() != NS_API_VERSION) {
        fputs("nitrostack ABI mismatch\n", stderr);
        return 1;
    }
    size_t scene = PALETTE;
    bool selected = false;
    int common_argc = 1;
    for (int i = 1; i < argc; i += 2) {
        if (strcmp(argv[i], "--scene") == 0) {
            if (selected || i + 1 == argc) goto usage;
            for (scene = 0; scene < SCENE_COUNT; ++scene)
                if (strcmp(scene_info(scene)->name, argv[i + 1]) == 0) break;
            if (scene == SCENE_COUNT) goto usage;
            selected = true;
        } else {
            argv[common_argc++] = argv[i];
            if (i + 1 < argc) argv[common_argc++] = argv[i + 1];
        }
    }
    ns_app_options options;
    ns_app_options_init(&options);
    options.title = (ns_string){(const uint8_t *)"Nitrostack gallery", sizeof "Nitrostack gallery" - 1};
    options.app_id = (ns_string){(const uint8_t *)"nitrostack-gallery", sizeof "nitrostack-gallery" - 1};
    if (ns_args_parse(common_argc, (const char *const *)argv, &options) != NS_OK) {
        fprintf(stderr, "%s\n", ns_last_error(NULL));
        goto usage;
    }

    ns_app *app = ns_app_create(&options);
    if (!app) {
        fprintf(stderr, "nitrostack-gallery: %s\n", ns_last_error(NULL));
        return 1;
    }
    gallery_state g = {0};
    bool scripted_only = options.frames || options.capture_path.len;
    ns_color colors[SDL_arraysize(token_names)];
    for (size_t i = 0; i < SDL_arraysize(colors); ++i)
        if (ns_theme_color((uint32_t)i, &colors[i]) != NS_OK) goto failed;
    if ((scene == FOCUS || scene == OVERLAY) && ns_focus_set(app, LEFT) != NS_OK) goto failed;
    if (scene >= WIDGET_FIRST && widget_init(app, scene - WIDGET_FIRST) != NS_OK) goto failed;

    uint64_t frames = 0;
    while (!g.quit && (!options.frames || frames < options.frames)) {
        ns_frame frame;
        if (ns_frame_begin(app, &frame) != NS_OK) goto failed;
        const float w = (float)frame.logical_width, h = (float)frame.logical_height;
        float fit = SDL_min(w / 1280, h / 800);
        transform logical = {(w - 1280 * fit) / 2, (h - 800 * fit) / 2, fit, fit};
        ns_pane panes[] = {{LEFT, map_rect(logical, pane_bounds[0])}, {RIGHT, map_rect(logical, pane_bounds[1])}};
        ns_rect overlay = map_rect(logical, overlay_bounds);
        for (size_t i = 0; i < frame.event_count; ++i) {
            const ns_event *e = &frame.events[i];
            if (e->type == NS_QUIT) { g.quit = true; break; }
            if (scripted_only && !e->scripted) continue;
            if (scene >= WIDGET_FIRST) {
                widget_origin(logical.x, logical.y);
                if (widget_event(app, scene - WIDGET_FIRST, e, &g.quit) != NS_OK) goto failed;
            } else if (handle(app, scene, &g, e, panes, &overlay) != NS_OK) goto failed;
            if (g.quit) break;
        }
        if (g.quit) break;
        if (fit > 0 && frame.width && frame.height) {
            float sx = frame.width / w, sy = frame.height / h;
            view v = {app, colors, {logical.x * sx, logical.y * sy, fit * sx, fit * sy}};
            if (ns_quad(app, &(ns_rect){0, 0, (float)frame.width, (float)frame.height}, &colors[NS_THEME_BACKGROUND]) != NS_OK ||
                label(&v, 80, 124, 38, scene_info(scene)->title, NS_THEME_TEXT) != NS_OK ||
                label(&v, 80, 159, 17, scene_info(scene)->hint, NS_THEME_TEXT_MUTED) != NS_OK ||
                fill(&v, (ns_rect){80, 182, 1120, 2}, NS_THEME_BORDER) != NS_OK) goto failed;
            widget_origin(logical.x, logical.y);
            ns_status drawn = scene == PALETTE ? draw_palette(&v) :
                scene >= WIDGET_FIRST ? widget_draw(app, scene - WIDGET_FIRST, sx, frame.now_ns) :
                draw_routing(&v, scene, &g, panes, sx, sy);
            if (drawn != NS_OK) goto failed;
        }
        uint64_t submitted;
        if (ns_frame_end(app, &submitted) != NS_OK) goto failed;
        if (submitted) ++frames;
    }

    ns_stats stats;
    if (ns_app_stats(app, &stats) == NS_OK)
        fprintf(stderr, "gallery frames=%" PRIu64 " frame_ms p50/p99=%.3f/%.3f"
                        " input_to_submit_ms p50/p99=%.3f/%.3f idle_frames=%" PRIu64 " draws_skipped=%" PRIu64 "\n",
                stats.presented_frames, stats.frame_p50_ns / 1e6, stats.frame_p99_ns / 1e6,
                stats.input_submit_p50_ns / 1e6, stats.input_submit_p99_ns / 1e6,
                stats.idle_frames, stats.draws_skipped);
    ns_app_destroy(app);
    return 0;

failed:
    fprintf(stderr, "nitrostack-gallery: %s\n", ns_last_error(app));
    ns_app_destroy(app);
    return 1;
usage:
    fputs("usage: nitrostack-gallery [--scene NAME] [--frames N] [--window WxH]"
          " [--capture PATH] [--capture-frame M] [--font PATH] [--script SPEC]\n", stderr);
    return 2;
}

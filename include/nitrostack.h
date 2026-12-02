#ifndef NITROSTACK_H
#define NITROSTACK_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
#define NS_API_VERSION 7u
#define NS_API __attribute__((visibility("default")))

typedef struct ns_app ns_app;
typedef enum { NS_OK, NS_ERROR } ns_status;
typedef struct { const uint8_t *data; size_t len; } ns_string;
typedef struct {
    ns_string title, app_id, font_path, capture_path; /* font_path must name a trusted font */
    uint32_t width, height, frames_in_flight; /* logical size; queue depth 1–3 */
    uint64_t frames, capture_frame; /* frames == 0 means unbounded */
    ns_string script; /* optional Nitro script, copied at create */
} ns_app_options;

enum {
    NS_KEY_DOWN = 1, NS_KEY_UP, NS_TEXT, NS_COMPOSITION, NS_BUTTON_DOWN,
    NS_BUTTON_UP, NS_MOTION, NS_WHEEL, NS_RESIZE, NS_QUIT, NS_FOCUS_GAINED,
    NS_FOCUS_LOST, NS_DISPLAY_CHANGED, NS_POINTER_LEFT
};
/* Pointer coordinates are logical pixels, with motion/wheel deltas in dx/dy.
 * Key and modifier codes use SDL3 values. clicks is normalized on a press
 * (1 or 2), not supplied by SDL. IME start/length are character
 * offsets. Text is length-delimited, not a C string. */
typedef struct {
    uint32_t type, key, mod, button, clicks, repeat;
    float x, y, dx, dy;
    int32_t start, length;
    ns_string text;
    uint64_t timestamp_ns;
    uint32_t action, scripted, cancelled; /* cancelled: recovered drag release */
} ns_event;
typedef struct {
    const ns_event *events;
    size_t event_count;
    uint32_t width, height; /* drawable pixels */
    uint64_t now_ns, refresh_period_ns; /* monotonic clock; period 0 if unknown */
    uint32_t logical_width, logical_height;
} ns_frame;

typedef struct { float x, y, w, h; } ns_rect;
typedef struct { uint8_t r, g, b, a; } ns_color;

enum {
    NS_THEME_BACKGROUND, NS_THEME_SURFACE, NS_THEME_BORDER, NS_THEME_TEXT,
    NS_THEME_TEXT_MUTED, NS_THEME_ACCENT, NS_THEME_SELECTION, NS_THEME_HOVER,
    NS_THEME_CARET, NS_THEME_FOCUS, NS_THEME_FIELD_FOCUS, NS_THEME_DOCUMENT,
    NS_THEME_TOOLBAR_SURFACE, NS_THEME_TOOLBAR_HOVER, NS_THEME_TOOLBAR_SHADOW,
    NS_THEME_TOOLBAR_DISABLED, NS_THEME_CONNECTION_SURFACE, NS_THEME_CONNECTION_HOVER,
    NS_THEME_CONNECTION_ACTIVE, NS_THEME_CONNECTION_SELECTED, NS_THEME_CONNECTION_BORDER,
    NS_THEME_CREATE_ACCENT, NS_THEME_DOCKER_ACCENT, NS_THEME_SYNTAX_COMMENT,
    NS_THEME_SYNTAX_KEYWORD, NS_THEME_SYNTAX_TYPE, NS_THEME_SYNTAX_STRING,
    NS_THEME_SYNTAX_NUMBER, NS_THEME_SYNTAX_FUNCTION, NS_THEME_SYNTAX_CONSTANT,
    NS_THEME_HOVER_MATCH, /* quiet hover-word occurrences (§10) */
    NS_THEME_MARK_AMBER, NS_THEME_MARK_GREEN, NS_THEME_MARK_PINK, /* six word-mark colours (C-7) */
    NS_THEME_MARK_CYAN, NS_THEME_MARK_VIOLET, NS_THEME_MARK_ORANGE,
    NS_THEME_SYNTAX_NONE = NS_THEME_TEXT
};
/* sRGB, straight alpha. DOCUMENT is the nearest byte color to the linear clear. */
NS_API ns_status ns_theme_color(uint32_t token, ns_color *out);
NS_API ns_status ns_theme_set_color(uint32_t token, const ns_color *color);
NS_API void ns_theme_reset(void);
#define NS_PANE_FOCUS_PX 2.0f
#define NS_PANE_FOCUS_PAD_PX 9.0f
#define NS_FIELD_FOCUS_PX 1.5f
#define NS_DOCUMENT_CLEAR_LINEAR_R 0.07f
#define NS_DOCUMENT_CLEAR_LINEAR_G 0.07f
#define NS_DOCUMENT_CLEAR_LINEAR_B 0.09f

enum {
    NS_ACTION_NONE, NS_ACTION_PREVIOUS, NS_ACTION_NEXT, NS_ACTION_PAGE_UP,
    NS_ACTION_PAGE_DOWN, NS_ACTION_FIRST, NS_ACTION_LAST, NS_ACTION_ACCEPT,
    NS_ACTION_CANCEL, NS_ACTION_TAB, NS_ACTION_ZOOM_IN, NS_ACTION_ZOOM_OUT,
    NS_ACTION_ZOOM_RESET, NS_ACTION_ZOOM_ALL_IN, NS_ACTION_ZOOM_ALL_OUT,
    NS_ACTION_ZOOM_ALL_RESET, NS_ACTION_ZOOM_WHEEL, NS_ACTION_DOUBLE_CLICK
};
#define NS_HOVER_DELAY_NS UINT64_C(350000000)
/* A nonzero direction steps by its sign. Zoom-wheel uses the raw, fractional dy. */
NS_API float ns_zoom_step(float current_px, int32_t direction);
/* Three rows per wheel notch; initialize one fractional remainder per list to 0. */
NS_API int32_t ns_wheel_rows(float *remainder, float delta);

#define NS_SPRING_DEFAULT_HZ 12.0f
typedef struct { float value, velocity, target, angular_frequency; } ns_spring;
NS_API ns_status ns_spring_init(ns_spring *spring, float initial, float frequency_hz);
NS_API ns_status ns_spring_snap(ns_spring *spring, float value);
NS_API ns_status ns_spring_retarget(ns_spring *spring, float target);
NS_API void ns_spring_step(ns_spring *spring, float dt_seconds);
NS_API uint32_t ns_spring_at_rest(const ns_spring *spring);

typedef struct {
    uint64_t frame_p50_ns, frame_p99_ns;
    uint64_t input_submit_p50_ns, input_submit_p99_ns;
    uint64_t presented_frames, idle_frames, draws_skipped;
} ns_stats;

NS_API uint32_t ns_api_version(void);
NS_API void ns_app_options_init(ns_app_options *options);
/* Parsed string slices borrow argv until create. Frame numbers are zero-based;
 * UINT64_MAX selects the last bounded frame (or the first unbounded frame). */
NS_API ns_status ns_args_parse(int argc, const char *const *argv, ns_app_options *options);
/* Create and drive one live app on the process main thread. It owns the SDL
 * event queue, discards foreign events, and copies retained inputs. */
NS_API ns_app *ns_app_create(const ns_app_options *options);
NS_API void ns_app_destroy(ns_app *app);
/* Diagnostic C string borrowed until the next stack call. NULL app is valid. */
NS_API const char *ns_last_error(const ns_app *app);
/* Events and text expire at the next begin or destroy. */
NS_API ns_status ns_frame_begin(ns_app *app, ns_frame *frame);
/* Request a wake even if the batch does not change (e.g. a caret timer).
 * Call inside the frame with an absolute time on ns_frame.now_ns's clock.
 * The earliest request wins for the next begin; input can wake it sooner.
 * Bounded runs and active scripts instead pace to the display. */
NS_API ns_status ns_frame_wake_at(ns_app *app, uint64_t deadline_ns);
/* Thread-safe: wake an idle ns_frame_begin from any thread and mark the frame dirty. */
NS_API ns_status ns_app_wake(ns_app *app);
/* Abort an open frame without presenting (e.g. after a caller error mid-frame).
 * No-op when no frame is open. Resets batch, scissors, stats overlay and pending releases. */
NS_API void ns_frame_abort(ns_app *app);
/* Replace the window title live. */
NS_API ns_status ns_window_set_title(ns_app *app, const uint8_t *utf8, size_t len);
/* Draw in drawable pixels between begin and end, in submission order.
 * Colors are sRGB with straight alpha. Quads and glyphs share 16,384 slots per frame. */
NS_API ns_status ns_quad(ns_app *app, const ns_rect *rect, const ns_color *color);
/* Thick solid line between two points; width and endpoints are drawable pixels.
 * A degenerate or zero-width segment draws nothing and succeeds. */
NS_API ns_status ns_segment(ns_app *app, float x0, float y0, float x1, float y1,
                            float width, const ns_color *color);
/* The codepoint's analytic outline stretched to an arbitrary rect (discs, dots,
 * rounded accents). No-op for a blank glyph. */
NS_API ns_status ns_glyph_rect(ns_app *app, uint32_t codepoint, const ns_rect *rect,
                               const ns_color *color);
/* The innermost scissor replaces its parent, and is clipped to the drawable.
 * Nest up to 16 levels. The stack resets to full drawable at begin. */
NS_API ns_status ns_scissor_push(ns_app *app, const ns_rect *rect);
NS_API ns_status ns_scissor_pop(ns_app *app);
/* Identity-shaped UTF-8 line, with four-column tabs. x and baseline_y are
 * drawable pixels, font_px is the EM size. Invalid UTF-8 or a full batch
 * fails without emitting a partial run. Measurement returns pen advance. */
NS_API ns_status ns_text_run(ns_app *app, float x, float baseline_y, const uint8_t *utf8,
                             size_t len, float font_px, const ns_color *color);
NS_API ns_status ns_text_measure(const ns_app *app, const uint8_t *utf8, size_t len,
                                 float font_px, float *width);
/* Set between frames. 0 = exact coverage; default 0.4; range [0,1]. */
NS_API ns_status ns_text_set_sharpen(ns_app *app, float amount);
/* Mark at most one contiguous stats overlay per frame. Its draws still
 * appear on submits but changes inside it alone never trigger a submit. */
NS_API ns_status ns_stats_overlay_begin(ns_app *app);
NS_API ns_status ns_stats_overlay_end(ns_app *app);
/* Optional output: monotonic submit time, or 0 for an idle or unavailable drawable. */
NS_API ns_status ns_frame_end(ns_app *app, uint64_t *submitted_ns);
/* Nearest-rank percentiles of the latest 512 samples (0 without samples).
 * Frame time is between consecutive submissions, including pacing but not
 * gaps with a skipped draw. Input latency starts after pumping an input-bearing
 * frame and ends at queue submit, not scanout. Idle frames are unchanged
 * draws skipped; draws_skipped also counts unavailable drawables. */
NS_API ns_status ns_app_stats(const ns_app *app, ns_stats *stats);

/* Pane IDs are stable and nonzero; 0 clears keyboard focus. Pane and
 * overlay bounds use logical pixels, borrowed for one call. Earlier panes
 * win overlapping hit tests. */
typedef struct { uint32_t id; ns_rect rect; } ns_pane;
enum { NS_ROUTE_APP, NS_ROUTE_PANE, NS_ROUTE_OVERLAY };
typedef struct { uint32_t target, pane, outside; } ns_route;
NS_API uint32_t ns_focus_get(const ns_app *app);
/* A keyboard pane switch also leaves text entry; ignored during a drag. */
NS_API ns_status ns_focus_set(ns_app *app, uint32_t pane);
NS_API ns_status ns_focus_text(ns_app *app, uint32_t active);
/* Start after routing the initiating press, if it began a gesture.
 * 0 cancels; matching release and window focus loss end capture. */
NS_API ns_status ns_focus_drag(ns_app *app, uint32_t button);
/* Route once per event, using current geometry. Dispatch APP directly;
 * dispatch PANE first and use the app only if the widget did not consume it.
 * OVERLAY never falls through; dismiss it on an outside press.
 * A drag release routes to its captured pane, but updates keyboard focus. */
NS_API ns_status ns_focus_route(ns_app *app, const ns_event *event, const ns_pane *panes,
                               size_t count, const ns_rect *overlay, ns_route *route);
/* Draw once after the panes, before any overlay. Scale is drawable / logical. */
NS_API ns_status ns_focus_draw(ns_app *app, const ns_pane *panes, size_t count,
                              float scale_x, float scale_y);

/* ---- Widgets (C-6). State structs are caller-owned and allocation-free;
 * geometry is logical pixels; draw calls take scale = drawable / logical.
 * Event calls return an outcome; any nonzero outcome means consumed. ---- */

/* Split / Divider (04-WIDGETS §1). Initialize with ns_split_init. */
enum { NS_SPLIT_COLUMNS, NS_SPLIT_ROWS };
enum { NS_SPLIT_SIZED_FIRST, NS_SPLIT_SIZED_SECOND };
enum { NS_SPLIT_NONE, NS_SPLIT_STARTED, NS_SPLIT_RESIZED, NS_SPLIT_ENDED };
/* Hit tolerance beside a list/sidebar vs. beside text or controls. */
#define NS_SPLIT_HIT_LIST 28.0f
#define NS_SPLIT_HIT_CONTENT 6.0f
typedef struct {
    uint32_t axis, sized, resizable, hovered, dragging;
    float fraction; /* automatic share of the sized pane, 0..1 */
    float min_first, min_second, auto_min, auto_max, gap;
    float hit_first, hit_second; /* tolerance on each side of the divider */
    float manual; /* < 0: automatic; set by a drag (persist this) */
    float drag_offset;
} ns_split;
typedef struct { ns_rect first, second, divider; } ns_split_parts;
NS_API void ns_split_init(ns_split *split, uint32_t axis, float fraction);
NS_API void ns_split_layout(const ns_split *split, const ns_rect *bounds, ns_split_parts *out);
/* Route pointer events here before child widgets. STARTED: call
 * ns_focus_drag so focus stays put; RESIZED: persist split->manual. */
NS_API uint32_t ns_split_event(ns_split *split, const ns_rect *bounds, const ns_event *event);
NS_API ns_status ns_split_draw(ns_app *app, const ns_split *split, const ns_rect *bounds, float scale);

/* ScrollView (§2): one spring-driven axis in logical px. Wheel notches use a
 * 7 Hz spring, fractional (touchpad) deltas 12 Hz; three rows per notch. */
enum { NS_SCROLL_NONE, NS_SCROLL_MOVED };
typedef struct {
    ns_spring spring;
    float extent, view; /* content and viewport length */
    uint32_t horizontal; /* wheel dx instead of dy */
    uint64_t last_ns;
} ns_scroll;
NS_API void ns_scroll_init(ns_scroll *scroll);
/* Bounds: shorter content scrolls to 0; never past the end. Reclamps. */
NS_API void ns_scroll_set_extent(ns_scroll *scroll, float content, float view);
/* Wheel inside rect (pointer-owned; focus untouched). Ctrl+wheel is zoom and is ignored. */
NS_API uint32_t ns_scroll_event(ns_scroll *scroll, const ns_rect *rect, const ns_event *event, float row_px);
/* Scroll the minimum so [start, start+length) is visible with margin px around it. */
NS_API void ns_scroll_reveal(ns_scroll *scroll, float start, float length, float margin);
/* Center a span (jump landing). */
NS_API void ns_scroll_center(ns_scroll *scroll, float start, float length);
/* Document switch: jump without animation. */
NS_API void ns_scroll_snap(ns_scroll *scroll, float offset);
/* Advance once per frame; returns 1 while still moving (keep drawing). */
NS_API uint32_t ns_scroll_step(ns_scroll *scroll, uint64_t now_ns);
NS_API float ns_scroll_offset(const ns_scroll *scroll);

/* Text rules (§10). A word byte is ASCII alphanumeric or '_' (the editor's
 * identifier rule, identical to RE isWordByte). */
#define NS_CARET_BLINK_NS UINT64_C(530000000)
#define NS_CARET_SETTLE_NS UINT64_C(10000000000)
#define NS_JUMP_FLASH_NS UINT64_C(700000000)
NS_API uint32_t ns_word_byte(uint8_t byte);
/* Word containing byte `at` (never a later word); 0 if none. */
NS_API uint32_t ns_word_at(const uint8_t *text, size_t len, size_t at, size_t *start, size_t *end);
/* First whole-word occurrence of word in text at or after from; SIZE_MAX if none. */
NS_API size_t ns_word_find(const uint8_t *text, size_t len, const uint8_t *word, size_t word_len, size_t from);
/* Caret phase since the last input: visible half of each 2*530 ms cycle, solid
 * after 10 s. *next_ns (optional) is the delay to the next toggle, 0 once solid. */
NS_API uint32_t ns_caret_visible(uint64_t since_input_ns, uint64_t *next_ns);
/* Landing flash alpha 0..1 for an accent band: holds, then fades out by 700 ms. */
NS_API float ns_jump_flash_alpha(uint64_t since_jump_ns);

/* Hover word (§10): the word under the pointer lights after 350 ms. It follows
 * the pointer, not the text: scrolling keeps it, moving within the same word
 * keeps it, only moving onto another word (or ns_hover_word_clear on a
 * document switch) replaces it. Words are copied (<= 64 bytes). */
typedef struct {
    uint8_t word[64], lit_word[64];
    uint32_t len, lit_len;
    uint64_t since_ns;
} ns_hover_word;
NS_API void ns_hover_word_clear(ns_hover_word *hover);
/* Report the pointer's position over text: the word containing byte `at`, if any. */
NS_API void ns_hover_word_point(ns_hover_word *hover, const uint8_t *text, size_t len, size_t at, uint64_t now_ns);
/* The lit word (0 if none yet); *wake_ns receives the settle deadline while pending. */
NS_API uint32_t ns_hover_word_lit(ns_hover_word *hover, uint64_t now_ns, const uint8_t **word, size_t *len,
                                  uint64_t *wake_ns);

/* TextField (§5): single line, UTF-8, at most NS_TEXTFIELD_CAPACITY bytes. */
#define NS_TEXTFIELD_CAPACITY 512u
enum { NS_TEXTFIELD_SELECT_ALL_ON_OPEN = 1u, NS_TEXTFIELD_HISTORY = 2u };
enum { NS_TEXTFIELD_NONE, NS_TEXTFIELD_EDITED, NS_TEXTFIELD_MOVED, NS_TEXTFIELD_SUBMITTED,
       NS_TEXTFIELD_CANCELLED, NS_TEXTFIELD_COPIED };
typedef struct {
    uint8_t text[NS_TEXTFIELD_CAPACITY];
    uint32_t len, caret, anchor; /* byte offsets; anchor != caret is a selection */
    uint32_t options;
    int32_t history_index; /* -1: editing the draft */
    uint8_t draft[NS_TEXTFIELD_CAPACITY];
    uint32_t draft_len;
    float scroll_x;
    uint64_t input_ns; /* last input, for the caret blink */
} ns_textfield;
NS_API void ns_textfield_init(ns_textfield *field, uint32_t options);
/* Replace the text (open); selects all when SELECT_ALL_ON_OPEN. */
NS_API ns_status ns_textfield_set(ns_textfield *field, const uint8_t *utf8, size_t len);
/* history is newest first, borrowed for the call. app (may be NULL headless)
 * provides the clipboard. Text/keys arrive only while the field is focused. */
NS_API uint32_t ns_textfield_event(ns_app *app, ns_textfield *field, const ns_event *event,
                                   const ns_string *history, size_t history_count);
/* focused draws the field_focus outline and the blinking caret. */
NS_API ns_status ns_textfield_draw(ns_app *app, ns_textfield *field, const ns_rect *rect,
                                   float font_px, float scale, uint32_t focused, uint64_t now_ns);

/* TreeView (§4). The app supplies the visible rows, flattened in display
 * order, every call; expansion lives in the app's data and changes through
 * TOGGLED outcomes. Selection follows the row id across rebuilds. */
enum { NS_TREE_GROUP = 1u, NS_TREE_EXPANDED = 2u, NS_TREE_CURRENT = 4u };
enum { NS_TREE_FILTER_FIELD = 1u };
enum { NS_TREE_NONE, NS_TREE_CONSUMED, NS_TREE_TOGGLED, NS_TREE_OPENED, NS_TREE_ACTIVATED,
       NS_TREE_CONTEXT, NS_TREE_FILTER_CHANGED };
typedef struct {
    uint64_t id;
    uint32_t depth, flags;
    uint32_t icon_token; /* leaf page colour (theme token); groups draw a folder */
    ns_string label;
} ns_tree_row;
typedef struct {
    uint32_t kind; /* NS_TREE_* outcome */
    uint64_t id;
    uint32_t expand; /* TOGGLED: 1 expand, 0 collapse */
} ns_tree_outcome;
typedef struct {
    uint32_t options, has_selection, has_hover;
    uint64_t selected, hovered, pressed;
    ns_scroll scroll;
    uint8_t find[128]; /* type-to-find query (no filter field) */
    uint32_t find_len, find_saved_valid;
    uint64_t find_saved;
    ns_textfield filter; /* NS_TREE_FILTER_FIELD: the visible filter query */
} ns_tree;
NS_API void ns_tree_init(ns_tree *tree, uint32_t options);
NS_API float ns_tree_row_height(float font_px);
NS_API ns_status ns_tree_select(ns_tree *tree, uint64_t id);
/* rect is the whole widget (filter field, list, footer). Returns out->kind. */
NS_API uint32_t ns_tree_event(ns_app *app, ns_tree *tree, const ns_tree_row *rows, size_t count,
                              const ns_rect *rect, float font_px, const ns_event *event,
                              ns_tree_outcome *out);
/* focused: draw the selection fill; otherwise the row flagged CURRENT. */
NS_API ns_status ns_tree_draw(ns_app *app, ns_tree *tree, const ns_tree_row *rows, size_t count,
                              const ns_rect *rect, float font_px, float scale, uint32_t focused,
                              uint64_t now_ns);

/* Fuzzy ranking (editor fuzzy.zig): case-insensitive subsequence with
 * boundary, camelCase, consecutive, first-char and case bonuses, gap
 * penalties, a basename bonus and a length penalty. Returns 1 on a match. */
NS_API uint32_t ns_fuzzy_score(const uint8_t *query, size_t query_len, const uint8_t *candidate,
                               size_t candidate_len, uint32_t ignore_query_spaces, int32_t *score);

/* ListView + Picker overlay (§3). Owned handle: it keeps the query and the
 * ranking. Entries are app data, borrowed per call; bump generation whenever
 * they change so the ranking is recomputed (cached otherwise). */
enum { NS_PICKER_TAB_INTO_QUERY = 1u, NS_PICKER_CREATE_ON_UNMATCHED_ENTER = 2u,
       NS_PICKER_IGNORE_QUERY_SPACES = 4u };
enum { NS_PICKER_NONE, NS_PICKER_CONSUMED, NS_PICKER_QUERY_CHANGED, NS_PICKER_ACCEPTED,
       NS_PICKER_CREATE, NS_PICKER_COMPLETED, NS_PICKER_CANCELLED };
#define NS_PICKER_MAX_VISIBLE 12u
typedef struct { ns_string label, detail; uint64_t id; } ns_picker_entry;
typedef struct {
    const ns_picker_entry *entries;
    size_t count;
    uint64_t generation;
    ns_rect area; /* the document area the panel centres in, logical px */
    float font_px;
    ns_string prompt; /* e.g. "> " or "M-x " */
    ns_string status; /* optional: replaces the matches/total count (scan progress) */
} ns_picker_view;
typedef struct { uint32_t kind; uint64_t id; size_t index; } ns_picker_outcome;
typedef struct ns_picker ns_picker;
NS_API ns_picker *ns_picker_create(uint32_t options);
NS_API void ns_picker_destroy(ns_picker *picker);
/* Open (or reopen) with an initial query; selection returns to the top. */
NS_API ns_status ns_picker_open(ns_picker *picker, const uint8_t *query, size_t len);
NS_API const uint8_t *ns_picker_query(const ns_picker *picker, size_t *len);
NS_API size_t ns_picker_match_count(ns_picker *picker, const ns_picker_view *view);
/* Panel geometry, for ns_focus_route's overlay rectangle. */
NS_API ns_status ns_picker_rect(ns_picker *picker, const ns_picker_view *view, ns_rect *out);
/* Route every event here while open (overlay). An outside press is CANCELLED. */
NS_API uint32_t ns_picker_event(ns_app *app, ns_picker *picker, const ns_picker_view *view,
                                const ns_event *event, ns_picker_outcome *out);
NS_API ns_status ns_picker_draw(ns_app *app, ns_picker *picker, const ns_picker_view *view,
                                float scale, uint64_t now_ns);

/* ContextMenu + MenuBar (§6). Items are app data borrowed per call. */
#define NS_MENU_MAX_ITEMS 32u
enum { NS_MENU_SEPARATOR = 1u, NS_MENU_DISABLED = 2u };
enum { NS_MENU_NONE, NS_MENU_CONSUMED, NS_MENU_CHOSEN, NS_MENU_CLOSED };
typedef struct { ns_string label, shortcut; uint32_t action_id, flags; } ns_menu_item;
typedef struct {
    uint32_t open;
    float x, y; /* requested origin (pointer), logical px */
    int32_t selected; /* -1: nothing until a key or hover moves */
} ns_menu;
/* bounds: the window (logical) the menu is clamped inside. */
NS_API void ns_menu_open(ns_menu *menu, float x, float y);
NS_API ns_status ns_menu_rect(ns_app *app, const ns_menu *menu, const ns_menu_item *items, size_t count,
                              const ns_rect *bounds, float font_px, ns_rect *out);
/* While open, route every event here (overlay). CHOSEN sets *action_id. */
NS_API uint32_t ns_menu_event(ns_app *app, ns_menu *menu, const ns_menu_item *items, size_t count,
                              const ns_rect *bounds, float font_px, const ns_event *event,
                              uint32_t *action_id);
NS_API ns_status ns_menu_draw(ns_app *app, const ns_menu *menu, const ns_menu_item *items, size_t count,
                              const ns_rect *bounds, float font_px, float scale);

typedef struct { ns_string title; const ns_menu_item *items; size_t count; uint32_t menu_id; } ns_menubar_menu;
typedef struct {
    int32_t open_index, hovered; /* -1: none */
    ns_menu menu;
} ns_menubar;
NS_API void ns_menubar_init(ns_menubar *bar);
/* bar: the title strip. Returns NS_MENU_*; CHOSEN sets *menu_id and *action_id.
 * While a menu is open the bar owns all events (overlay). */
NS_API uint32_t ns_menubar_event(ns_app *app, ns_menubar *bar, const ns_menubar_menu *menus, size_t count,
                                 const ns_rect *strip, const ns_rect *bounds, float font_px,
                                 const ns_event *event, uint32_t *menu_id, uint32_t *action_id);
NS_API ns_status ns_menubar_draw(ns_app *app, const ns_menubar *bar, const ns_menubar_menu *menus, size_t count,
                                 const ns_rect *strip, const ns_rect *bounds, float font_px, float scale);

/* ConfirmDialog (§7): 2 or 3 buttons, an app-chosen default; a destructive
 * button's letter only selects it, Enter confirms. Escape/outside = CANCELLED. */
enum { NS_CONFIRM_DESTRUCTIVE = 1u };
enum { NS_CONFIRM_NONE, NS_CONFIRM_CONSUMED, NS_CONFIRM_CHOSEN, NS_CONFIRM_CANCELLED };
typedef struct { ns_string label; uint32_t key; /* SDL keycode, e.g. SDLK_Y */ uint32_t flags; } ns_confirm_button;
typedef struct {
    ns_string title, message;
    const ns_confirm_button *buttons;
    size_t count; /* 2 or 3 */
    ns_rect area; /* the window, logical px; the dialog centres in it */
    float font_px;
} ns_confirm_view;
typedef struct { uint32_t open, selected; } ns_confirm;
NS_API void ns_confirm_open(ns_confirm *dialog, uint32_t default_button);
NS_API ns_status ns_confirm_rect(const ns_confirm_view *view, ns_rect *out);
/* CHOSEN sets *button (index) and closes. */
NS_API uint32_t ns_confirm_event(ns_confirm *dialog, const ns_confirm_view *view, const ns_event *event, uint32_t *button);
NS_API ns_status ns_confirm_draw(ns_app *app, const ns_confirm *dialog, const ns_confirm_view *view, float scale);

/* TabStrip (§8): editor geometry; clicks count in the gaps, the top padding
 * and 3 logical px below the row. Middle click closes closable tabs. */
enum { NS_TAB_CLOSABLE = 1u, NS_TAB_MODIFIED = 2u };
enum { NS_TABS_NONE, NS_TABS_CONSUMED, NS_TABS_SELECTED, NS_TABS_CLOSE_REQUESTED };
typedef struct { ns_string label; uint32_t flags; } ns_tab;
typedef struct { int32_t hovered, close_hovered; } ns_tabstrip;
NS_API void ns_tabstrip_init(ns_tabstrip *strip);
/* SELECTED / CLOSE_REQUESTED set *index. */
NS_API uint32_t ns_tabstrip_event(ns_tabstrip *strip, const ns_tab *tabs, size_t count, const ns_rect *row,
                                  float font_px, const ns_event *event, size_t *index);
NS_API ns_status ns_tabstrip_draw(ns_app *app, const ns_tabstrip *strip, const ns_tab *tabs, size_t count,
                                  size_t active, const ns_rect *row, float font_px, float scale);

/* TabStack (§8, D20): panes stacked behind a TabStrip; the stack owns order,
 * identity keys and the active tab, the app draws the active pane. */
#define NS_TABSTACK_MAX 32u
#define NS_TABSTACK_LABEL 64u
enum { NS_TABSTACK_HOME = 1u };
enum { NS_TABSTACK_NONE, NS_TABSTACK_CONSUMED, NS_TABSTACK_SELECTED, NS_TABSTACK_CLOSED };
typedef struct { uint64_t key; uint8_t label[NS_TABSTACK_LABEL]; uint32_t label_len, flags; } ns_tabstack_tab;
typedef struct {
    ns_tabstack_tab tabs[NS_TABSTACK_MAX];
    uint32_t count, active, options; /* active == count: none */
    ns_tabstrip strip;
} ns_tabstack;
typedef struct { uint32_t kind; uint64_t key; uint32_t home_active; } ns_tabstack_outcome;
/* With NS_TABSTACK_HOME the first tab (home_key) is permanent. */
NS_API void ns_tabstack_init(ns_tabstack *stack, uint32_t options, uint64_t home_key, const uint8_t *label, size_t len);
/* Existing key: select it. Otherwise append and activate. Returns the index. */
NS_API ns_status ns_tabstack_open(ns_tabstack *stack, uint64_t key, const uint8_t *label, size_t len,
                                  uint32_t closable, uint32_t *index);
NS_API ns_status ns_tabstack_select(ns_tabstack *stack, uint32_t index);
NS_API void ns_tabstack_cycle(ns_tabstack *stack, int32_t direction); /* wraps */
/* Closing the active tab activates the one sliding into its place, else the last, else home. */
NS_API ns_status ns_tabstack_close(ns_tabstack *stack, uint32_t index);
NS_API uint32_t ns_tabstack_active_key(const ns_tabstack *stack, uint64_t *key);
NS_API uint32_t ns_tabstack_event(ns_tabstack *stack, const ns_rect *row, float font_px, const ns_event *event,
                                  ns_tabstack_outcome *out);
NS_API ns_status ns_tabstack_draw(ns_app *app, const ns_tabstack *stack, const ns_rect *row, float font_px, float scale);

/* Toast, ProgressCard, StatusBar (§9). Transient messages are toasts at the
 * top right (about 3 s); work the user waits on is a centred card; the status
 * bar holds persistent state only. */
#define NS_TOAST_NS UINT64_C(3000000000)
#define NS_TOAST_CAPACITY 256u
enum { NS_TOAST_INFO, NS_TOAST_ERROR };
enum { NS_TOAST_NONE, NS_TOAST_CONSUMED, NS_TOAST_COPIED };
typedef struct {
    uint8_t text[NS_TOAST_CAPACITY];
    uint32_t len, kind, visible, copied, dragging, moved;
    uint32_t sel_start, sel_end; /* byte range being drag-selected */
    uint64_t shown_ns;
} ns_toast;
/* Shows (or replaces) the message; text is copied, truncated at a UTF-8 boundary. */
NS_API ns_status ns_toast_show(ns_toast *toast, uint32_t kind, const uint8_t *utf8, size_t len, uint64_t now_ns);
NS_API ns_status ns_toast_rect(ns_app *app, const ns_toast *toast, const ns_rect *area, float font_px, ns_rect *out);
/* A click copies the whole message; a drag copies the selected text. The copy
 * glyph turns light green only when the clipboard accepted it. */
NS_API uint32_t ns_toast_event(ns_app *app, ns_toast *toast, const ns_rect *area, float font_px, const ns_event *event);
/* area: the content area the toast sits in (top right). Expires after NS_TOAST_NS. */
NS_API ns_status ns_toast_draw(ns_app *app, ns_toast *toast, const ns_rect *area, float font_px, float scale, uint64_t now_ns);

#define NS_SPINNER_STEP_NS UINT64_C(90000000)
typedef struct { ns_spring bar; uint64_t last_ns; } ns_progress;
NS_API void ns_progress_init(ns_progress *card);
/* progress in [0,1] eases the bar (spring); a negative value hides the bar. */
NS_API ns_status ns_progress_draw(ns_app *app, ns_progress *card, const ns_rect *area, const ns_string *title,
                                  const ns_string *detail, float progress, float font_px, float scale, uint64_t now_ns);

NS_API float ns_statusbar_height(float font_px);
/* The centre slot is drawn only when it fits between the left and right slots. */
NS_API ns_status ns_statusbar_draw(ns_app *app, const ns_rect *bar, const ns_string *left, const ns_string *center,
                                   const ns_string *right, float font_px, float scale);

/* CodeView (C-7, 04-WIDGETS §11): read-only monospace rows with a gutter.
 * The app owns the text; it supplies only the visible rows (ns_codeview_visible)
 * to each event and draw call. Byte columns index a row's text. */
#define NS_CODEVIEW_MARKS 6u
enum { NS_CODE_ROW_DIM = 1u, NS_CODE_ROW_TINT = 2u, NS_CODE_ROW_CURRENT = 4u };
enum { NS_CODE_NONE, NS_CODE_CONSUMED, NS_CODE_CLICKED, NS_CODE_CONTEXT, NS_CODE_SELECTION_CHANGED,
       NS_CODE_COPY };
typedef struct {
    uint32_t start, end; /* byte range in the row text */
    uint32_t token;      /* NS_THEME_* text colour */
    int32_t mark;        /* -1, or 0..5: background mark colour */
} ns_code_span;
typedef struct {
    ns_string gutter, text;
    const ns_code_span *spans; /* sorted, non-overlapping; gaps draw in NS_THEME_TEXT */
    size_t span_count;
    uint32_t flags;
} ns_code_row;
typedef struct {
    uint64_t row_count;
    ns_rect rect;
    uint32_t gutter_columns; /* 0: no gutter */
    uint32_t max_columns;    /* widest row, for horizontal bounds */
} ns_codeview_view;
typedef struct { uint64_t row; uint32_t column; } ns_code_point;
typedef struct {
    uint32_t kind;
    ns_code_point point;
    size_t span; /* SIZE_MAX if the column is in no span */
} ns_code_outcome;
typedef struct {
    ns_scroll scroll, hscroll;
    float font_px, default_font_px;
    ns_code_point anchor, cursor;
    uint32_t has_selection, selecting;
    ns_hover_word hover;
    uint64_t flash_row, flash_ns, now_ns;
    uint32_t flashing;
} ns_codeview;
NS_API void ns_codeview_init(ns_codeview *view, float font_px);
NS_API float ns_codeview_row_height(const ns_codeview *view);
/* Rows the app must supply for this frame: [*first, *first + *count). */
NS_API void ns_codeview_visible(ns_codeview *view, const ns_codeview_view *v, uint64_t *first, size_t *count);
/* Document switch: snap to row 0, clear selection and hover. */
NS_API void ns_codeview_reset(ns_codeview *view);
/* Jump landing: centre the row (snapping when switching documents) and flash it. */
NS_API void ns_codeview_jump(ns_codeview *view, const ns_codeview_view *v, uint64_t row, uint32_t snap, uint64_t now_ns);
NS_API uint32_t ns_codeview_event(ns_codeview *view, const ns_codeview_view *v, const ns_code_row *rows,
                                  uint64_t first, size_t count, const ns_event *event, ns_code_outcome *out);
/* After NS_CODE_COPY (or any time): copy the selection; rows must cover it. */
NS_API ns_status ns_codeview_copy(ns_app *app, const ns_codeview *view, const ns_code_row *rows, uint64_t first,
                                  size_t count, size_t *copied_bytes);
NS_API ns_status ns_codeview_draw(ns_app *app, ns_codeview *view, const ns_codeview_view *v, const ns_code_row *rows,
                                  uint64_t first, size_t count, uint32_t focused, float scale, uint64_t now_ns);

/* Images (ABI 6): RGBA8 sRGB textures drawn in submission order with quads and text.
 * The caller owns the handle: destroy it before its app, passing the same app.
 * rgba is borrowed for the call and must hold width*height*4 bytes; NULL creates
 * a transparent-black texture. Updates are invalid inside a frame. A draw borrows
 * the image until ns_frame_end, so a destroy inside a frame releases the texture
 * after that frame is submitted. */
typedef struct ns_image ns_image;
NS_API ns_image *ns_image_create(ns_app *app, uint32_t width, uint32_t height, const uint8_t *rgba);
NS_API ns_status ns_image_update(ns_app *app, ns_image *image, const uint8_t *rgba);
NS_API void ns_image_destroy(ns_app *app, ns_image *image);
NS_API ns_status ns_image_size(const ns_image *image, uint32_t *width, uint32_t *height);
/* tint may be NULL (defaults to opaque white). rect is in drawable pixels. */
NS_API ns_status ns_image_draw(ns_app *app, const ns_image *image, const ns_rect *rect,
                               const ns_color *tint);

/* TextArea (ABI 6): multi-line editable UTF-8 text widget with scrolling and selection.
 * shortcut: 16 KiB fixed buffer, upgrade to dynamic buffer if full-file editing is needed in C. */
#define NS_TEXTAREA_CAPACITY 16384u
enum { NS_TEXTAREA_NONE, NS_TEXTAREA_EDITED, NS_TEXTAREA_MOVED,
       NS_TEXTAREA_SUBMITTED, NS_TEXTAREA_CANCELLED, NS_TEXTAREA_COPIED };
typedef struct {
    uint8_t text[NS_TEXTAREA_CAPACITY];
    uint32_t len, caret, anchor;
    uint32_t selecting;
    float preferred_x;
    float scroll_x;
    ns_scroll scroll;
    uint64_t input_ns;
} ns_textarea;
NS_API void ns_textarea_init(ns_textarea *area);
NS_API ns_status ns_textarea_set(ns_textarea *area, const uint8_t *utf8, size_t len);
/* Ctrl+Enter returns SUBMITTED; Escape returns CANCELLED. */
NS_API uint32_t ns_textarea_event(ns_app *app, ns_textarea *area, const ns_rect *rect,
                                  float font_px, const ns_event *event);
NS_API ns_status ns_textarea_draw(ns_app *app, ns_textarea *area, const ns_rect *rect,
                                  float font_px, float scale, uint32_t focused, uint64_t now_ns);
#ifdef __cplusplus
}
#endif
#endif

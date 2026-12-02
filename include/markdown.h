#ifndef NS_MARKDOWN_H
#define NS_MARKDOWN_H

#include "nitrostack.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Read-only Markdown preview. The owned handle copies the source and caches
 * laid-out text runs and decoration quads on ns_markdown_set; drawing only
 * submits cached geometry, with no parsing, layout or allocation.
 *
 * Layout uses the stack's monospace 0.6 em cell, so it does not need an app.
 * Coordinates are logical pixels; draw takes scale = drawable / logical.
 * Source is borrowed for ns_markdown_set only. */
#define NS_MARKDOWN_MAX_SOURCE (4u * 1024u * 1024u)

enum {
    NS_MARKDOWN_BOLD = 1u,
    NS_MARKDOWN_ITALIC = 2u,
    NS_MARKDOWN_LINK = 4u,
    NS_MARKDOWN_CODE = 8u,
    NS_MARKDOWN_STRIKE = 16u,
    NS_MARKDOWN_HEADING = 32u,
    NS_MARKDOWN_QUOTE = 64u
};

typedef struct ns_markdown ns_markdown;

NS_API ns_markdown *ns_markdown_create(void);
NS_API void ns_markdown_destroy(ns_markdown *markdown);
/* Replace the document; width and font_px must be positive. */
NS_API ns_status ns_markdown_set(ns_markdown *markdown, const uint8_t *utf8, size_t len,
                                 float width, float font_px);
NS_API float ns_markdown_height(const ns_markdown *markdown);
NS_API size_t ns_markdown_run_count(const ns_markdown *markdown);
/* Pointer-owned wheel scrolling; returns NS_SCROLL_*. */
NS_API uint32_t ns_markdown_event(ns_markdown *markdown, const ns_rect *rect, const ns_event *event);
/* Document switch: snap the scroll offset to zero. */
NS_API void ns_markdown_reset(ns_markdown *markdown);
/* Advances the scroll spring and requests the next wake while it moves. */
NS_API ns_status ns_markdown_draw(ns_app *app, ns_markdown *markdown, const ns_rect *rect,
                                  float scale, uint64_t now_ns);

#ifdef __cplusplus
}
#endif
#endif

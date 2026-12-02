#include "check.h"
#include "markdown.h"
#include <math.h>

int test_markdown(void)
{
    ns_markdown *md = ns_markdown_create();
    CHECK(md != NULL);
    CHECK(ns_markdown_set(md, NULL, 0, 0, 16) == NS_ERROR);
    CHECK(ns_markdown_set(md, NULL, 0, 600, 0) == NS_ERROR);
    CHECK(ns_markdown_set(md, NULL, 0, 600, 16) == NS_OK);
    CHECK(ns_markdown_height(md) == 0 && ns_markdown_run_count(md) == 0);

    static const uint8_t doc[] =
        "# Heading\n\n"
        "- **bold** and *italic* with a [link](https://example.com)\n"
        "- [x] done `code` &amp; ~~gone~~ ![alt](x.png)\n\n"
        "> quoted line\n\n"
        "```\ncode line\nsecond line\n```\n\n"
        "| left | right |\n| --- | --- |\n| a | b |\n\n"
        "---\n";
    CHECK(ns_markdown_set(md, doc, sizeof doc - 1, 600, 16) == NS_OK);
    CHECK(ns_markdown_run_count(md) > 12);
    CHECK(ns_markdown_height(md) > 200);
    const float tall = ns_markdown_height(md);

    /* Narrowing wraps words and raises the cached height without re-parsing. */
    CHECK(ns_markdown_set(md, doc, sizeof doc - 1, 180, 16) == NS_OK);
    CHECK(ns_markdown_height(md) > tall);

    ns_app *app = ns_test_app();
    ns_rect rect = {40, 20, 600, 200};
    ns_test_allocations = 0;
    ns_test_counting = true;
    CHECK(ns_markdown_draw(app, md, &rect, 2, 1000) == NS_OK);
    CHECK(ns_markdown_event(md, &rect, WHEEL(10, 10, -1)) == NS_SCROLL_NONE);
    ns_markdown_reset(md);
    CHECK(ns_markdown_draw(app, md, &rect, 2, 1001) == NS_OK);
    CHECK(ns_markdown_event(md, &rect, WHEEL(200, 100, -1)) == NS_SCROLL_MOVED);
    ns_markdown_reset(md);
    ns_test_counting = false;

    /* ABI 7 hardening: >16 nested blockquotes (no quote_y OOB), surrogates, CR,
       invalid UTF-8, INFINITY dimensions, and narrow tables. */
    CHECK(ns_markdown_set(md, NULL, 0, INFINITY, 16) == NS_ERROR);
    CHECK(ns_markdown_set(md, NULL, 0, 600, INFINITY) == NS_ERROR);
    static const uint8_t deep[] =
        "> > > > > > > > > > > > > > > > > > > > deep\n\n"
        "surrogate &#xD800; cr &#13; bad \xff\xfe end\r\n\r\n"
        "```\r\ncode\r\nline\r```\r\n\r\n"
        "| a | b |\n| - | - |\n| 1 | 2 |\n";
    CHECK(ns_markdown_set(md, deep, sizeof deep - 1, 20, 16) == NS_OK);
    app = ns_test_app();
    CHECK(ns_markdown_draw(app, md, &rect, 2, 1002) == NS_OK);
    ns_markdown_destroy(md);
    return 0;
}

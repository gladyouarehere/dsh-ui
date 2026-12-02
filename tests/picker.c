#include "check.h"
#include "widgets/picker.h"
#include <limits.h>

static int32_t sc(const char *q, const char *c, uint32_t ws, uint32_t *ok)
{
    int32_t s = INT32_MIN;
    *ok = ns_fuzzy_score((const uint8_t *)q, strlen(q), (const uint8_t *)c, strlen(c), ws, &s);
    return s;
}
#define M(q, c) (sc(q, c, 0, &ok), ok)
#define SC(q, c) (sc(q, c, 0, &ok))

int test_fuzzy(void)
{
    uint32_t ok;
    /* The nine fuzzy.zig oracle tests. */
    CHECK(M("ve.c", "vector.cpp") && M("VEC", "vector.cpp") && M("", "anything") && M("vtr", "vector.cpp"));
    CHECK(!M("cv", "vector.cpp") && !M("vecx", "vector.cpp"));
    const char *cands[] = {"src/hello-world.c", "src/hello world.c", "src/hello_world.c", "src/helicopter/world.c", "src/other.c"};
    for (int i = 0; i < 5; ++i) {
        uint32_t a, b, c;
        int32_t x = sc("helworldc", cands[i], 0, &a), y = sc("hel world c", cands[i], 1, &b), z = sc("  hel\t world  c ", cands[i], 1, &c);
        CHECK(a == b && b == c && (!a || (x == y && y == z)));
    }
    CHECK(sc(" \t\n", "anything", 1, &ok) == 0 && ok);
    CHECK(!M("hel world c", "hello-world.c"));
    CHECK(SC("ve.c", "vector.cpp") > 0 && ok);
    CHECK(SC("run", "run.zig") > SC("run", "rasterize/uniform/network.zig"));
    CHECK(SC("st", "src/state.zig") > SC("st", "abstraction/lost.zig"));
    CHECK(SC("fb", "fooBar") > SC("fb", "foolbar"));
    CHECK(SC("vec", "vec.c") > SC("vec", "a/b/c/d/vec.c"));
    CHECK(SC("Vec", "Vector.zig") > SC("Vec", "vector.zig"));
    CHECK(!M("zzz", "vector.cpp") && SC("", "vector.cpp") == 0 && !M("a", ""));
    static char lng[2049];
    memset(lng, 'a', 2048);
    CHECK(M("aaa", lng) && !M("aaaa", "aa") && M("ab", "a////////b"));
    CHECK(SC("run", "src/editor/run.zig") > SC("run", "src/runtime/loader.zig"));
    CHECK(SC("picker", "src/editor/picker.zig") > SC("picker", "p/i/c/k/e/r/main.zig"));
    CHECK(M("editor", "src/editor/run.zig"));
    const char *paths[] = {"src/editor/run.zig", "src/gpu/vulkan.zig", "src/ui/batcher.zig", "src/editor/graph.zig",
                           "vendor/tree-sitter/lib/src/lib.c", "src/text/shape.zig"};
    int best = -1;
    int32_t bs = INT32_MIN;
    for (int i = 0; i < 6; ++i) {
        int32_t s = sc("vulkan", paths[i], 0, &ok);
        if (ok && s > bs) { bs = s; best = i; }
    }
    CHECK(best == 1);
    return 0;
}

#define E(l, i) {{(const uint8_t *)(l), sizeof(l) - 1}, {0}, (i)}
#define P(e) ns_picker_event(NULL, p, &v, (e), &o)

int test_picker(void)
{
    ns_picker_entry entries[30] = {E("src/editor/run.zig", 1), E("src/gpu/vulkan.zig", 2), E("README.md", 3),
                                   E("src/ui/batcher.zig", 4), E("src/runtime/loader.zig", 5)};
    for (int i = 5; i < 30; ++i) entries[i] = (ns_picker_entry)E("zz/filler.txt", (uint64_t)i + 1);
    ns_picker_view v = {entries, 30, 1, {0, 0, 1000, 700}, 16, {(const uint8_t *)"> ", 2}, {0}};
    ns_picker *p = ns_picker_create(0);
    ns_picker_outcome o;
    CHECK(p && ns_picker_open(p, NULL, 0) == NS_OK);
    /* Empty query: source order, capped panel rows. */
    CHECK(ns_picker_match_count(p, &v) == 30);
    ns_rect r;
    CHECK(ns_picker_rect(p, &v, &r) == NS_OK && r.w == SDL_max(260.0f, 992 * 0.62f) && r.h == 10 + 24 * 13);
    /* Keys: clamp, page, Enter accepts the selected entry. */
    CHECK(P(ACT(NS_ACTION_PREVIOUS)) == NS_PICKER_CONSUMED);
    CHECK(P(ACT(NS_ACTION_PAGE_DOWN)) && P(ACT(NS_ACTION_PAGE_DOWN)) && P(ACT(NS_ACTION_NEXT)));
    CHECK(P(ACT(NS_ACTION_ACCEPT)) == NS_PICKER_ACCEPTED && o.index == 25 && o.id == 26);
    CHECK(p->scroll.spring.target > 0);
    /* Typing ranks fuzzily and resets selection to the best match. */
    CHECK(P(TXT("ru")) == NS_PICKER_QUERY_CHANGED && P(TXT("n")) == NS_PICKER_QUERY_CHANGED);
    CHECK(P(ACT(NS_ACTION_ACCEPT)) == NS_PICKER_ACCEPTED && o.id == 1);
    CHECK(ns_picker_match_count(p, &v) == 3);
    CHECK(P(KEY(SDLK_BACKSPACE, 0, 0)) == NS_PICKER_QUERY_CHANGED && ns_picker_match_count(p, &v) >= 2);
    /* Cached ranking: same generation and query does not re-rank; a new generation does. */
    size_t before = ns_picker_match_count(p, &v);
    entries[2] = (ns_picker_entry)E("ru.txt", 7);
    CHECK(ns_picker_match_count(p, &v) == before);
    v.generation = 2;
    CHECK(ns_picker_match_count(p, &v) == before + 1);
    /* Single click accepts the clicked row; hover only highlights; outside press cancels. */
    CHECK(ns_picker_rect(p, &v, &r) == NS_OK);
    float row_y = r.y + 5 + 24 + 24 + 3; /* second row */
    CHECK(P(EV(NS_MOTION, r.x + 30, row_y)) == NS_PICKER_CONSUMED && p->has_hover && p->hovered == 1);
    CHECK(P(EV(NS_BUTTON_DOWN, r.x + 30, row_y)) == NS_PICKER_ACCEPTED && o.index != SIZE_MAX);
    CHECK(P(EV(NS_BUTTON_DOWN, 1, 690)) == NS_PICKER_CANCELLED);
    CHECK(P(KEY(SDLK_ESCAPE, 0, NS_ACTION_CANCEL)) == NS_PICKER_CANCELLED);
    /* Tab does nothing without the option. */
    CHECK(P(ACT(NS_ACTION_TAB)) == NS_PICKER_CONSUMED);
    ns_picker_destroy(p);

    /* Options: tab into query, create on unmatched Enter, ignore query spaces. */
    p = ns_picker_create(NS_PICKER_TAB_INTO_QUERY | NS_PICKER_CREATE_ON_UNMATCHED_ENTER | NS_PICKER_IGNORE_QUERY_SPACES);
    ns_picker_open(p, (const uint8_t *)"vul kan", 7);
    CHECK(ns_picker_match_count(p, &v) == 1);
    CHECK(P(ACT(NS_ACTION_TAB)) == NS_PICKER_COMPLETED && o.id == 2);
    size_t ql;
    const uint8_t *q = ns_picker_query(p, &ql);
    CHECK(ql == 18 && memcmp(q, "src/gpu/vulkan.zig", 18) == 0);
    ns_picker_open(p, (const uint8_t *)"newfile.c", 9);
    CHECK(P(ACT(NS_ACTION_ACCEPT)) == NS_PICKER_CREATE);
    /* Wheel is smooth (§2) and every other event is consumed while open. */
    ns_picker_open(p, NULL, 0);
    ns_picker_rect(p, &v, &r);
    CHECK(P(WHEEL(r.x + 10, r.y + 60, -1)) == NS_PICKER_CONSUMED && p->scroll.spring.target == 72);
    CHECK(P(KEY(SDLK_F5, 0, 0)) == NS_PICKER_CONSUMED);
    /* Drawing a long path keeps the filename, and allocates nothing. */
    ns_app *app = ns_test_app();
    ns_test_allocations = 0; ns_test_counting = true;
    CHECK(ns_picker_draw(app, p, &v, 2, 1) == NS_OK);
    ns_test_counting = false;
    CHECK(ns_test_allocations == 0);
    ns_picker_destroy(p);
    return 0;
}

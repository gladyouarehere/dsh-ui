#include "internal.h"

#include <stdio.h>
#include <string.h>

int test_args(void);
int test_events(void);
int test_color(void);
int test_capture(void);
int test_batch(void);
int test_text(void);
int test_script(void);
int test_spring(void);
int test_actions(void);
int test_focus(void);
int test_split(void);
int test_scroll(void);
int test_text_rules(void);
int test_textfield(void);
int test_tree(void);
int test_fuzzy(void);
int test_picker(void);
int test_menu(void);
int test_confirm(void);
int test_tabs(void);
int test_notify(void);
int test_codeview(void);
int test_textarea(void);
int test_mesh(void);
int test_markdown(void);

static int test_embedded_font(void)
{
    const unsigned char sfnt[] = {0, 1, 0, 0};
    return ns_font_size >= sizeof sfnt && memcmp(ns_font_data, sfnt, sizeof sfnt) == 0 ? 0 : __LINE__;
}

int main(void)
{
    const struct { const char *name; int (*run)(void); } tests[] = {
        {"embedded font", test_embedded_font},
        {"args", test_args},
        {"events", test_events},
        {"capture", test_capture},
        {"quad batch", test_batch},
        {"analytic text", test_text},
        {"script grammar", test_script},
        {"critical springs", test_spring},
        {"widget actions and theme", test_actions},
        {"pane focus and routing", test_focus},
        {"split", test_split},
        {"scroll view", test_scroll},
        {"text rules", test_text_rules},
        {"text field", test_textfield},
        {"tree view", test_tree},
        {"fuzzy ranking", test_fuzzy},
        {"picker", test_picker},
        {"context menu and menu bar", test_menu},
        {"confirm dialog", test_confirm},
        {"tab strip and tab stack", test_tabs},
        {"toast, progress card, status bar", test_notify},
        {"code view", test_codeview},
        {"text area", test_textarea},
        {"color and HDR", test_color},
        {"mesh", test_mesh},
        {"markdown", test_markdown},
    };
    int failed = 0;
    for (size_t i = 0; i < sizeof tests / sizeof *tests; ++i) {
        int line = tests[i].run();
        if (line) {
            fprintf(stderr, "FAIL: %s (line %d)\n", tests[i].name, line);
            failed = 1;
        } else {
            printf("PASS: %s\n", tests[i].name);
        }
    }
    return failed;
}

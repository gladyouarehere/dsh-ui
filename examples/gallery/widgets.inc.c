/* Widget scenes for the C-6/C-7 gallery. Included by main.c. Coordinates are
 * the 1280x800 logical layout shifted by the letterbox origin. */
static const scene_desc widget_scenes[] = {
    {"split", "04 / Split", "Drag either divider. The rail brightens on hover; sizes clamp to each pane's minimum."},
    {"textfield", "06 / TextField", "Readline keys, select-all on open, Ctrl+P/N history, horizontal scroll. Click a field to edit it."},
    {"tree", "07 / TreeView", "Left: type to find (Explorer). Right: filter field (RE symbols). Click, double-click, arrows, Enter."},
    {"picker", "08 / Picker", "Type to rank fuzzily; arrows/Page move; Enter or a single click accepts; Escape closes; O reopens."},
    {"menu", "09 / ContextMenu + MenuBar", "Right-click for a context menu, click a title for the bar. Up/Down wrap; Enter/Tab choose."},
    {"confirm", "10 / ConfirmDialog", "Y applies at once; N (destructive) only selects, Enter confirms; Escape cancels. C reopens."},
    {"tabs", "11 / TabStrip + TabStack", "Click or Tab cycles; x or middle-click closes; N opens a call tab (re-selects duplicates). Home never closes."},
    {"notify", "12 / Toast, ProgressCard, StatusBar", "T shows a toast (click copies, drag selects); P advances the centred card. Status bar: persistent slots only."},
    {"text", "13 / Text rules", "Hover a word 350 ms; double-click selects; Ctrl+=/- zoom x1.125; J replays the jump flash."},
    {"code", "14 / CodeView", "Read-only panes: wheel, drag-select, double-click a word, hover 350 ms, Ctrl+C, Ctrl+=/- per pane, J jumps."},
    {"scroll", "05 / ScrollView", "Wheel scrolls the list under the pointer; Up/Down move the row and follow with a one-row margin."},
};
#define SCENE_COUNT (WIDGET_FIRST + SDL_arraysize(widget_scenes))
static const scene_desc *scene_info(size_t i)
{
    return i < WIDGET_FIRST ? &scenes[i] : &widget_scenes[i - WIDGET_FIRST];
}

static float OX, OY;
static void widget_origin(float x, float y) { OX = x; OY = y; }
static ns_rect at(float x, float y, float w, float h) { return (ns_rect){OX + x, OY + y, w, h}; }
static ns_color tok(uint32_t t) { ns_color c; ns_theme_color(t, &c); return c; }
static ns_status box(ns_app *app, float s, ns_rect r, uint32_t t)
{
    ns_rect d = {r.x * s, r.y * s, r.w * s, r.h * s};
    ns_color c = tok(t);
    return ns_quad(app, &d, &c);
}
static ns_status text(ns_app *app, float s, float x, float y, float em, const char *str, uint32_t t)
{
    ns_color c = tok(t);
    return ns_text_run(app, x * s, y * s, (const uint8_t *)str, strlen(str), em * s, &c);
}

enum { W_SPLIT, W_TEXTFIELD, W_TREE, W_PICKER, W_MENU, W_CONFIRM, W_TABS, W_NOTIFY, W_TEXT, W_CODE, W_SCROLL };
static struct {
    ns_split outer, inner;
    ns_scroll scroll[2];
    int row;
    ns_textfield field[2];
    int active;
    char status[96];
    ns_tree tree[2];
    uint8_t open[2][32];
    ns_tree_row visible[2][32];
    size_t visible_count[2];
    ns_picker *picker;
    bool picker_open;
    ns_menu menu;
    ns_menubar bar;
    ns_confirm confirm;
    ns_tabstack stack;
    ns_tabstrip buffers;
    size_t buffer_active;
    int opened;
    ns_toast toast;
    ns_progress progress;
    float progress_value;
    uint64_t clock, jump_at;
    ns_hover_word hover;
    float zoom;
    int sel_line;
    ns_codeview code[2];
    size_t sel_a, sel_b;
} W;

/* App-side tree data: depth-first nodes with depths; expansion lives here. */
static const struct { uint32_t depth; uint32_t group; const char *name; } nodes[2][16] = {
    {{0, 1, "src"}, {1, 1, "widgets"}, {2, 0, "split.c"}, {2, 0, "tree.c"}, {2, 0, "textfield.c"},
     {1, 0, "app.c"}, {1, 0, "batch.c"}, {0, 1, "tests"}, {1, 0, "tree.c"}, {1, 0, "run.c"},
     {0, 1, "tools"}, {1, 0, "regress.sh"}, {0, 0, "GOAL.md"}, {0, 0, "Makefile"}, {0, 0, "README.md"}, {0, 0, "PROGRESS.md"}},
    {{0, 1, "libc.so.6"}, {1, 0, "memcpy"}, {1, 0, "malloc"}, {1, 0, "free"}, {0, 1, "fixture"},
     {1, 0, "main"}, {1, 0, "parse_header"}, {1, 0, "read_chunk"}, {1, 0, "checksum"}, {0, 1, "libm.so.6"},
     {1, 0, "sqrt"}, {1, 0, "floor"}, {0, 1, "imports"}, {1, 0, "puts"}, {1, 0, "printf"}, {1, 0, "exit"}},
};
static bool contains_nocase(const char *hay, const uint8_t *q, size_t n)
{
    for (size_t i = 0; hay[i]; ++i) {
        size_t k = 0;
        while (k < n && hay[i + k] && SDL_tolower(hay[i + k]) == SDL_tolower(q[k])) ++k;
        if (k == n) return true;
    }
    return false;
}
static void rebuild_tree(int t)
{
    size_t n = 0;
    const ns_textfield *f = &W.tree[t].filter;
    for (size_t i = 0; i < 16; ++i) {
        const char *name = nodes[t][i].name;
        bool group = nodes[t][i].group;
        uint32_t depth = nodes[t][i].depth;
        if (f->len) { /* RE filter: hits from collapsed groups too, flat at depth 1 */
            if (group || !contains_nocase(name, f->text, f->len)) continue;
            depth = 1;
        } else {
            bool hidden = false; /* hidden when any ancestor group is collapsed */
            for (size_t a = i, want = depth; a-- > 0 && want > 0;)
                if (nodes[t][a].depth < want) { want = nodes[t][a].depth; if (!W.open[t][a]) hidden = true; }
            if (hidden) continue;
        }
        W.visible[t][n++] = (ns_tree_row){i + 1, depth,
            (group ? NS_TREE_GROUP : 0) | (W.open[t][i] ? NS_TREE_EXPANDED : 0) | (t == 0 && i == 3 ? NS_TREE_CURRENT : 0),
            group ? 0 : t ? NS_THEME_SYNTAX_FUNCTION : NS_THEME_DOCKER_ACCENT,
            {(const uint8_t *)name, strlen(name)}};
    }
    W.visible_count[t] = n;
}

static const char *const files[] = {
    "src/app.c", "src/args.c", "src/batch.c", "src/capture.c", "src/events.c", "src/focus.c", "src/font.c",
    "src/present.c", "src/quads_gpu.c", "src/script.c", "src/spring.c", "src/text.c", "src/widgets/draw.h",
    "src/widgets/fuzzy.c", "src/widgets/picker.c", "src/widgets/scroll.c", "src/widgets/split.c",
    "src/widgets/textfield.c", "src/widgets/tree.c", "tests/run.c", "tests/picker.c", "tests/tree.c",
    "examples/gallery/main.c", "examples/gallery/widgets.inc.c", "examples/demo/main.c",
    "tools/visual/regress.sh", "tools/visual/with-routing.sh", "include/nitrostack.h",
    "vendor/fonts/jetbrains-mono-nerd/a/deeply/nested/directory/that/is/far/too/long/JetBrainsMonoNerdFont-Regular.ttf",
    "GOAL.md", "PROGRESS.md", "README.md", "Makefile",
};
static ns_picker_entry picker_entries[SDL_arraysize(files)];
static ns_picker_view picker_view(void)
{
    for (size_t i = 0; i < SDL_arraysize(files); ++i)
        picker_entries[i] = (ns_picker_entry){{(const uint8_t *)files[i], strlen(files[i])}, {0}, i};
    return (ns_picker_view){picker_entries, SDL_arraysize(files), 1, at(80, 200, 1120, 560), 16,
                            {(const uint8_t *)"> ", 2}, {0}};
}

#define STR(x) {(const uint8_t *)(x), sizeof(x) - 1}
static const ns_menu_item ctx_items[] = {
    {STR("Open in File Explorer"), {0}, 1, 0}, {STR("Open in Terminal"), STR("C-t"), 2, 0},
    {{0}, {0}, 0, NS_MENU_SEPARATOR}, {STR("Copy Relative Path"), {0}, 3, 0}, {STR("Copy Absolute Path"), {0}, 4, 0},
    {STR("Rename"), STR("F2"), 5, NS_MENU_DISABLED}, {{0}, {0}, 0, NS_MENU_SEPARATOR}, {STR("Delete (Trash)"), {0}, 6, 0},
};
static const ns_menu_item file_items[] = {{STR("New file"), STR("C-n"), 10, 0}, {STR("Open..."), STR("M-q"), 11, 0}, {STR("Quit"), {0}, 12, 0}};
static const ns_menu_item view_items[] = {{STR("Zoom in"), STR("C-="), 20, 0}, {STR("Zoom out"), STR("C--"), 21, 0}};
static const ns_menu_item help_items[] = {{STR("About nitrostack"), {0}, 30, 0}};
static const ns_menubar_menu bar_menus[] = {{STR("File"), file_items, 3, 1}, {STR("View"), view_items, 2, 2}, {STR("Help"), help_items, 1, 3}};

static const ns_confirm_button confirm_buttons[] = {
    {STR("Yes"), SDLK_Y, 0}, {STR("No"), SDLK_N, NS_CONFIRM_DESTRUCTIVE}, {STR("Never"), SDLK_V, 0}};
static ns_confirm_view confirm_view(void)
{
    return (ns_confirm_view){STR("Save Changes ?"), STR("src/widgets/confirm.c has unsaved changes"),
                             confirm_buttons, 3, at(0, 0, 1280, 800), 18};
}

static const ns_tab buffer_tabs[] = {{STR("main.c"), 0}, {STR("nitrostack.h"), NS_TAB_MODIFIED}, {STR("a_rather_long_file_name_for_ellipsis.c"), 0},
    {STR("Makefile"), 0}, {STR("README.md"), 0}, {STR("PROGRESS.md"), 0}, {STR("GOAL.md"), 0}, {STR("tabs.c"), 0}, {STR("menu.c"), 0}};
static const char *const call_targets[] = {"main", "parse_header", "read_chunk", "checksum", "main"};

static const char *const sample[] = {
    "static int parse_header(const uint8_t *buf, size_t len)",
    "{",
    "    if (len < 16) return -1;",
    "    uint32_t magic = read_u32(buf);",
    "    size_t count = read_u32(buf + 4);",
    "    if (count > len / 8) return -1;",
    "    return checksum(buf, len) == magic ? (int)count : -1;",
    "}",
};
static float text_col(float x, float em) { return x / (em * 0.6f); }

/* CodeView sample data: synthetic assembly rows and a tokenized C function. */
static const char *const asm_ops[] = {"push rbp", "mov rbp, rsp", "sub rsp, 0x20", "mov qword [rbp-0x18], rdi",
    "mov dword [rbp-0x1c], esi", "cmp dword [rbp-0x1c], 0xf", "ja 0x401040", "mov eax, 0xffffffff",
    "jmp 0x401090", "mov rax, qword [rbp-0x18]", "mov rdi, rax", "call read_u32", "mov dword [rbp-0x4], eax",
    "call checksum", "leave", "ret"};
typedef struct { const char *text; uint32_t token; } c_piece;
static const c_piece c_lines[][8] = {
    {{"int", NS_THEME_SYNTAX_TYPE}, {" ", 0}, {"parse_header", NS_THEME_SYNTAX_FUNCTION}, {"(uint8_t *buf, int len)", 0}},
    {{"{", 0}},
    {{"  ", 0}, {"if", NS_THEME_SYNTAX_KEYWORD}, {" (len < ", 0}, {"0x10", NS_THEME_SYNTAX_NUMBER}, {") ", 0}, {"return", NS_THEME_SYNTAX_KEYWORD}, {" -1;", 0}},
    {{"  ", 0}, {"uint", NS_THEME_SYNTAX_TYPE}, {" magic = ", 0}, {"read_u32", NS_THEME_SYNTAX_FUNCTION}, {"(buf);", 0}},
    {{"  ", 0}, {"/* count of 8-byte records */", NS_THEME_SYNTAX_COMMENT}},
    {{"  ", 0}, {"uint", NS_THEME_SYNTAX_TYPE}, {" count = ", 0}, {"read_u32", NS_THEME_SYNTAX_FUNCTION}, {"(buf + 4);", 0}},
    {{"  ", 0}, {"if", NS_THEME_SYNTAX_KEYWORD}, {" (len / 8 < count) ", 0}, {"return", NS_THEME_SYNTAX_KEYWORD}, {" -1;", 0}},
    {{"  ", 0}, {"return", NS_THEME_SYNTAX_KEYWORD}, {" ", 0}, {"checksum", NS_THEME_SYNTAX_FUNCTION}, {"(buf, len) == magic ? count : -1;", 0}},
    {{"}", 0}},
};
#define ASM_ROWS 400
#define C_ROWS SDL_arraysize(c_lines)
static char asm_gutter[64][20];
static char c_text[C_ROWS][128];
static ns_code_span c_spans[C_ROWS][8];
static ns_code_row code_rows[2][64];
static ns_codeview_view code_view(int k)
{
    return (ns_codeview_view){k ? C_ROWS : ASM_ROWS, k ? at(650, 214, 550, 470) : at(80, 214, 550, 470), k ? 0 : 10, 60};
}
static size_t code_fill(int k, uint64_t first, size_t count)
{
    count = SDL_min(count, (size_t)64);
    for (size_t i = 0; i < count; ++i) {
        uint64_t r = first + i;
        if (!k) {
            const char *op = asm_ops[r % SDL_arraysize(asm_ops)];
            snprintf(asm_gutter[i], sizeof asm_gutter[i], "0x%06llx", (unsigned long long)(0x401000 + r * 4));
            code_rows[0][i] = (ns_code_row){{(const uint8_t *)asm_gutter[i], strlen(asm_gutter[i])},
                                            {(const uint8_t *)op, strlen(op)}, NULL, 0,
                                            (r < 32 ? 0 : NS_CODE_ROW_DIM) | (r >= 9 && r <= 11 ? NS_CODE_ROW_TINT : 0)};
        } else {
            size_t len = 0, n = 0;
            for (const c_piece *pc = c_lines[r]; pc < c_lines[r] + 8 && pc->text; ++pc) {
                size_t l = strlen(pc->text);
                memcpy(c_text[r] + len, pc->text, l);
                int32_t mark = strcmp(pc->text, "read_u32") == 0 ? 0 : strcmp(pc->text, "checksum") == 0 ? 3 : -1;
                if (pc->token || mark >= 0) c_spans[r][n++] = (ns_code_span){(uint32_t)len, (uint32_t)(len + l), pc->token ? pc->token : NS_THEME_TEXT, mark};
                len += l;
            }
            code_rows[1][i] = (ns_code_row){{0}, {(const uint8_t *)c_text[r], len}, c_spans[r], n, r == 5 ? NS_CODE_ROW_CURRENT : 0};
        }
    }
    return count;
}

static ns_status widget_init(ns_app *app, size_t w)
{
    (void)app;
    if (w == W_SPLIT) {
        ns_split_init(&W.outer, NS_SPLIT_COLUMNS, 0.3f);
        W.outer.min_first = 200; W.outer.min_second = 300;
        W.outer.hit_first = NS_SPLIT_HIT_LIST;
        ns_split_init(&W.inner, NS_SPLIT_ROWS, 0.35f);
        W.inner.sized = NS_SPLIT_SIZED_SECOND; W.inner.min_first = 120; W.inner.min_second = 80;
        W.inner.gap = 8;
    }
    if (w == W_TEXTFIELD) {
        ns_textfield_init(&W.field[0], NS_TEXTFIELD_SELECT_ALL_ON_OPEN);
        ns_textfield_set(&W.field[0], (const uint8_t *)"FUN_00401020", 12);
        ns_textfield_init(&W.field[1], NS_TEXTFIELD_HISTORY);
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_TREE) {
        for (int t = 0; t < 2; ++t) {
            ns_tree_init(&W.tree[t], t ? NS_TREE_FILTER_FIELD : 0);
            W.open[t][0] = W.open[t][1] = W.open[t][4] = 1;
            rebuild_tree(t);
        }
        ns_focus_set(app, 1);
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_PICKER) {
        if (!W.picker && !(W.picker = ns_picker_create(NS_PICKER_IGNORE_QUERY_SPACES | NS_PICKER_CREATE_ON_UNMATCHED_ENTER)))
            return NS_ERROR;
        W.picker_open = true;
        snprintf(W.status, sizeof W.status, "No outcome yet");
        return ns_picker_open(W.picker, NULL, 0);
    }
    if (w == W_MENU) {
        ns_menubar_init(&W.bar);
        W.menu.open = 0;
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_CONFIRM) {
        ns_confirm_open(&W.confirm, 0);
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_TABS) {
        ns_tabstack_init(&W.stack, NS_TABSTACK_HOME, 1, (const uint8_t *)"Assembly", 8);
        ns_tabstrip_init(&W.buffers);
        W.buffer_active = 0;
        W.opened = 0;
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_NOTIFY) {
        /* A frame-counted clock keeps the spinner, bar and fade deterministic for goldens. */
        W.clock = 1;
        ns_progress_init(&W.progress);
        W.progress_value = 0.25f;
        static const char msg[] = "main decompiled in 412 ms (r2ghidra)";
        ns_toast_show(&W.toast, NS_TOAST_INFO, (const uint8_t *)msg, sizeof msg - 1, W.clock);
    }
    if (w == W_TEXT) {
        W.clock = 1;
        W.jump_at = 0;
        W.zoom = 16;
        W.sel_line = -1;
        ns_hover_word_clear(&W.hover);
    }
    if (w == W_CODE) {
        ns_codeview_init(&W.code[0], 14);
        ns_codeview_init(&W.code[1], 15);
        ns_focus_set(app, 1);
        snprintf(W.status, sizeof W.status, "No outcome yet");
    }
    if (w == W_SCROLL) {
        for (int i = 0; i < 2; ++i) {
            ns_scroll_init(&W.scroll[i]);
            ns_scroll_set_extent(&W.scroll[i], 200 * 28.0f, 468);
        }
        W.row = 0;
    }
    return NS_OK;
}

static ns_status widget_event(ns_app *app, size_t w, const ns_event *e, bool *quit)
{
    if (e->action == NS_ACTION_CANCEL && w != W_TEXTFIELD && w != W_TREE && w != W_PICKER && w != W_MENU && w != W_CONFIRM && w != W_TABS && w != W_NOTIFY && w != W_CODE) *quit = true;
    if (w == W_SPLIT) {
        ns_rect outer = at(80, 214, 1120, 500);
        ns_split_parts p;
        ns_split_layout(&W.outer, &outer, &p);
        uint32_t o = ns_split_event(&W.outer, &outer, e);
        if (!o && !W.outer.dragging) o = ns_split_event(&W.inner, &p.second, e);
        if (o == NS_SPLIT_STARTED) return ns_focus_drag(app, e->button);
    }
    if (w == W_TEXTFIELD) {
        static const ns_string hist[] = {{(const uint8_t *)"build@10.0.0.7", 14}, {(const uint8_t *)"pi@raspberry.local", 18}};
        if (e->type == NS_BUTTON_DOWN)
            for (int i = 0; i < 2; ++i)
                if (e->x >= OX + 80 && e->x < OX + 600 && e->y >= OY + 260 + 120.0f * i && e->y < OY + 300 + 120.0f * i) W.active = i;
        uint32_t o = ns_textfield_event(app, &W.field[W.active], e, hist, 2);
        static const char *names[] = {"none", "edited", "moved", "submitted", "cancelled", "copied"};
        if (o && o != NS_TEXTFIELD_MOVED)
            snprintf(W.status, sizeof W.status, "Field %d: %s", W.active + 1, names[o]);
        if (o == NS_TEXTFIELD_CANCELLED) *quit = false;
        if (o) return NS_OK;
    }
    if (w == W_TREE) {
        const ns_pane panes[] = {{1, at(80, 214, 540, 470)}, {2, at(660, 214, 540, 470)}};
        ns_route route;
        if (ns_focus_route(app, e, panes, 2, NULL, &route) != NS_OK) return NS_ERROR;
        if (route.target != NS_ROUTE_PANE) return NS_OK;
        int t = route.pane - 1;
        ns_tree_outcome o;
        uint32_t k = ns_tree_event(app, &W.tree[t], W.visible[t], W.visible_count[t], &panes[t].rect, 16, e, &o);
        static const char *names[] = {"", "", "toggled", "opened", "activated", "context requested", "filter changed"};
        if (k == NS_TREE_TOGGLED) W.open[t][o.id - 1] = (uint8_t)o.expand;
        if (k >= NS_TREE_TOGGLED) {
            if (o.id) snprintf(W.status, sizeof W.status, "%s: %s %s", t ? "Symbols" : "Explorer", names[k], nodes[t][o.id - 1].name);
            else snprintf(W.status, sizeof W.status, "Symbols: %s", names[k]);
            rebuild_tree(t);
        }
        if (k == NS_TREE_NONE && e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_PICKER) {
        ns_picker_view v = picker_view();
        ns_rect r;
        if (ns_picker_rect(W.picker, &v, &r) != NS_OK) return NS_ERROR;
        ns_route route;
        if (ns_focus_route(app, e, NULL, 0, W.picker_open ? &r : NULL, &route) != NS_OK) return NS_ERROR;
        if (route.target == NS_ROUTE_OVERLAY) {
            ns_picker_outcome o;
            uint32_t k = ns_picker_event(app, W.picker, &v, e, &o);
            if (k == NS_PICKER_ACCEPTED) snprintf(W.status, sizeof W.status, "Accepted %s", files[o.index]);
            if (k == NS_PICKER_CREATE) snprintf(W.status, sizeof W.status, "Create requested");
            if (k == NS_PICKER_ACCEPTED || k == NS_PICKER_CANCELLED || k == NS_PICKER_CREATE) W.picker_open = false;
            if (k == NS_PICKER_CANCELLED) snprintf(W.status, sizeof W.status, "Cancelled");
        } else if (e->type == NS_KEY_DOWN && e->key == SDLK_O) {
            W.picker_open = true;
            return ns_picker_open(W.picker, NULL, 0);
        } else if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_MENU) {
        ns_rect strip = at(80, 200, 1120, 30), bounds = at(0, 0, 1280, 800), area = at(80, 240, 1120, 470);
        uint32_t menu_id = 0, action = 0, k;
        if (W.menu.open) {
            k = ns_menu_event(app, &W.menu, ctx_items, SDL_arraysize(ctx_items), &bounds, 15, e, &action);
            if (k == NS_MENU_CHOSEN) snprintf(W.status, sizeof W.status, "Context: chose action %u", action);
            if (k == NS_MENU_CLOSED) snprintf(W.status, sizeof W.status, "Context menu closed");
            return NS_OK;
        }
        k = ns_menubar_event(app, &W.bar, bar_menus, 3, &strip, &bounds, 15, e, &menu_id, &action);
        if (k == NS_MENU_CHOSEN) snprintf(W.status, sizeof W.status, "Menu bar: menu %u action %u", menu_id, action);
        if (k) return NS_OK;
        if (e->type == NS_BUTTON_DOWN && e->button == SDL_BUTTON_RIGHT && e->x >= area.x && e->y >= area.y &&
            e->x < area.x + area.w && e->y < area.y + area.h)
            ns_menu_open(&W.menu, e->x, e->y);
        else if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_CONFIRM) {
        ns_confirm_view v = confirm_view();
        uint32_t b = 0, k = ns_confirm_event(&W.confirm, &v, e, &b);
        if (k == NS_CONFIRM_CHOSEN) snprintf(W.status, sizeof W.status, "Chosen: %s", (const char *)confirm_buttons[b].label.data);
        if (k == NS_CONFIRM_CANCELLED) snprintf(W.status, sizeof W.status, "Cancelled");
        if (k) return NS_OK;
        if (e->type == NS_KEY_DOWN && e->key == SDLK_C) ns_confirm_open(&W.confirm, 0);
        else if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_TABS) {
        ns_rect brow = at(80, 214, 1120, 26), srow = at(80, 330, 1120, 26);
        size_t i;
        uint32_t k = ns_tabstrip_event(&W.buffers, buffer_tabs, SDL_arraysize(buffer_tabs), &brow, 15, e, &i);
        if (k == NS_TABS_SELECTED) W.buffer_active = i;
        if (k) return NS_OK;
        ns_tabstack_outcome o;
        k = ns_tabstack_event(&W.stack, &srow, 15, e, &o);
        if (k == NS_TABSTACK_CLOSED) snprintf(W.status, sizeof W.status, "Closed tab %llu", (unsigned long long)o.key);
        if (k == NS_TABSTACK_SELECTED) snprintf(W.status, sizeof W.status, "Selected tab %llu%s", (unsigned long long)o.key, o.home_active ? " (home)" : "");
        if (k) return NS_OK;
        if (e->action == NS_ACTION_TAB) ns_tabstack_cycle(&W.stack, (e->mod & SDL_KMOD_SHIFT) ? -1 : 1);
        else if (e->type == NS_KEY_DOWN && e->key == SDLK_N) {
            const char *t = call_targets[W.opened++ % 5];
            char label[48];
            int n = snprintf(label, sizeof label, "calls %s", t);
            uint64_t key = 100;
            for (const char *c = t; *c; ++c) key = key * 31 + (uint8_t)*c;
            if (ns_tabstack_open(&W.stack, key, (const uint8_t *)label, (size_t)n, 1, NULL) != NS_OK) return NS_ERROR;
        } else if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_NOTIFY) {
        ns_rect content = at(80, 196, 1120, 520);
        if (ns_toast_event(app, &W.toast, &content, 15, e)) return NS_OK;
        if (e->type == NS_KEY_DOWN && e->key == SDLK_T) {
            static const char err[] = "error: could not open fixture.bin (permission denied)";
            return ns_toast_show(&W.toast, NS_TOAST_ERROR, (const uint8_t *)err, sizeof err - 1, W.clock);
        }
        if (e->type == NS_KEY_DOWN && e->key == SDLK_P) W.progress_value = SDL_min(1.0f, W.progress_value + 0.25f);
        else if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_TEXT) {
        float lh = SDL_roundf(W.zoom * 1.5f), x0 = OX + 104, y0 = OY + 240;
        int line = (int)SDL_floorf((e->y - y0) / lh);
        size_t col = e->x >= x0 ? (size_t)text_col(e->x - x0, W.zoom) : SIZE_MAX;
        bool on_text = line >= 0 && line < 8 && col < strlen(sample[line]);
        if (e->type == NS_MOTION && on_text)
            ns_hover_word_point(&W.hover, (const uint8_t *)sample[line], strlen(sample[line]), col, W.clock);
        if (e->type == NS_BUTTON_DOWN) { /* a plain click clears; a double-click selects the word */
            W.sel_line = -1;
            if (e->clicks == 2 && on_text &&
                ns_word_at((const uint8_t *)sample[line], strlen(sample[line]), col, &W.sel_a, &W.sel_b)) W.sel_line = line;
        }
        if (e->action == NS_ACTION_ZOOM_IN || e->action == NS_ACTION_ZOOM_OUT) W.zoom = ns_zoom_step(W.zoom, e->action == NS_ACTION_ZOOM_IN ? 1 : -1);
        if (e->action == NS_ACTION_ZOOM_RESET) W.zoom = 16;
        if (e->type == NS_KEY_DOWN && e->key == SDLK_J && !e->mod) W.jump_at = W.clock;
        if (e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_CODE) {
        ns_codeview_view views[2] = {code_view(0), code_view(1)};
        const ns_pane panes[] = {{1, views[0].rect}, {2, views[1].rect}};
        ns_route route;
        if (ns_focus_route(app, e, panes, 2, NULL, &route) != NS_OK) return NS_ERROR;
        if (route.target != NS_ROUTE_PANE) { if (e->action == NS_ACTION_CANCEL) *quit = true; return NS_OK; }
        int k = route.pane - 1;
        uint64_t first;
        size_t count;
        ns_codeview_visible(&W.code[k], &views[k], &first, &count);
        count = code_fill(k, first, count);
        ns_code_outcome o;
        uint32_t r = ns_codeview_event(&W.code[k], &views[k], code_rows[k], first, count, e, &o);
        if (r == NS_CODE_CLICKED || r == NS_CODE_CONTEXT)
            snprintf(W.status, sizeof W.status, "%s %s row %llu col %u", k ? "C" : "asm", r == NS_CODE_CLICKED ? "clicked" : "context",
                     (unsigned long long)o.point.row, o.point.column);
        if (r == NS_CODE_CLICKED && e->button == SDL_BUTTON_LEFT) return ns_focus_drag(app, e->button);
        if (r == NS_CODE_COPY) {
            size_t copied = 0;
            ns_codeview_copy(app, &W.code[k], code_rows[k], first, count, &copied);
            snprintf(W.status, sizeof W.status, "copied %zu bytes", copied);
        }
        if (!r && e->type == NS_KEY_DOWN && e->key == SDLK_J && !e->mod) ns_codeview_jump(&W.code[0], &views[0], 300, 0, e->timestamp_ns);
        else if (!r && e->action == NS_ACTION_CANCEL) *quit = true;
        return NS_OK;
    }
    if (w == W_SCROLL) {
        for (int i = 0; i < 2; ++i) ns_scroll_event(&W.scroll[i], &(ns_rect){OX + 80 + 570.0f * i, OY + 230, 550, 468}, e, 28);
        int moved = e->action == NS_ACTION_NEXT ? 1 : e->action == NS_ACTION_PREVIOUS ? -1 :
                    e->action == NS_ACTION_PAGE_DOWN ? 16 : e->action == NS_ACTION_PAGE_UP ? -16 : 0;
        if (moved) {
            W.row = SDL_clamp(W.row + moved, 0, 199);
            ns_scroll_reveal(&W.scroll[0], W.row * 28.0f, 28, 28);
        }
    }
    return NS_OK;
}

static ns_status pane(ns_app *app, float s, ns_rect r, const char *name)
{
    char buf[64];
    snprintf(buf, sizeof buf, "%s  %.0f x %.0f", name, r.w, r.h);
    if (box(app, s, r, NS_THEME_SURFACE) != NS_OK) return NS_ERROR;
    return text(app, s, r.x + 20, r.y + 36, 18, buf, NS_THEME_TEXT);
}

static ns_status widget_draw(ns_app *app, size_t w, float s, uint64_t now)
{
    (void)now;
    if (w == W_SPLIT) {
        ns_rect outer = at(80, 214, 1120, 500);
        ns_split_parts p, q;
        ns_split_layout(&W.outer, &outer, &p);
        ns_split_layout(&W.inner, &p.second, &q);
        if (pane(app, s, p.first, "Sidebar") != NS_OK || pane(app, s, q.first, "Document") != NS_OK ||
            pane(app, s, q.second, "Terminal") != NS_OK ||
            ns_split_draw(app, &W.outer, &outer, s) != NS_OK ||
            ns_split_draw(app, &W.inner, &p.second, s) != NS_OK) return NS_ERROR;
    }
    if (w == W_TEXTFIELD) {
        static const char *labels[] = {"Rename (select all on open)", "Connect (Ctrl+P / Ctrl+N history)"};
        for (int i = 0; i < 2; ++i) {
            ns_rect r = at(80, 260 + 120.0f * i, 520, 40);
            if (text(app, s, r.x, r.y - 14, 15, labels[i], NS_THEME_TEXT_MUTED) != NS_OK ||
                ns_textfield_draw(app, &W.field[i], &r, 17, s, W.active == i, now) != NS_OK) return NS_ERROR;
        }
        if (text(app, s, OX + 80, OY + 560, 22, W.status, NS_THEME_ACCENT) != NS_OK) return NS_ERROR;
    }
    if (w == W_TREE) {
        const ns_pane panes[] = {{1, at(80, 214, 540, 470)}, {2, at(660, 214, 540, 470)}};
        for (int t = 0; t < 2; ++t)
            if (ns_tree_draw(app, &W.tree[t], W.visible[t], W.visible_count[t], &panes[t].rect, 16, s,
                             ns_focus_get(app) == (uint32_t)t + 1, now) != NS_OK) return NS_ERROR;
        if (ns_focus_draw(app, panes, 2, s, s) != NS_OK ||
            text(app, s, OX + 80, OY + 730, 20, W.status, NS_THEME_ACCENT) != NS_OK) return NS_ERROR;
    }
    if (w == W_PICKER) {
        ns_rect doc = at(80, 200, 1120, 560);
        if (box(app, s, doc, NS_THEME_SURFACE) != NS_OK) return NS_ERROR;
        for (int i = 0; i < 18; ++i)
            if (text(app, s, doc.x + 20, doc.y + 40 + 28.0f * i, 15, "static ns_status draw(ns_app *app, float scale);",
                     NS_THEME_TEXT_MUTED) != NS_OK) return NS_ERROR;
        if (text(app, s, OX + 80, OY + 790, 20, W.status, NS_THEME_ACCENT) != NS_OK) return NS_ERROR;
        if (W.picker_open) {
            ns_picker_view v = picker_view();
            if (ns_picker_draw(app, W.picker, &v, s, now) != NS_OK) return NS_ERROR;
        }
    }
    if (w == W_MENU) {
        ns_rect strip = at(80, 200, 1120, 30), bounds = at(0, 0, 1280, 800), area = at(80, 240, 1120, 470);
        if (box(app, s, area, NS_THEME_SURFACE) != NS_OK ||
            text(app, s, area.x + 24, area.y + 40, 17, "Right-click anywhere in this panel.", NS_THEME_TEXT_MUTED) != NS_OK ||
            text(app, s, OX + 80, OY + 750, 20, W.status, NS_THEME_ACCENT) != NS_OK ||
            ns_menubar_draw(app, &W.bar, bar_menus, 3, &strip, &bounds, 15, s) != NS_OK ||
            ns_menu_draw(app, &W.menu, ctx_items, SDL_arraysize(ctx_items), &bounds, 15, s) != NS_OK) return NS_ERROR;
    }
    if (w == W_CONFIRM) {
        ns_confirm_view v = confirm_view();
        if (text(app, s, OX + 80, OY + 250, 22, W.status, NS_THEME_ACCENT) != NS_OK ||
            ns_confirm_draw(app, &W.confirm, &v, s) != NS_OK) return NS_ERROR;
    }
    if (w == W_TABS) {
        ns_rect brow = at(80, 214, 1120, 26), srow = at(80, 330, 1120, 26), pane = at(80, 356, 1120, 300);
        uint64_t key = 0;
        char line[96];
        ns_tabstack_active_key(&W.stack, &key);
        const ns_tabstack_tab *t = &W.stack.tabs[W.stack.active];
        snprintf(line, sizeof line, "Active pane: %.*s (key %llu)", (int)t->label_len, (const char *)t->label, (unsigned long long)key);
        if (text(app, s, OX + 80, OY + 205, 14, "Buffer tabs (TabStrip, editor geometry)", NS_THEME_TEXT_MUTED) != NS_OK ||
            ns_tabstrip_draw(app, &W.buffers, buffer_tabs, SDL_arraysize(buffer_tabs), W.buffer_active, &brow, 15, s) != NS_OK ||
            text(app, s, OX + 80, OY + 320, 14, "Main-area tabs (TabStack with a permanent home tab)", NS_THEME_TEXT_MUTED) != NS_OK ||
            ns_tabstack_draw(app, &W.stack, &srow, 15, s) != NS_OK || box(app, s, pane, NS_THEME_SURFACE) != NS_OK ||
            text(app, s, pane.x + 24, pane.y + 48, 20, line, NS_THEME_TEXT) != NS_OK ||
            text(app, s, OX + 80, OY + 720, 20, W.status, NS_THEME_ACCENT) != NS_OK) return NS_ERROR;
    }
    if (w == W_NOTIFY) {
        W.clock += 8333333;
        ns_rect content = at(80, 196, 1120, 520), bar = at(80, 716, 1120, ns_statusbar_height(15));
        const ns_string title = STR("Analysing fixture.bin"), detail = STR("decompiling functions  step 2 of 4");
        const ns_string left = STR("project: fixture   mode: assembly"), mid = STR("main"), right = STR("0x401020");
        if (box(app, s, content, NS_THEME_SURFACE) != NS_OK ||
            ns_progress_draw(app, &W.progress, &content, &title, &detail, W.progress_value, 15, s, W.clock) != NS_OK ||
            ns_toast_draw(app, &W.toast, &content, 15, s, W.clock) != NS_OK ||
            ns_statusbar_draw(app, &bar, &left, &mid, &right, 15, s) != NS_OK) return NS_ERROR;
    }
    if (w == W_TEXT) {
        W.clock += 8333333;
        float em = W.zoom, lh = SDL_roundf(em * 1.5f), x0 = OX + 104, y0 = OY + 240, cw = em * 0.6f;
        const uint8_t *word = NULL;
        size_t wl = 0;
        uint64_t wake;
        ns_hover_word_lit(&W.hover, W.clock, &word, &wl, &wake);
        if (box(app, s, at(80, 220, 1120, 460), NS_THEME_SURFACE) != NS_OK) return NS_ERROR;
        float flash = W.jump_at ? ns_jump_flash_alpha(W.clock - W.jump_at) : 0;
        for (int i = 0; i < 8; ++i) {
            const uint8_t *t = (const uint8_t *)sample[i];
            size_t n = strlen(sample[i]);
            float y = y0 + i * lh;
            if (i == 5 && flash > 0) {
                ns_color band = tok(NS_THEME_ACCENT);
                band.a = (uint8_t)(64 * flash);
                ns_rect r = {(OX + 80) * s, y * s, 1120 * s, lh * s};
                if (ns_quad(app, &r, &band) != NS_OK) return NS_ERROR;
            }
            for (size_t at_ = 0; word && (at_ = ns_word_find(t, n, word, wl, at_)) != SIZE_MAX; at_ += wl)
                if (box(app, s, (ns_rect){x0 + at_ * cw, y + 1, wl * cw, lh - 2}, NS_THEME_HOVER_MATCH) != NS_OK) return NS_ERROR;
            if (W.sel_line == i && box(app, s, (ns_rect){x0 + W.sel_a * cw, y, (W.sel_b - W.sel_a) * cw, lh}, NS_THEME_SELECTION) != NS_OK)
                return NS_ERROR;
            if (text(app, s, x0, y + SDL_roundf(em * 1.15f), em, sample[i], NS_THEME_TEXT) != NS_OK) return NS_ERROR;
        }
        char info[96];
        snprintf(info, sizeof info, "font %.0f px   hover %.*s   flash %.2f", em, (int)wl, word ? (const char *)word : "", flash);
        if (text(app, s, OX + 104, OY + 650, 16, info, NS_THEME_ACCENT) != NS_OK) return NS_ERROR;
    }
    if (w == W_CODE) {
        ns_codeview_view views[2] = {code_view(0), code_view(1)};
        const ns_pane panes[] = {{1, views[0].rect}, {2, views[1].rect}};
        for (int k = 0; k < 2; ++k) {
            uint64_t first;
            size_t count;
            ns_codeview_visible(&W.code[k], &views[k], &first, &count);
            count = code_fill(k, first, count);
            if (ns_codeview_draw(app, &W.code[k], &views[k], code_rows[k], first, count, ns_focus_get(app) == (uint32_t)k + 1, s, now) != NS_OK)
                return NS_ERROR;
        }
        if (ns_focus_draw(app, panes, 2, s, s) != NS_OK || text(app, s, OX + 80, OY + 725, 20, W.status, NS_THEME_ACCENT) != NS_OK)
            return NS_ERROR;
    }
    if (w == W_SCROLL) {
        for (int i = 0; i < 2; ++i) {
            ns_rect r = at(80 + 570.0f * i, 230, 550, 468);
            if (ns_scroll_step(&W.scroll[i], now)) ns_frame_wake_at(app, now + 1);
            float off = ns_scroll_offset(&W.scroll[i]);
            ns_rect clip = {r.x * s, r.y * s, r.w * s, r.h * s};
            if (box(app, s, r, NS_THEME_SURFACE) != NS_OK || ns_scissor_push(app, &clip) != NS_OK) return NS_ERROR;
            for (int k = (int)(off / 28); k < 200 && k * 28 - off < r.h; ++k) {
                char buf[48];
                float y = r.y + k * 28 - off;
                if (i == 0 && k == W.row && box(app, s, (ns_rect){r.x, y, r.w, 28}, NS_THEME_SELECTION) != NS_OK) return NS_ERROR;
                snprintf(buf, sizeof buf, "%s row %03d", i ? "Wheel-only" : "Follow", k);
                if (text(app, s, r.x + 16, y + 19, 15, buf, k == W.row && !i ? NS_THEME_TEXT : NS_THEME_TEXT_MUTED) != NS_OK) return NS_ERROR;
            }
            if (ns_scissor_pop(app) != NS_OK) return NS_ERROR;
        }
    }
    return NS_OK;
}

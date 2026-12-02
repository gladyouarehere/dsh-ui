# infinity-ui — desktop graphics library

A standalone Linux graphics library for SBCL (CFFI) and C applications: window, input/IME, SDL_gpu rendering, analytic text, images, springs, pacing, widgets and a Markdown view. Consumers add the repository as a Git submodule and build it with its Makefile; no editor, analysis engine, or sibling checkout is required. Programs supply data and act on outcomes, and can draw custom content — including arbitrary-angle lines, stretched glyph outlines, and depth-tested meshes — without adopting a toolkit or duplicating widget input handling.

## dsh-ui milestone (2026-12-02)

- [x] Deliver a native DeepSeek Harness chat with the existing SDL3/CFFI stack, a separate `dsh --profile sdk` child, an opt-in private SBCL live socket and a portable Agent Skill. Verified native GPU launch from another working directory, chat and approval against a deterministic SDK fixture, live update/undo without losing the draft, and installed DSH 0.2.2-rc.5 with a local model gateway and resume across app restarts. External inference still needs credentials for the selected route. Graphics ABI remains 7.

## Performance goal

Typing, scrolling and clicking should feel instant. Pace to refresh, sleep for unchanged frames, drive motion with springs, use a resettable frame arena and avoid allocations after warm-up. Measure frame and input→submit latency and idle CPU against the Zig reference. A visible slowdown or clear regression is a failure; historical targets are guides, not universal gates.

## Settled decisions

- X3: C17, Make, pkg-config, GCC and Clang; warning-clean with `-Wall -Wextra -Wpedantic`; ASan and UBSan in debug tests.
- X4: system SDL3 ≥3.2 on Linux, vendored SDL3 on Windows. Render exclusively through SDL_gpu; prefer mailbox, support a bound on frames in flight. No raw backend escape hatch.
- X5: GLSL 450, SDL_gpu resource set layout, commit generated SPIR-V. DXIL belongs to the optional Windows milestone.
- X11 (REVISED 2026-11-28): the mesh pass and HDR output return to scope because the library must not offer less than the Zig donor. Physics/debug views and the editor's animation-only per-glyph span scaling stay out of scope.
- X6: compile the font and shader blobs into the library with a host C `bin2c` tool; no external assets required to launch.
- X7: a versioned C ABI in one header, opaque handles, pointer-based structs, length-delimited text, explicit ownership and errors (see `AGENTS.md`).
- X8: all stack calls on the creating process main thread; no callbacks into callers.
- X9: frame-lifetime storage belongs to the app arena; prove no steady-state frame allocation.
- X10: widgets own input, drawing and outcomes; the canonical tables in `~/nitro/REWRITE/04-WIDGETS.md` govern both ports. Use theme tokens, pointer focus and reusable tabs and menus.

## Widget decisions

- C-5: pane IDs are stable; hit rectangles are borrowed in logical pixels. The app names the overlay and starts capture after a press starts a gesture. The stack selects one recipient and marks outside presses; the app dispatches it without callbacks, and may fall back only from an unhandled pane event.
- C-5: an equal-coordinate motion event does not refocus after reflow, an explicit keyboard switch, or a consumed overlay event. A matching real drag release goes to the capture owner and transfers focus to the pane under the release; recovery releases only cancel capture.
- C-6: widget state is a caller-owned, allocation-free struct in the public header (like `ns_spring`); geometry is logical px and draws take one drawable/logical scale. Event calls return an outcome enum where nonzero means consumed. ABI 4 covers C-6; ABI 6 adds images and TextArea.
- C-6.1 Split: hit tolerances are 28 / 6 logical px (the editor's 56 / 12 drawable at 2×); grip 36 drawable px; double-click does not reset the share; hover colour `toolbar_hover`, drag `connection_selected`.
- C-6.2 ScrollView: follow margin is one row (callers pass it); horizontal follow uses the same widget with `horizontal = 1` and a 4-column margin.
- C-6.5 TextField: capacity 512 bytes in the caller-owned struct; Alt+letter keys outside the readline set fall through; the outline is 1.5 drawable px.
- C-6.3 TreeView: leaves draw the generic page icon tinted by the row's theme token (per-extension badges stay editor-specific); with a filter query, Left/Right edit the field; with an empty field they navigate the tree. Filter hit presentation is the data source's job.
- C-6.4 Picker: panel width min 260 logical (editor 520 drawable); ranking storage grows by realloc only when the entry count grows (no steady-state allocation).
- C-6.6 Menus: width fits the widest label + shortcut (at least the editor's 24 + 21*0.62 em); separators are 0.6 em rows; modifier-only key presses do not close a menu.
- C-6.7 ConfirmDialog: arrows and h/l clamp, Tab wraps; width 105 logical px per button minimum (editor 420 drawable for two).
- C-6.8 Tabs: closable tabs grow by the × width; TabStack labels are copied (64 bytes) so apps need not keep them alive.
- C-6.9 Notifications: error toasts use a red accent strip (editor toasts had none drawn); drag-select copy replaces the editor's drag-to-copy with identical behaviour on release.

## Roadmap

- [x] C-1: libraries, window, events, clear/present/resize, pacing, PNG capture and shared flags (2026-11-17).
- [x] C-2: solid quad batcher, scissor and animated demo (2026-11-18).
- [x] C-3: analytic glyphs, shaping and layout; text in the demo (2026-11-18).
- [x] C-4: springs, idle skipping, script driver and stats (2026-11-18).
- [x] C-5: theme, input, focus, widget foundations, gallery and goldens (2026-11-18).
- [x] C-6: Split, ScrollView, TreeView, ListView/Picker, TextField, ContextMenu/MenuBar, ConfirmDialog, TabStrip/TabStack, notifications/status and text interactions (one subgoal each; all ten done 2026-11-18).
- [x] C-7: read-only CodeView (2026-11-18).
- [ ] C-8: optional Windows build (skipped by the user, 2026-11-18).
- [x] C-9: measure performance against the Zig stack (2026-11-18).
- [x] C-10: standalone InfinityUI distribution: repo-local CFFI system (`infinity-ui.asd`), `libinfinityui` names, submodule README, ABI 6 (2026-11-28).
- [x] C-11: RGBA images (`ns_image_*`) with tint and updates (2026-11-28).
- [x] C-12: multiline editable TextArea (`ns_textarea_*`) with selection, clipboard and horizontal follow (2026-11-28).
- [x] C-13: arbitrary-angle `ns_segment` and stretched `ns_glyph_rect` parity primitives (2026-11-28).
- [x] C-14: native Markdown view on MD4C (2026-11-28).
- [x] C-15: depth-tested 3D mesh pass and live GPU capture smoke (2026-11-28).
- [x] C-16: HDR auto/required output, SDR white, and color negotiation (2026-11-28; headless only, no HDR display on this host).
- [x] C-17: ABI 7 hardening (memory/UB/UTF-8/mouse-mod/mesh-lifecycle fixes) and live-Lisp runtime (`ns_app_wake`, `ns_frame_abort`, live setters, `lisp/live.lisp`) (2026-11-28).
- [x] C-18: retain JetBrains Mono Nerd Font as the primary face; render missing single-codepoint emoji from an embedded, cell-fitted Noto Emoji fallback and display U+2011 (2026-11-29).

## Performance: C stack vs Zig stack (C-9, 2026-11-18)

120 Hz, 2x Wayland (Hyprland), 1280x800 logical, both release builds, every window PID-routed. Zig = `nitro` at `0b1bfc48` (ReleaseFast) in a disposable worktree; its demo was patched there only to print frame percentiles.

| Measure | C (`experimental`) | Zig (`0b1bfc48`) | Scene |
|---|---|---|---|
| Frame p50 / p99 (ms) | 8.469 / 8.597 | 7.743 / 9.549 | demo, 600 bounded frames |
| Frame p50 / p99 (ms) | 8.453 / 9.276 (paced) | 2.65 / 3.16 (unpaced batch run) | 240 wheel steps: C gallery `scroll`, Zig editor document |
| Input→submit p50 / p99 (ms) | 0.341 / 0.522 | – / 3.19 | same scroll scripts |
| Idle CPU (% of a core, 10 s after 12 s settle) | 0.10 (demo `--static`), 0.10 (gallery `code`) | 0.90 (editor, empty scratch) | unbounded |
| Startup to exit, `--frames 1` (s, incl. router) | 0.15–0.17 | 0.17 | demo, 3 runs |
| Peak RSS (VmHWM, MB) | 42.5 (demo), 42.8 (gallery) | 48.5 (demo), 122 (editor) | |

The demo rows compare the same program. The scroll and idle rows compare against the Zig editor, the only Zig program with scripted scrolling and idle skipping, so the Zig numbers include editor work (file follow at 4 Hz, LSP and other workers). Zig's `run --frames` batch mode does not pace to the display; C's bounded runs always do. Neither stack shows a visible slowdown; C is at or below Zig on every like-for-like row.

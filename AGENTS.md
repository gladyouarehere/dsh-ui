# dsh-ui — agent handbook

Native Linux chat client for DeepSeek Harness, built on the vendored `infinity-ui` desktop graphics library for Common Lisp (SBCL/CFFI) and C17, Make, pkg-config, SDL3 ≥3.2 and SDL_gpu. The graphics library remains independent of DSH. The desktop shell owns its state on the main thread; SDK and private opt-in live socket I/O run off-thread.

## Read first

1. `GOAL.md` — settled decisions and roadmap.
2. `PROGRESS.md` — Current Status, then the newest log entries.
3. `README.md` — consumer setup and the public workflow.

## Rules

1. One verified goal per session; mark it in `GOAL.md` with the date and prepend a `PROGRESS.md` entry. Past log entries are append-only; only Current Status is edited in place.
2. Public ABI lives in `include/nitrostack.h` (and only feature headers that include it). Export `ns_` symbols only. Bump `NS_API_VERSION` for any struct or signature change and update the CFFI mirrors in `lisp/ffi.lisp` in the same change.
3. Structs travel by pointer; text is UTF-8 plus an explicit length; inputs are borrowed for the call. Caller-owned widget state is allocation-free. Only the picker is an owned handle.
4. No callbacks, varargs, or required function-like macros. Errors use `ns_status` and `ns_last_error(app)`.
5. Only the process main thread creates the app and calls the stack. Workers communicate through app-owned state.
6. No steady-state frame allocation. Coalesce repeated GPU work; cache expensive repeatable work under keys that cover every input, and measure the affected path.
7. Materialize visual changes in the gallery or an example and regenerate goldens only for intended changes. New primitives and widgets need a headless test; GPU paths need a bounded capture smoke.
8. CFFI bindings are part of the deliverable, not an afterthought: a new public function/struct lands in `lisp/ffi.lisp`, `lisp/package.lisp`, and the Lisp test in the same commit.
9. Keep `README.md`'s submodule/build instructions correct and `AGENTS.md`'s commands current.

## Commands

```sh
make -j                          # build/libinfinityui.so, .a, demo, gallery
make test                        # ASan/UBSan headless tests
make test-dsh                    # headless SDK, chat state and live socket
make test-desktop                # GPU chat with fake SDK and live update/undo
make test-desktop-sdk            # real SDK with a local model gateway; run GPU targets serially
bin/dsh-ui                       # launch native chat window (use --offline to skip SDK)
make asan                        # sanitized build of everything
make shaders                     # regenerate committed shaders/bin/*.spv
tools/visual/regress.sh [--update] [--one SCENE]   # PID-routed golden frames
tools/visual/image-smoke.sh      # real GPU RGBA image capture check
tools/visual/with-routing.sh --class nitrostack-mesh-smoke -- build/nitrostack-mesh-smoke --frames 60 --capture /tmp/mesh.png
sbcl --script tests/lisp-test.lisp # CFFI load + ABI/struct behaviour
sbcl --script examples/lisp/demo.lisp
```

Smoke windows go only through `tools/visual/with-routing.sh`; never install a compositor-global rule.

## Layout

```
app/                     native desktop, chat state, SDK transport and live server
bin/                     desktop launcher and local live client
.agents/skills/          portable project skill for live UI changes
include/nitrostack.h     public ABI
lisp/                    ASDF system infinity-ui: package, ffi, helpers, widgets
src/                     app, events, focus, batch, quads_gpu, present, capture,
                         font/text, spring, script; src/widgets/*
shaders/                 GLSL + committed SPIR-V
tests/                   headless C tests, Lisp test
examples/demo, gallery   C consumers; examples/lisp the SBCL consumer
vendor/                  font, stb, Windows SDL (optional)
tools/                   bin2c, routing/golden/regression helpers
```
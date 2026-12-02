# infinity-ui

A Linux desktop graphics library for Common Lisp and C. SBCL calls the same C17 SDL_gpu renderer and widgets as native applications. No editor, analysis engine, web server, or sibling checkout is needed.

## Add to an application

From the application's Git repository:

```sh
git submodule add ssh://git@codeberg.org/waterfall/infinity-ui.git infinity-ui
make -C infinity-ui -j
```

A consumer clone needs `git submodule update --init` followed by `make -C infinity-ui -j`. Building requires Make, a C17 compiler, pkg-config and SDL3 development files (3.2+). The runtime needs a Linux display and an SDL_gpu driver. The font and compiled shaders are embedded. SBCL must be able to load `cffi` via ASDF.

Register the system relative to your application's entry file, not the shell working directory:

```lisp
(require :asdf)
(asdf:load-asd (truename (merge-pathnames "infinity-ui/infinity-ui.asd" *load-truename*)))
(asdf:load-system :infinity-ui)
(iui:ensure-library)
```

`iui:ensure-library` loads `build/libinfinityui.so` relative to the ASDF system and checks its ABI. For a distributed application set `INFINITY_UI_LIBRARY` to the deployed library's absolute pathname. For C, include `nitrostack.h` (the original `ns_*` API) and link with `-Iinfinity-ui/include -Linfinity-ui/build -linfinityui`; make the `.so` discoverable at runtime or link the `.a` with SDL3.

## What is in the box

- Window, input/IME, focus routing, paced frame loop, idle skipping, springs.
- Analytic outline text, sRGB/linear color, RGBA images (`ns_image_*`), arbitrary-angle segments (`ns_segment`) and stretched glyph outlines (`ns_glyph_rect`).
- Embedded JetBrains Mono Nerd Font for text and Nerd Font icons, with embedded monochrome Noto Emoji fallback for individual missing emoji. This is not a shaping engine for joined emoji sequences or flags.
- Optional depth-tested indexed mesh pass for 3D content under the 2D UI (`src/gpu/mesh.h`).
- Widgets: split, scroll view, tree, picker, single-line field, multi-line `ns_textarea`, menus, confirmation, tabs, notifications/status bar, read-only code view, and a native Markdown view on MD4C.
- HDR output (`ns_app_create_color`: off/auto/required, configurable SDR white); SDR is the default.
- The same surface through CFFI; `make test-lisp` verifies every constant, struct offset and exported function against the headers.

## Running and testing

```sh
make -j
make test
make test-lisp
sbcl --script examples/lisp/demo.lisp
./build/nitrostack-gallery --scene code
tools/visual/image-smoke.sh
tools/visual/with-routing.sh --class nitrostack-mesh-smoke -- \
  build/nitrostack-mesh-smoke --frames 60 --capture /tmp/mesh.png
```

`examples/lisp/demo.lisp` shows the frame loop and editable multiline field. `examples/lisp/live-demo.lisp` shows live-coding from SBCL (`iui:run-live-loop`, `iui:call-on-ui-thread`, `iui:wake-ui`, `iui:with-float-traps-masked`, and `ns_frame_abort` error recovery so redefining functions or changing state updates the running window immediately without restarting). `examples/image/` and `tests/mesh_smoke.c` are real-GPU capture checks for images and the depth pass. `examples/gallery/` shows the C event and drawing contracts for the original widget set: splits, scrolling, trees, picker, menus, confirmations, tab stacks, notifications, and read-only code views. `include/nitrostack.h` documents which arguments are owned or borrowed.

Call window, frame and GPU operations on the process main thread. `ns_frame_begin` supplies events valid only until the next begin or window destruction. Route input and submit draws in paint order; `ns_frame_end` submits only when needed. Use `ns_frame_wake_at` while an animation needs another frame. Run model updates and blocking harness work outside this loop; the UI thread should consume results without waiting on workers.

The bundled font is trusted; do not pass untrusted font files to stb_truetype. `THIRD_PARTY.md` records upstream licenses. Historical Nitro benchmarks in `GOAL.md` describe the donor revision, not this distribution.

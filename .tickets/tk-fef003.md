---
id: tk-fef003
type: task
status: done
priority: critical
title: Nitro-Designsystem, Theme-Primitives und Multi-Pane-Workspace-Shell aufbauen
created_at: 2026-12-02T06:56:45Z
updated_at: 2026-12-02T07:52:53Z
created_by: antigravity
tags: ui, design, theme, layout, wave-1
---

## Ziel

Die aktuelle `dsh-ui`-Oberfläche (`app/view.lisp`) arbeitet mit hartcodierten flachen RGB-Rechtecken, einem 73 px hohen Header-Banner und einer einspaltigen Chat-Box — ohne `ns_theme_color`, ohne abgerundete Ecken, ohne Tiefenhierarchie und ohne Multi-Pane-Architektur.

Dieses Ticket schafft die visuelle und architektonische Grundlage nach dem Vorbild von `~/nitro` (und sauberer/live-theming-fähiger als Nitro):
1. Ein zentrales Designsystem (`app/theme.lisp`) mit Nitros 4-stufiger Dark-Obsidian/Slate-Farbhierarchie, abgerundeten Flächen, erhabenen Buttons mit Top-Highlight, Keycap-Pills, Schatten und Hairlines.
2. Eine saubere Multi-Pane-Workspace-Shell (`app/layout.lisp` + Refactor von `app/view.lisp` / `app/package.lisp` / `dsh-ui.asd`) auf Basis von `ns_split`, `ns_focus_route`, `ns_focus_draw` und `ns_statusbar_draw`, mit klar definierten Slot-Hooks, damit die Folgetickets (Explorer, Tabs, Transcript, Composer, Terminal, Overlays) anschließend parallel und konfliktfrei arbeiten können.

## Voraussetzungen

Keine — kann sofort gestartet werden (parallel zum C-`ns_textarea`-Ticket). Keine Änderung am C-ABI (bleibt auf ABI 7).

## Nitro-Referenz

- `~/nitro/src/editor/tree_style.zig` (Z. 6–25 Farbpalette, Z. 40–62 `rounded`/`outline`, Z. 122–130 `raisedButton` mit `toolbar_shadow` + Specular-Highlight `{178, 201, 232, 80}`).
- `~/nitro/src/editor/run.zig` (Z. 1300–1418 Farb- und Geometrie-Konstanten, Z. 12988–13086 kompakte Statusleiste `#181B22` mit Workspace-Chips/Center-Slot/Uhrzeit, Z. 13478–13493 Floating-Terminal-Tab-Geometrie).
- `~/nitro/src/editor/notebook_canvas.zig` (Z. 14–20 dunkle Canvas-Farbe `{17, 21, 29}`, gerundete Karten & Akzent-Streifen).
- `~/nitro/src/gpu/vulkan.zig` (Z. 3163–3182: Editor-Grund `srgb(0.07, 0.07, 0.09)` ≈ `#121217` ergibt tiefes Obsidian statt grauem `#4B4B55`).

## Ist-Zustand in `dsh-ui`

- `app/view.lisp` definiert eigene Konstanten (`+canvas+`, `+panel+`, `+edge+`, …) und übermalt jeden Frame den gesamten Bildschirm mit `(15 20 29)` statt `iui:set-clear-color` + `ns_theme_color` zu nutzen.
- `include/nitrostack.h` und `lisp/ffi.lisp` stellen bereits folgende fertige Widgets bereit, die `app/view.lisp` noch gar nicht nutzt: `ns_theme_color`, `ns_theme_set_color`, `ns_color_set_clear`, `ns_split_*`, `ns_focus_*`, `ns_scroll_*`, `ns_statusbar_draw`, `ns_toast_*`, `ns_picker_*`, `ns_menu_*`, `ns_tabstack_*`.
- **Wichtige bestehende Live-/Test-Verträge (unbedingt erhalten!):**
  - `app/package.lisp` exportiert `#:*heading*`, `#:draw-header`, `#:*desktop-state*`, `#:desktop-state-chat`, `#:desktop-draft-text`, `#:submit-draft`, `#:render-frame`.
  - `tests/dsh-desktop-smoke.py` (Z. 103–176) injiziert Events direkt in `(dispatch-event state layout request iui::*live-app* event)`, wrappet `(draw-header x width)`, liest `*heading*` über `.agents/skills/infinity-ui-live/scripts/{live,restore}-heading.lisp` und prüft `live-status` (`project_root`, `heading`, `draft_length`, `entry_count`, `session_id`, `status`).

## Arbeit

### 1. Designsystem & Zero-Alloc-Zeichenprimitive (`app/theme.lisp`)

- Alle hartcodierten Farblisten in `app/view.lisp` durch eine konsistente Nitro-Farbhierarchie ersetzen, die zur Laufzeit aus `iui:theme-color` (`ns_theme_color`) liest (sodass Live-Änderungen über `ns_theme_set_color` sofort alle Flächen und C-Widgets synchron einfärben):
  - **Tier 0 (Document/Canvas):** `#121217` (`18, 18, 23`) via `iui:set-clear-color` beim Fensterstart (entspricht Nitros echtem sRGB-`0.07/0.07/0.09`-Obsidian).
  - **Tier 1 (Sidebar / Panel Chrome):** `NS_THEME_BACKGROUND` (`23, 27, 35`) und Tab-/Statusleiste `#181B22` (`24, 27, 34`).
  - **Tier 2 (Karten / Inputs / Overlays):** `#1B1F27` (`27, 31, 39`) und `NS_THEME_SURFACE` (`32, 38, 49`) sowie `NS_THEME_TOOLBAR_SURFACE` (`30, 37, 48`).
  - **Tier 3 (Interaktion / Akzente):** `NS_THEME_HOVER` (`34, 42, 55`), `NS_THEME_SELECTION` (`43, 58, 81`), `NS_THEME_BORDER` (`44, 52, 65`), Overlay-Border `#3A4455` (`58, 68, 85`), `NS_THEME_FIELD_FOCUS` (`103, 145, 207`), `NS_THEME_ACCENT` (`143, 180, 246`), `NS_THEME_CREATE_ACCENT` (`153, 230, 173`), Modified-Gold `#E5C07B`, Error-Coral `#E06C75`, Text `#D8D8DC` (`NS_THEME_TEXT`), Bright `#E8E8EC` (`NS_THEME_CARET`), Muted `#8794A6` (`NS_THEME_TEXT_MUTED`).
- Wiederverwendbare Zeichenhelfer mit wiederverwendeten Frame-Scratches (keine unnötigen Per-Quad-Allokationen):
  - `draw-rounded-rect (x y w h color &key (radius 6.0f0))` — portiert Nitros 6 disjunkte horizontale Strip-Paare (`tree_style.zig:42-54`), damit transparente Farben an den Ecken nie überblenden.
  - `draw-outline (x y w h thickness color)` — 1 bis 1,5 Drawable-px Rahmen.
  - `draw-raised-button (x y w h fill border-color)` — exakter Port von `tree_style.raisedButton`: 2 px Drop-Shadow (`NS_THEME_TOOLBAR_SHADOW`), gerundete Border, eingesetzte Füllung, und 1 px oberes Specular-Highlight `(178 201 232 80)`.
  - `draw-keycap (x y label font-px)` — abgerundete `NS_THEME_SURFACE`-Pill mit `0.78×` gedämpfter Shortcut-Beschriftung (wie Nitros `M-e`-Pill).
  - `draw-shadow (x y w h &key (dx 1.5f0) (dy 3.0f0) (alpha 110))` — weicher Elevations-Schatten für schwebende Karten/Menüs.
  - `draw-hairline (x y w h &optional color)` — exakt 1 Drawable-px Trennlinie.
  - `draw-spinner (cx cy radius now-ns &optional color)` — Nitros 8-Punkt-90ms-Spinner (`notify.c:158-167`, `ns_frame_wake_at` für exakten nächsten Tick!).
  - `draw-copy-glyph (x y size color)` — Nitros zweiblättriges Vektor-Copy-Symbol (`run.zig:1617-1633`).
- Typografie-Skala: zentrale Helfer `ui-line-height`, `ui-baseline-offset`, `paint-text-clipped` (mit `ns_scissor_push/pop`), `paint-label` (UTF-8-sichere `…`-Kürzung mittels `ns_text_measure` statt grober Schätzung).

### 2. Multi-Pane-Workspace-Shell & Focus-Routing (`app/layout.lisp` + `app/view.lisp`)

- `desktop-state` (in `app/package.lisp` / `app/main.lisp`) um sauber getrennte Panel-Zustände und native `ns_split`-Structs erweitern (alle fremden C-Structs werden in `start` allokiert und überleben Live-Redefinitionen von `render-frame`!):
  - **Left Split (`explorer-split`, `NS_SPLIT_COLUMNS`)**: linke Sidebar (Standardbreite ~240–260 log. px, `min_first = 180`, `auto_max = 380`, `hit_first = NS_SPLIT_HIT_LIST`, `hit_second = NS_SPLIT_HIT_CONTENT`), per Flag `explorer-visible-p` ein-/ausblendbar (`Alt+E`). Solange das Explorer-Ticket noch nicht gelandet ist, zeigt ein sauber gestylter Placeholder-Slot den Workspace-Namen und `M-e`-Keycap.
  - **Bottom Split (`terminal-split`, `NS_SPLIT_ROWS`, `NS_SPLIT_SIZED_SECOND`)**: ausblendbarer Terminal-Drawer im unteren Bereich (`Alt+M`), standardmäßig eingeklappt; im eingeklappten Zustand wird Nitros kompakter schwebender `▴ Terminal  M-m`-Tab bündig auf der Statusleiste gerendert.
  - **Top Chrome Row**: eine einzige kompakte Zeile (`round(em * 1.5)`, `#181B22`) statt des alten 73 px Banners! Auf der linken Seite (bzw. als linker Tab-/Workspace-Kopf) ruft sie weiterhin `(draw-header x width)` mit `*heading*` auf, sodass Live-Demo & `make test-desktop` ohne Bruch funktionieren; daneben liegt der dedizierte Slot für die Tab-Leiste (`draw-tab-bar`).
  - **Compact Status Bar**: nutzt Nitros exakte Statusleisten-Proportionen (`ns_statusbar_height`, `#181B22`, 1 px obere Hairline): links Status-Dot + Status-Text + Workspace/Session-Chip, mittig (nur wenn Platz reicht) aktiver Kontext/Session-ID, rechts Provider/Modell-Badge + aktuelle Uhrzeit (`HH:MM`).
- **Event-Routing über `ns_focus_route` + `ns_focus_draw`**:
  - Stabile Pane-IDs definieren (`+pane-explorer+`, `+pane-main+`, `+pane-composer+`, `+pane-terminal+`).
  - Overlay-first Dispatch (Hook für spätere Picker/Menüs/Dialoge), Pointer-owned Wheel-Routing, Drag-Capture für `ns_split_event` (beim `NS_SPLIT_STARTED` `ns_focus_drag` setzen), und dezenter Fokusrahmen via `ns_focus_draw`.
- **Saubere Erweiterungspunkte (Hooks)** für parallele Folgetickets in `app/view.lisp` + `dsh-ui.asd`:
  - Klar benannte Funktionen `draw-explorer-pane`, `draw-tab-bar`, `draw-main-pane`, `draw-composer-pane`, `draw-terminal-pane`, `draw-overlays`, `draw-status-bar`, plus korrespondierende Dispatch-Hooks — jedes Folgeticket ersetzt nur seinen eigenen Slot in einer eigenen `app/<modul>.lisp`-Datei.
- Bestehende Chat-Darstellung und Composer in den neuen Main-Pane-Slot überführen und bereits optisch mit `draw-rounded-rect` + Nitro-Tokens aufwerten (volle Transcript-/Composer-Ausbauten folgen in eigenen Tickets).

## Abnahme

- `make test test-lisp test-dsh` und `make test-desktop` laufen komplett grün (inkl. Live-Skill-Apply/Revert auf `*heading*`/`draw-header` und beibehaltenem Entwurf).
- Ein begrenzter GPU-Capture über `tools/visual/with-routing.sh --class dsh-ui -- bin/dsh-ui --offline --frames 30 --capture /tmp/dsh-ui-shell.png` zeigt das tiefe Obsidian-Canvas (`#121217`), die kompakte Top-Chrome-Leiste, die linke Sidebar mit draggable `ns_split`-Grip, die kompakte Nitro-Statusleiste (`#181B22`) und saubere abgerundete Flächen ohne Artefakte.
- In `tests/dsh-chat-test.lisp` (oder einem neuen `tests/dsh-theme-test.lisp`) werden Layout-Berechnung, Split-Clamping und Pane-Focus-Routing headless getestet.

## Log
- 2026-12-02T06:56:45Z [antigravity] created
- 2026-12-02T07:09:58Z [lead] claimed (ttl=2h)
- 2026-12-02T07:52:53Z [lead] done: Obsidian-Theme, Split-/Pane-Fokus, kompakte Chrome und Statusleiste umgesetzt. Layout-Tests und GPU-Shell grün; bestehender Live-Apply/Revert bewahrt den Entwurf.

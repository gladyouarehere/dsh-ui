---
id: tk-e7ff85
type: task
status: done
priority: high
title: Ultra-Clean Composer-Card mit Auto-Grow, @file-/Command-Autocomplete und Prompt-Historie bauen
created_at: 2026-12-02T06:59:10Z
updated_at: 2026-12-02T07:52:53Z
created_by: antigravity
tags: ui, composer, autocomplete, textarea, wave-3
---

## Ziel

Das Schreibfeld für Prompts ist der Ort, an dem der Nutzer in `dsh-ui` die meiste Zeit verbringt — und genau das war sein zentrales Lob an `~/nitro` („Dort wo man Text reinschreiben kann sieht ultra nice aus“). Aktuell ist der Composer in `app/view.lisp` ein flacher, scharfkantiger Kasten mit einem unverbunden daneben schwebenden quadratischen `Send`-Button und losem `Ctrl+Enter`-Text darunter.

Dieses Ticket baut in `app/composer.lisp` eine erstklassige, abgerundete **Composer-Card** auf Basis des aufgewerteten `ns_textarea` (`tk-209f3e`) und des Nitro-Designsystems (`tk-fef003`): mit weichem Spring-Auto-Grow, integriertem Footer mit erhabenem Tactile-Send-Button, Inline-`@file`- & `/command`-Autocomplete-Popup nach Nitros LSP-Completion-Vorbild und Prompt-Historie.

## Voraussetzungen

- Benötigt `tk-fef003` (Designsystem `app/theme.lisp` & Shell mit `draw-composer-pane`-Hook).
- Benötigt `tk-209f3e` (aufgewertetes `ns_textarea` mit `NS_TEXTAREA_WRAP`, Spring-Caret, `ns_textarea_content_height`, Wort-Editing, Undo/Redo, IME & Placeholder).

## Nitro-Referenz

- `~/nitro/src/editor/tree_style.zig` (`rounded`, `raisedButton` mit `toolbar_shadow` + Specular-Highlight, `focus_border`).
- `~/nitro/src/editor/notebook_canvas.zig` (gerundete Karten mit 1 px Rahmen, ruhigem Card-Fill und integrierter Action-Leiste).
- `~/nitro/src/editor/run.zig` (Z. 2073–2120 `completionPanelLayout` und Z. 12911–12985 LSP-Completion-Popup: Positionierung direkt am/über dem Caret, `#1B1F27`-Panel, `#3A4455`-Border, `#2B3A52`-Auswahlzeile, rechtsbündiges Detail-Feld).

## Arbeit

### 1. Gerundete, schwebende Composer-Card (`app/composer.lisp`)

- Einheitliche, abgerundete Card (gleiche zentrierte Maximalbreite wie der Chat-Stream, z. B. bis 920–1040 log. px):
  - Subtiler Drop-Shadow (`draw-shadow`), `#1B1F27`/`NS_THEME_SURFACE`-Körper (`draw-rounded-rect`), 1 px `NS_THEME_BORDER`-Rahmen — bei Fokus sanft hervorgehoben mit 1,5 px `NS_THEME_FIELD_FOCUS` (`#6791CF`).
  - **Spring-animiertes Auto-Grow:** berechnet aus `ns_textarea_content_height` die Zielhöhe zwischen 2 Zeilen (Minimum) und ca. 35 % der Fensterhöhe (Maximum) und fährt sie über ein `ns_spring` (12 Hz) geschmeidig nach; darüber hinaus scrollt das `ns_textarea` weich per Feder mit dezenter Scrollbar!
  - Aktiviere `NS_TEXTAREA_WRAP` + Placeholder: `"Ask DeepSeek Harness…   @ files · / commands · Ctrl+Enter send"` (bzw. `"Write your answer…"` bei aktiven Rückfragen).
  - **Integrierte Composer-Fußzeile** innerhalb der Card (durch dezente 1 px Hairline abgetrennt):
    - **Links:** kompakte abgerundete Kontext-/Attachment-Chips (für erkannte `@pfad`-Mentions im Entwurf, anklickbar zum Entfernen/Öffnen!) + dezenter Modell-/Provider-Chip + ruhige Shortcut-Hints (`Enter ↵ newline`).
    - **Rechts:** taktiler **`draw-raised-button` Send / Answer-Button** (mit `NS_THEME_ACCENT`/`NS_THEME_CONNECTION_ACTIVE`-Fill und Specular-Rim wenn bereit & Entwurf nicht leer; ruhiger `NS_THEME_TOOLBAR_SURFACE` + `NS_THEME_TOOLBAR_DISABLED`-Text wenn leer/offline; klares Busy-Badge mit 8-Punkt-Spinner während ein Agent-Turn läuft) + kleine `Ctrl+Enter`-Keycap-Hint.

### 2. Inline `@file`- & `/command`-Autocomplete-Popup

- Portiere Nitros `completionPanelLayout`-Design (`run.zig:2073-2120`) oberhalb der Composer-Card:
  - **Trigger `@`:** erkennt ein laufendes `@<query>`-Token direkt vor dem Caret, rankt die Workspace-Dateien live über `ns_fuzzy_score`, zeigt bis zu 8 Treffer in einem abgerundeten, beschatteten Popup (`#1B1F27`, Border `#3A4455`, ausgewählte Zeile `#2B3A52`, Pfad links, Verzeichnis/Typ rechts in `muted`).
  - **Trigger `/` am Anfang des Composers:** schlägt verfügbare Slash-Befehle vor (`/resume <session-id>`, `/new`, `/clear`, `/help`, `/copy-session` + native DSH-Kommandos) mit Kurzbeschreibung rechts.
  - **Bedienung:** `↑`/`↓` (`Ctrl+P`/`Ctrl+N`) navigiert, `Tab` oder `Enter` übernimmt den Treffer sauber an der Token-Position (fügt Leerzeichen an und setzt den Caret), `Escape` schließt das Popup ohne den Entwurf zu löschen, Klick akzeptiert direkt.

### 3. Prompt-Historie & volle Kompatibilität

- **Prompt-Historie:** speichert abgesendete Prompts der laufenden Session (max. 64 Einträge); `Alt+↑` / `Alt+↓` (sowie `↑` wenn Cursor in Zeile 0 eines leeren oder gerade aus der Historie geladenen Prompts steht) blättert rückwärts/vorwärts und bewahrt einen noch ungesendeten Entwurf beim Zurückblättern!
- **Vertrags-Sicherung:**
  - `desktop-draft-text`, `(setf desktop-draft-text)`, `submit-draft`, `Ctrl+Enter`-Absenden und das Frage-Antwort-Switching (`draft` vs `answer`) bleiben 100 % kompatibel zu `tests/dsh-desktop-smoke.py` und dem `infinity-ui-live`-Skill!
  - Entwurf bleibt bei Live-Redefinitionen von `render-frame` oder `draw-composer-pane` vollständig erhalten.

## Abnahme

- Headless-Tests (in `make test-dsh`) prüfen `@file`-Token-Erkennung & Ersetzung, `/command`-Matching, Prompt-Historie inkl. Draft-Restore, Auto-Grow-Clamping und unverändertes `submit-draft` / `/resume`-Verhalten.
- `make test test-lisp test-dsh` und `make test-desktop` bestehen vollständig.
- GPU-Captures über `tools/visual/with-routing.sh` zeigen: (1) leere Composer-Card mit Placeholder und erhabenem Button, (2) mehrzeiliger umgebrochener Text mit gewachsener Card und aktivem Fokusrahmen, (3) geöffnetes `@file`-Autocomplete-Popup sauber über der Card gerendert.

## Log
- 2026-12-02T06:59:10Z [antigravity] created
- 2026-12-02T07:10:05Z [composer] claimed (ttl=2h)
- 2026-12-02T07:52:53Z [composer] done: Auto-Grow, Dateichips, Caret-Completion und Prompt-Historie mit Draft-Restore. Headless-Tests und leere, mehrzeilige und Completion-GPU-Szenen grün.

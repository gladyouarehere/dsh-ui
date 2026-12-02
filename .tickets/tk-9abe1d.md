---
id: tk-9abe1d
type: bug
status: open
priority: low
title: Text-input modal ignores theme tokens and has no IME guard for Enter
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, overlays, theme
---

`app/overlays.lisp:517-531`: the text-input modal uses hard-coded RGB values instead of theme tokens (ignores live theming) and submits on Enter even during IME composition.

Acceptance: uses theme tokens from `app/theme.lisp`; Enter ignored while composing; test in `tests/dsh-overlays-test.lisp`.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

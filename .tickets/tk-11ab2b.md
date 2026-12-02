---
id: tk-11ab2b
type: bug
status: open
priority: medium
title: Tab bar Preview segment always truncated to 'Previ...'
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, tabs
---

`app/tabs.lisp:395-402`, `app/tabs.lisp:497-498`: the Preview segment's computed width is ~0.05em (~0.65px) too small, so it is ellipsized at every window width (seen in a live capture of README split view).

Acceptance: width computed from measured text plus padding without rounding loss; label fully visible; regenerate affected goldens (`make test-desktop-visual`) only for this intended change.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

---
id: tk-ac9cc6
type: bug
status: open
priority: low
title: Tab width cache not invalidated when chat becomes :remote
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, tabs
---

`app/tabs.lisp:362-383`: when a chat transitions to `:remote` (label "Chat" -> hostname) the tab width is only recalculated after a resize or tab switch.

Acceptance: label change invalidates the width cache key; test.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

---
id: tk-70f8ef
type: bug
status: open
priority: low
title: Explorer footer text overlaps the Agents button
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, explorer
---

`app/explorer.lisp:1138-1141`: long footer texts (e.g. `find: ... (no match)`) run under the fixed 88px Agents button.

Acceptance: footer text is clipped/ellipsized to the space left of the button; golden or headless check.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

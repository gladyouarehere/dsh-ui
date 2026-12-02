---
id: tk-9f0dcd
type: bug
status: open
priority: medium
title: Markdown preview has no keyboard scrolling and no scrollbar
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, viewer, markdown
---

`app/viewer.lisp:785-790`: in `:preview` mode Up/Down/PageUp/PageDown/Home/End do nothing (only the mouse wheel scrolls) and there is no scrollbar.

Acceptance: keyboard scrolling works like the code view; a scrollbar/indicator is drawn when content overflows; headless test; goldens updated only if intended.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

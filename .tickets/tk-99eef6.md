---
id: tk-99eef6
type: bug
status: open
priority: medium
title: Opening a modal during mouse drag leaves selection stuck
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, selection
---

`app/view.lisp:216-224`: opening a modal (e.g. Alt+X, Ctrl+Shift+F) while the mouse button is held in the composer or code view leaves `ns_textarea.selecting` / `ns_codeview.selecting` set; after closing the modal, plain mouse movement keeps extending the selection.

Acceptance: opening any modal clears active drag/selecting state; test covering it.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

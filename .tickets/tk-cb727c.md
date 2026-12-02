---
id: tk-cb727c
type: bug
status: open
priority: low
title: Find in Files reports :partial instead of :no-match in repos with dotfiles
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: search, ui
---

`app/search-panel.lisp:109-112`: in any git repo with dotfiles (`.gitignore`, `.tickets/`) a 0-hit search always reports `:partial` instead of `:no-match`, because skipped hidden paths count as incomplete.

Acceptance: intentionally skipped paths do not mark the result partial; test.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

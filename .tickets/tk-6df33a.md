---
id: tk-6df33a
type: bug
status: open
priority: high
title: Ctrl+W in terminal closes workspace tab; Ctrl+Q swallowed in terminal
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: ui, terminal, keybindings
---

`app/tabs.lisp:530-531`: the tab bar only exempts `+pane-composer+` from Ctrl+W, not `+pane-terminal+`, so Ctrl+W (bash word-delete) closes workspace tabs. Likewise `app/overlays.lisp:367` swallows Ctrl+Q inside the terminal.

Acceptance: when the terminal pane is focused, Ctrl+W and Ctrl+Q go to the PTY; test in `tests/dsh-tabs-test.lisp` / `tests/dsh-terminal-test.lisp`.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

---
id: tk-425ccf
type: bug
status: open
priority: low
title: dispose-fleet does not join the fleet worker thread
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, threads
---

`app/fleet.lisp:51-54`: `dispose-fleet` signals shutdown but never joins the worker thread, so it can outlive the app state it touches.

Acceptance: worker is stopped and joined (with bounded wait) on dispose; test covers it.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

---
id: tk-0c25df
type: bug
status: open
priority: medium
title: Fleet remote tab duplicates replies on tab switch
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, ui
---

`app/fleet.lisp:107-113`: `list` truncates output to 1024 bytes while `status` returns up to 12000 chars; the string inequality check therefore appends the same output again whenever the tab is switched.

Acceptance: compare by a stable identity (job id + sequence/offset or hash of the full output), not truncated text; headless test; `make test-dsh` green.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

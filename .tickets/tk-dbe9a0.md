---
id: tk-dbe9a0
type: improvement
status: open
priority: medium
title: Fleet panel: add Remove host
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, ui
---

There is no way to remove a host. With the 8-host limit a typo is permanent and an unreachable typo host also triggers the polling busy-lock. Add a Remove host action in the fleet panel (`app/fleet-panel.lisp`, `app/fleet.lisp`) and document it in `docs/vps.md`.

Acceptance: host can be removed and is no longer polled; headless test; docs updated.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

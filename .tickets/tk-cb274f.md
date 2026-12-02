---
id: tk-cb274f
type: bug
status: open
priority: medium
title: Two SSH aliases for the same VPS duplicate all fleet jobs
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, runner
---

`tools/fleet/runner.py:347`: `list` does not filter the user-wide SQLite DB by project path, so two SSH aliases pointing at the same VPS show every job twice. Contradicts `docs/vps.md:30`.

Acceptance: `list` filters by project path (or jobs are deduplicated by host identity); test added; docs/vps.md consistent.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

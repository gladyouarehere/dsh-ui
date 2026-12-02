---
id: tk-bccb74
type: bug
status: open
priority: low
title: start.sh aborts under set -eu when dsh.service does not exist
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: scripts
---

`start.sh:28-30`: with `set -eu`, the script exits hard on systems where `dsh.service` does not exist.

Acceptance: missing unit is detected and skipped with a message; app still launches.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

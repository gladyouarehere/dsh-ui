---
id: tk-da44bf
type: bug
status: open
priority: critical
title: Fleet checkpoint rejects umask-0002 clones and differing file modes
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, checkpoint, vps
---

`tools/fleet/checkpoint.py:131-139` (`_owned()` / `_trust_dir()`) reject group-writable files (0o022). On Ubuntu/Debian/Fedora (umask 0002) `git clone` produces 0775/0664, so verification fails on a standard VPS.
`tools/fleet/checkpoint.py:434-435`: `_snapshot()` hashes the full `st_mode` instead of file type + git executable bit (0o111), so 0600 (laptop) vs 0644 (VPS) on identical content is rejected.

Acceptance:
- Group-writable files owned by the user are accepted (world-writable may still be rejected).
- Snapshot hash covers file type and executable bit only.
- Tests for umask 0002 and 0600-vs-0644 mismatches; `make test-fleet` green.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

---
id: tk-bcce7e
type: bug
status: open
priority: high
title: Failed first handoff permanently blocks the session id on the VPS
created_at: 2026-12-02T18:47:19Z
updated_at: 2026-12-02T18:47:19Z
created_by: claude
tags: fleet, runner, vps
---

`tools/fleet/runner.py:691-715`: `restore_checkpoint()` publishes the session directory irreversibly before dsh is started and `initialize` is verified. If the first attempt fails (e.g. dsh not on PATH, missing API key), every retry fails with `Destination session already exists`.

Acceptance:
- Restore into a staging location; publish only after the dsh handshake (`initialize`) succeeded, or roll back on failure.
- Retry after a failed first attempt succeeds. Test in `tests/fleet-runner-test.py`; `make test-fleet` green.

Source: review in NEON_SUGGESTION.md (2026-12-02). Line numbers refer to the uncommitted working tree at that time; re-verify before fixing.

## Log
- 2026-12-02T18:47:19Z [claude] created

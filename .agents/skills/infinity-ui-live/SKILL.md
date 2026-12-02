---
name: infinity-ui-live
description: Change a running local infinity-ui desktop app without restarting it, for example to update this window, restyle its header, or add a view for tool calls. Use when the user explicitly asks for a live UI change and identifies the enabled local instance.
---

# Live changes to infinity-ui apps

Use the app's documented `infinity-live` client from a local shell. A compatible SBCL app must have started with its live socket explicitly enabled. You need the client path, absolute socket path and app ID from the user or app's launch instructions. For **DeepSeek Harness UI** see [the app reference](references/dsh-ui.md). Otherwise use the target app's own source and docs rather than assuming dsh-ui symbols exist.

The socket grants trusted Lisp evaluation as the desktop user, not as the shell tool's sandbox. **Use it only for the requested UI work**, on the named instance. Never forward the socket, bypass approvals or filesystem restrictions through it, read unrelated user data, or evaluate code copied from an untrusted source. If the socket is not reachable within your permissions, report that instead of changing permissions or trying another socket.

## Inspect, apply, verify, revert

1. Run the client with `--socket PATH --app-id APP status`. Check the reported app ID, project root if supplied, and PID. Record `pid` and `instance_id`; use **both** when pinning further calls. A mismatch means stop and ask which instance is intended.
2. Use `inspect PACKAGE:SYMBOL` with the pinned client and read the matching source file. Check which render definition owns the UI, which state objects must survive, and which change the user wants. `inspect` reports live metadata; the source is the reference for the implementation.
3. Prepare the replacement as a small source diff and put just the reviewed Lisp forms into a separate file. Also prepare the reverse patch or original definition **before** applying. Re-evaluating the render `defun` is enough when the frame loop invokes its symbol; don't reload the whole system, recreate the window or reset the draft/session. Don't do blocking work between frames.
4. Run `eval FILE` using the pinned client. The app evaluates forms on the UI thread between frames, and the server requests a redraw after evaluation. If source evaluation partially failed, inspect the live state before retrying; multiple forms are not a transaction.
5. Run `status` again and check that the PID/instance is unchanged and that the expected UI state changed. If available, use an app-specific capture or ask the user to confirm the visible result; a successful RPC alone is not visual verification. Confirm the draft and session survive without dumping private transcript text.
6. To keep the tested change, apply the reviewed source diff in the project and run its usual tests. Live evaluation alone does not persist to source. To undo, `eval` the prepared reverse file against the same pinned instance, then verify the redraw and state again. If the app restarted, don't silently apply anything to the new PID.

## Install in another project

Copy the complete `infinity-ui-live` directory (including `references/` and `scripts/`) to the target Harness's project-skill directory. For DeepSeek Harness, use `<project>/.agents/skills/infinity-ui-live/`; this repository already ships it there. Start a fresh session in that project. For another Agent Skills-compatible host, use its documented skill location. The skill does not install a client or enable a listener by itself.

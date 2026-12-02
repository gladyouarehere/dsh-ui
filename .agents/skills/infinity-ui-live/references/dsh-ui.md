# DeepSeek Harness UI

From the `dsh-ui` checkout, build with `make -j`. Enable the local listener for this window only:

```sh
live_dir=$(mktemp -d "${XDG_RUNTIME_DIR:-/tmp}/dsh-ui-live.XXXXXX")
bin/dsh-ui --live-socket "$live_dir/ui.sock"
```

Run the client from a second shell. Use the actual absolute socket path printed or passed by the operator; do not guess a path or scan for sockets. Add `--offline` to the launch command if you only need the window and do not want to start DSH. The stock app ID is `dsh-ui`. The absolute socket path must be printable ASCII and at most 107 bytes; if needed, create the private directory under `/tmp`.

```sh
socket=/absolute/private-directory/ui.sock
client=bin/infinity-live
"$client" --socket "$socket" --app-id dsh-ui status
# Take both values from the verified JSON response (not this example).
pid=1234
instance_id=ID_FROM_STATUS
live() { "$client" --socket "$socket" --app-id dsh-ui --pid "$pid" --instance-id "$instance_id" "$@"; }
live inspect 'DSH-UI:DRAW-HEADER'
live eval .agents/skills/infinity-ui-live/scripts/live-heading.lisp
live status
live eval .agents/skills/infinity-ui-live/scripts/restore-heading.lisp
live status
```

The header should gain a `· Live` suffix and then return to its previous value. The original heading is saved in this image only. `status` reports the heading, draft length, visible entry count, and session ID in `state`; do not print the full chat or draft to verify a cosmetic change. Close the app to shut down the socket, then remove the now-empty private directory with `rmdir`.

## Where changes belong

- `app/view.lisp`: `dsh-ui:render-frame` is the frame callback symbol, and `dsh-ui:draw-header` draws `dsh-ui:*heading*`. Replacing a render function here does not replace app state. `app/package.lisp` holds the default heading and native view state. Inspect these before preparing a persistent diff.
- `app/main.lisp`: `dsh-ui:*desktop-state*` is bound on the UI thread, `dsh-ui:desktop-draft-text` accesses the unsent draft, and `dsh-ui:desktop-state-chat` returns the chat model. Keep the existing app and state bindings; don't call `start` or `stop` to apply a view-only change.
- `app/chat.lisp`: the chat model owns the session ID, transcript, and pending approvals/questions. `dsh-ui/chat:chat-state-entries` exposes the terminal-visible rows. Prefer reusing this state to display tool activity rather than adding a second DSH connection.
- `lisp/live.lisp`: call `iui:call-on-ui-thread` before using UI state from any other thread. A remote `eval` is already marshalled there, and applying it requests a redraw via `iui:wake-ui`; never call SDL from a socket/SDK worker. Don't nest a new frame inside the existing renderer.

#!/usr/bin/env python3
"""Exercise the native window through its frame loop and the local live client."""

import argparse
import contextlib
import http.server
import json
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading
import time

ROOT = Path(__file__).resolve().parents[1]
CLIENT = ROOT / "bin/infinity-live"
APP = ROOT / "bin/dsh-ui"
ROUTER = ROOT / "tools/visual/with-routing.sh"
SKILL = ROOT / ".agents/skills/infinity-ui-live"


def until(test, what, timeout=15):
    start = time.monotonic()
    while time.monotonic() - start < timeout:
        value = test()
        if value:
            return value
        time.sleep(0.055)
    raise AssertionError(f"Timed out waiting for {what}")


def lisp_string(text):
    return '"' + text.replace('\\', '\\\\').replace('"', '\\"') + '"'


class Window:
    def __init__(self, base, socket):
        self.base = base
        self.socket = socket
        self.args = [str(CLIENT), "--socket", str(socket), "--app-id", "dsh-ui", "--timeout", "3"]

    def live(self, *args, allow_error=False):
        result = subprocess.run(self.args + list(map(str, args)), text=True, capture_output=True, timeout=6)
        try:
            reply = json.loads(result.stdout)
        except ValueError as exc:
            raise AssertionError(f"Invalid client response: {result.stdout} {result.stderr}") from exc
        if not allow_error:
            assert result.returncode == 0 and reply["ok"], reply
        return reply

    def status(self):
        return self.live("status")["state"]

    def wait_ready(self):
        def ready():
            snapshot = self.status()
            if snapshot["status"] == "Ready":
                return snapshot
            assert snapshot["status"] == "Connecting to DSH…", snapshot
            return None

        return until(ready, "SDK ready")

    def evaluate(self, code, **kwargs):
        file = self.base / "request.lisp"
        file.write_text(code, encoding="utf-8")
        return self.live("eval", file, **kwargs)

    def predicate(self, code):
        return self.evaluate(code)["values"] == ["T"]

    def prompt(self, text):
        assert self.predicate(f'(setf (desktop-draft-text) {lisp_string(text)})\n(smoke-key #x0d #x40)\n(zerop (length (desktop-draft-text)))')

    def wait_idle(self):
        return until(lambda: self.predicate('(not (dsh-ui/chat:chat-state-busy-p (desktop-state-chat *desktop-state*)))'), "agent idle", timeout=30)


@contextlib.contextmanager
def routed(base, *options, env=None):
    socket = base / "ui.sock"
    command = [ROUTER, "--class", "dsh-ui", "--", APP, "--cwd", ROOT, "--live-socket", socket, *options]
    logpath = base / "window.log"
    with logpath.open("w+") as log:
        process = subprocess.Popen(command, cwd=base, env=env, stdout=log, stderr=log)
        window = Window(base, socket)
        try:
            def connection():
                assert process.poll() is None, "window exited before opening its socket"
                if socket.exists():
                    reply = window.live("status", allow_error=True)
                    if reply["ok"]:
                        return reply
                return None

            identity = until(connection, "window status")
            assert Path(identity["state"]["project_root"]) == ROOT
            window.args += ["--pid", str(identity["pid"]), "--instance-id", identity["instance_id"]]
            # Inject native-key events into the same dispatch path used by SDL; this
            # avoids interfering with keyboard focus or the user's desktop session.
            assert window.predicate('''
(defun smoke-key (key &optional (mod 0))
  (let* ((state *desktop-state*) (layout (desktop-state-layout state))
         (request (dsh-ui/chat:chat-state-request (desktop-state-chat state))))
    (cffi:with-foreign-object (event '(:struct iui:ns-event))
      (dotimes (index (cffi:foreign-type-size '(:struct iui:ns-event)))
        (setf (cffi:mem-aref event :unsigned-char index) 0))
      (setf (cffi:foreign-slot-value event '(:struct iui:ns-event) :type) iui:+key-down+
            (cffi:foreign-slot-value event '(:struct iui:ns-event) :key) key
            (cffi:foreign-slot-value event '(:struct iui:ns-event) :mod) mod)
      (dispatch-event state layout request iui::*live-app* event)))
  t)
(and (fboundp 'smoke-key) t)
''')
            yield window
            # Schedule a normal loop exit after the file evaluation's RPC reply.
            window.evaluate('''(let ((app iui::*live-app*))
  (sb-thread:make-thread (lambda () (sleep 0.3) (iui:call-on-ui-thread #'stop :app app))))
t''')
            assert process.wait(timeout=12) == 0
            assert not socket.exists(), "socket entry leaked on normal shutdown"
            log.seek(0)
            log_text = log.read()
            assert "[infinity-ui] Frame error" not in log_text and "leaving it untouched" not in log_text, log_text
        except BaseException:
            log.seek(0)
            print(log.read(), end="", flush=True)
            raise
        finally:
            if process.poll() is None:
                process.send_signal(signal.SIGTERM)
                process.wait(timeout=6)


def fake_smoke(base):
    env = dict(os.environ, DSH_UI_SDK_FAKE_MODE="gui")
    with routed(base, "--dsh", ROOT / "tests/dsh-sdk-fake.py", env=env) as ui:
        ui.wait_ready()
        ui.prompt("Hello, fixture 🌱\nThis is the second line.")
        until(lambda: ui.status()["status"] == "Waiting for permission", "approval card")
        assert ui.predicate('''(and (search "bash" (getf (dsh-ui/chat:chat-state-request
                      (desktop-state-chat *desktop-state*)) :title)) t)''')
        # Down selects the first option; Return activates exactly that option.
        assert ui.predicate("(smoke-key #x40000051) (smoke-key #x0d)")
        ui.wait_idle()
        assert ui.predicate('''(let* ((rows (dsh-ui/chat:chat-state-entries (desktop-state-chat *desktop-state*)))
                (kinds (mapcar #'dsh-ui/chat:chat-entry-kind rows)))
              (and (equal kinds '(:user :tool :system :tool :assistant))
                   (string= (format nil "Hello, fixture 🌱~%This is the second line.")
                            (dsh-ui/chat:chat-entry-text (first rows)))
                   (string= "Hallo vom SDK-Fake!" (dsh-ui/chat:chat-entry-text (car (last rows))))))''')
        active = ui.status()["session_id"]
        assert active.startswith("dsh-ui-")
        # Observe the real draw call as both skill files are evaluated on a busy window.
        assert ui.predicate('''(setf (desktop-draft-text) "Eingabe bleibt 🌱")
(defvar *smoke-headings* nil)
(defvar *smoke-original-header* (symbol-function 'draw-header))
(setf (symbol-function 'draw-header)
      (lambda (x width) (pushnew *heading* *smoke-headings* :test #'equal)
        (funcall *smoke-original-header* x width))) t''')
        original = ui.status()
        assert ui.live("inspect", "DSH-UI:DRAW-HEADER")["fbound"]
        for file, suffix in [("live-heading.lisp", " · Live"), ("restore-heading.lisp", "")]:
            ui.live("eval", SKILL / "scripts" / file)
            heading = original["heading"] + suffix
            until(lambda: ui.predicate(f'(and (member {json.dumps(heading, ensure_ascii=False)} *smoke-headings* :test #\'equal) t)'), "new heading to be drawn")
            updated = ui.status()
            assert updated["heading"] == heading and updated["session_id"] == active
            assert updated["draft_length"] == original["draft_length"] and updated["entry_count"] == original["entry_count"]
        assert ui.predicate('''(setf (symbol-function 'draw-header) *smoke-original-header*)
              (string= "Eingabe bleibt 🌱" (desktop-draft-text))''')
        ui.prompt("/resume existing-session")
        until(lambda: ui.status()["session_id"] == "existing-session", "resume result")
        assert ui.status()["entry_count"] == 1
    print("PASS: native GPU window, SDK fake, input, tools, approval, skill apply/undo, draft, resume")


class Gateway(http.server.BaseHTTPRequestHandler):
    """No credentials or outbound requests: a local Messages-compatible test double."""

    def log_message(self, *_):
        pass

    def do_GET(self):
        data = json.dumps({"data": [{"id": "deepseek-v4-flash", "type": "model", "display_name": "Fixture"}],
                           "has_more": False, "first_id": "deepseek-v4-flash", "last_id": "deepseek-v4-flash"}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        assert self.path == "/v1/messages", self.path
        request = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        self.server.requests.append(request)
        events = [
            {"type": "message_start", "message": {"id": "msg_fixture", "type": "message", "role": "assistant",
                                                  "model": "deepseek-v4-flash", "content": [], "stop_reason": None,
                                                  "usage": {"input_tokens": 9, "output_tokens": 1}}},
            {"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}},
            {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": "Ready from local gateway."}},
            {"type": "content_block_stop", "index": 0},
            {"type": "message_delta", "delta": {"stop_reason": "end_turn", "stop_sequence": None}, "usage": {"output_tokens": 6}},
            {"type": "message_stop"},
        ]
        body = "".join(f"event: {event['type']}\ndata: {json.dumps(event)}\n\n" for event in events).encode()
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def installed_sdk_smoke(base, real_model=False):
    env = dict(os.environ)
    gateway = worker = None
    if not real_model:
        gateway = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Gateway)
        gateway.requests = []
        worker = threading.Thread(target=gateway.serve_forever, daemon=True)
        worker.start()
        home = base / "home"
        home.mkdir(mode=0o700)
        env.update(DSH_HOME=str(home), DEEPSEEK_BASE_URL=f"http://127.0.0.1:{gateway.server_port}",
                   DEEPSEEK_API_KEY="local-test-only-not-a-real-credential")
    try:
        with routed(base, env=env) as ui:
            ui.wait_ready()
            ui.prompt("/permission read-only")
            ui.wait_idle()
            assert ui.status()["status"] == "Ready", ui.status()
            ui.prompt("Reply with READY. Do not use any tools.")
            ui.wait_idle()
            assert ui.status()["status"] == "Ready", ui.status()
            assert ui.predicate('''(let ((row (car (last (dsh-ui/chat:chat-state-entries
                       (desktop-state-chat *desktop-state*))))))
              (and (eq (dsh-ui/chat:chat-entry-kind row) :assistant)
                   (search "ready" (dsh-ui/chat:chat-entry-text row) :test #'char-equal) t))''')
            sid = ui.status()["session_id"]
        with routed(base, env=env) as ui:
            ui.wait_ready()
            ui.prompt(f"/resume {sid}")
            ui.wait_idle()
            assert ui.status()["session_id"] == sid, ui.status()
            ui.prompt("Reply with READY again. Do not use any tools.")
            ui.wait_idle()
            assert ui.status()["status"] == "Ready", ui.status()
        if gateway is not None:
            assert len(gateway.requests) == 2, len(gateway.requests)
            assert "infinity-ui-live" in json.dumps(gateway.requests[0]), "skill missing from the first fresh SDK session"
            assert "Reply with READY. Do not use any tools." in json.dumps(gateway.requests[1]), "previous prompt missing on resume"
    finally:
        if gateway is not None:
            gateway.shutdown()
            worker.join()
            gateway.server_close()
    print("PASS: installed SDK, model turn, session recovery" + ("" if real_model else " and skill discovery (local gateway)"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mode", choices=("fake", "gateway", "real-model"), default="fake")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="dsh-ui-smoke-", dir=os.environ.get("XDG_RUNTIME_DIR", "/tmp")) as tmp:
        base = Path(tmp)
        if args.mode == "fake":
            fake_smoke(base)
        else:
            installed_sdk_smoke(base, args.mode == "real-model")

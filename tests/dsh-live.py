#!/usr/bin/env python3
"""Exercise the Linux developer socket using a separate CLI and a headless SBCL."""

import json
from pathlib import Path
import socket
import stat
import subprocess
import tempfile
import time
import unittest


ROOT = Path(__file__).resolve().parents[1]
CLIENT = ROOT / "bin/infinity-live"
FIXTURE = ROOT / "tests/dsh-live-headless.lisp"
APP_ID = "dsh-ui-test"


def command(mode, path):
    return ["sbcl", "--script", FIXTURE, mode, str(path)]


def wait_for(path, process):
    deadline = time.monotonic() + 8
    while not path.exists():
        if process.poll() is not None:
            out, err = process.communicate()
            raise AssertionError(f"fixture exited {process.returncode}: {out}\n{err}")
        if time.monotonic() >= deadline:
            raise AssertionError(f"fixture did not create {path}")
        time.sleep(0.01)


class LiveTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="infinity-live-", dir="/tmp")
        self.addCleanup(temp.cleanup)
        self.directory = Path(temp.name)
        self.path = self.directory / "ui.sock"

    def cli(self, op, *args, app_id=APP_ID, pid=None, instance=None, path=None, code=None):
        argv = [CLIENT, "--socket", str(path if path is not None else self.path), "--app-id", app_id]
        if pid is not None:
            argv += ["--pid", str(pid)]
        if instance is not None:
            argv += ["--instance-id", instance]
        result = subprocess.run(argv + [op, *args], capture_output=True, text=True, timeout=20)
        try:
            payload = json.loads(result.stdout)
        except ValueError:
            self.fail(f"CLI did not emit JSON (exit {result.returncode}): {result.stdout}\n{result.stderr}")
        self.assertEqual(result.stderr, "")
        self.assertEqual(result.returncode, 0 if code is None else 1, payload)
        self.assertEqual(payload["ok"], code is None, payload)
        self.assertEqual(payload.get("code"), code, payload)
        if code:
            self.assertTrue(payload["error"])
        return payload

    def fixture_check(self, path, mode="check", code=None):
        result = subprocess.run(command(mode, path), capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0 if code is None else 1, result.stderr)
        expected = code or {"check": "STARTED", "disabled": "DISABLED"}[mode]
        self.assertEqual(result.stdout.strip().splitlines()[-1:], [expected], result.stdout)

    def start_fixture(self, path_should_remain=False):
        process = subprocess.Popen(command("serve", self.path), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        self.addCleanup(self.stop_fixture, process, path_should_remain)
        wait_for(self.mark(".ready"), process)
        return process

    def stop_fixture(self, process, path_should_remain):
        if process.poll() is None:
            self.mark(".stop").touch()
        try:
            stdout, stderr = process.communicate(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.communicate()
            self.fail("live fixture did not stop cleanly")
        self.assertEqual(process.returncode, 0, stdout + stderr)
        self.assertEqual(self.path.exists(), path_should_remain)

    def mark(self, suffix):
        return self.path.with_name(self.path.name + suffix)

    def eval_file(self, source, **kwargs):
        file = self.directory / "edit.lisp"
        file.write_text(source, encoding="utf-8")
        return self.cli("eval", str(file), **kwargs)

    def wire(self, body):
        with socket.socket(socket.AF_UNIX) as peer:
            peer.settimeout(16)
            peer.connect(str(self.path))
            peer.sendall(body)
            with peer.makefile("rb") as stream:
                return json.loads(stream.readline())

    def test_not_enabled_no_socket_and_no_discovery(self):
        self.fixture_check(self.path, mode="disabled")
        self.assertFalse(self.path.exists())
        self.cli("status", code="socket_missing")
        self.cli("status", path="relative.sock", code="invalid_socket_path")
        unicode_path = self.directory / "☃.sock"
        self.fixture_check(unicode_path, code="invalid_socket_path")
        self.cli("status", path=unicode_path, code="invalid_socket_path")
        self.assertEqual(list(self.directory.iterdir()), [])
        result = subprocess.run([CLIENT, "status"], capture_output=True, text=True, timeout=5,
                                env={"PATH": "/usr/bin:/bin", "INFINITY_LIVE_SOCKET": str(self.path)})
        self.assertEqual(result.returncode, 1)
        self.assertEqual(json.loads(result.stdout)["code"], "invalid_arguments")

    def test_unsafe_socket_directories_and_existing_entries(self):
        for mode in (0o710, 0o755, 0o777):
            with self.subTest(mode=oct(mode)):
                insecure = self.directory / ("mode" + str(mode))
                insecure.mkdir(mode=0o700)
                insecure.chmod(mode)
                requested = insecure / "ui.sock"
                self.fixture_check(requested, code="insecure_socket")
                self.assertFalse(requested.exists())
                self.cli("status", path=requested, code="insecure_socket")
        shared = self.directory / "shared"
        shared.mkdir(mode=0o700)
        shared.chmod(0o770)
        (shared / "private").mkdir(mode=0o700)
        self.fixture_check(shared / "private/ui.sock", code="insecure_socket")
        alias = self.directory / "alias"
        alias.symlink_to(self.directory, target_is_directory=True)
        self.fixture_check(alias / "ui.sock", code="insecure_socket")
        self.cli("status", path=alias / "ui.sock", code="insecure_socket")
        self.assertFalse(self.path.exists())

        self.path.write_text("keep this regular file")
        self.fixture_check(self.path, code="socket_exists")
        self.cli("status", code="insecure_socket")
        self.assertEqual(self.path.read_text(), "keep this regular file")
        self.path.unlink()
        self.path.symlink_to(self.directory / "target")
        self.fixture_check(self.path, code="socket_exists")
        self.cli("status", code="insecure_socket")
        self.assertTrue(self.path.is_symlink())
        self.path.unlink()
        with socket.socket(socket.AF_UNIX) as stale:
            stale.bind(str(self.path))
        self.path.chmod(0o600)
        self.fixture_check(self.path, code="socket_exists")
        self.cli("status", code="connection_refused")
        self.assertTrue(stat.S_ISSOCK(self.path.lstat().st_mode))

    def test_targeted_eval_redefines_and_recovers_in_same_process(self):
        process = self.start_fixture()
        status = self.cli("status")
        instance = status["instance_id"]
        target = {"pid": process.pid, "instance": instance}
        self.assertEqual((status["protocol"], status["pid"], status["app_id"], status["socket"]),
                         (1, process.pid, APP_ID, str(self.path)))
        self.assertEqual(status["package"], "DSH-LIVE-TEST")
        self.assertEqual(status["state"], {"draft": "preserved draft", "render": "before", "on_ui_thread": True})
        self.assertEqual(stat.S_IMODE(self.path.stat().st_mode), 0o600)
        self.path.chmod(0o660)
        self.cli("status", code="insecure_socket")
        self.path.chmod(0o600)
        self.fixture_check(self.path, code="socket_exists")
        self.cli("status", app_id="different-app", code="target_mismatch")
        self.cli("status", pid=process.pid + 1, code="target_mismatch")
        self.assertEqual(self.cli("inspect", "dsh-live-test::render-probe", **target)["kind"], "function")
        self.cli("inspect", "dsh-live-test:render-probe", code="symbol_not_found")
        self.cli("inspect", "not-existing", code="symbol_not_found")
        self.cli("inspect", "render-probe", "--package", "absent", code="package_not_found")
        no_side_effect = '(setf *draft* "target checks did not prevent this edit")'
        self.eval_file(no_side_effect, code="invalid_arguments")
        self.eval_file(no_side_effect, app_id="different-app", **target, code="target_mismatch")
        self.eval_file(no_side_effect, pid=process.pid, instance="0" * 32, code="target_mismatch")
        self.eval_file(no_side_effect, pid=process.pid + 1, code="target_mismatch")
        message = {"protocol": 1, "app_id": APP_ID, "op": "eval", "code": no_side_effect}
        self.assertEqual(self.wire(json.dumps(message).encode() + b"\n")["code"], "invalid_target")
        self.assertEqual(self.wire(b'invalid JSON\n')["code"], "invalid_request")
        self.assertEqual(self.wire(b' ' * 65537 + b'\n')["code"], "request_too_large")
        self.assertEqual(self.cli("status", **target)["state"], status["state"])

        failure = self.eval_file('(format t "printed before error") (error "broken edit")', **target, code="lisp_error")
        self.assertIn("broken edit", failure["error"])
        self.assertEqual(failure["stdout"], "printed before error")
        self.eval_file("(incomplete", **target, code="lisp_error")
        self.assertIn("direct debugger call",
                      self.eval_file('(invoke-debugger (make-condition \'simple-error :format-control "direct debugger call"))',
                                     **target, code="lisp_error")["error"])
        self.eval_file("; only a comment", **target, code="invalid_request")
        self.eval_file('(setf *status-broken* t)', **target)
        self.assertIn("broken state provider", self.cli("status", **target, code="status_error")["error"])
        reply = self.eval_file('''(assert (iui::on-ui-thread-p))
(setf *status-broken* nil)
(defun render-probe () "after — ☃")
(values (render-probe) *draft*)''', **target)
        self.assertEqual(reply["values"], ['"after — ☃"', '"preserved draft"'])
        saved = self.cli("status", **target)
        self.assertEqual(saved["state"]["render"], "after — ☃")
        self.assertEqual(saved["state"]["draft"], status["state"]["draft"])
        self.assertEqual(saved["pid"], process.pid)

        self.mark(".restart").touch()
        wait_for(self.mark(".restarted"), process)
        current = self.cli("status", pid=process.pid)
        self.assertNotEqual(current["instance_id"], instance)
        self.eval_file(no_side_effect, **target, code="target_mismatch")
        self.assertEqual(self.cli("status", pid=process.pid, instance=current["instance_id"])["state"], saved["state"])

    def test_shutdown_preserves_replacement_socket(self):
        process = self.start_fixture(path_should_remain=True)
        self.path.unlink()
        with socket.socket(socket.AF_UNIX) as replacement:
            replacement.bind(str(self.path))
            self.path.chmod(0o600)
            self.mark(".stop").touch()
            process.wait(timeout=2)
            self.assertTrue(stat.S_ISSOCK(self.path.lstat().st_mode))

    def test_idle_client_does_not_prevent_shutdown(self):
        process = self.start_fixture()
        with socket.socket(socket.AF_UNIX) as peer:
            peer.connect(str(self.path))
            peer.sendall(b'{"op":')
            self.mark(".stop").touch()
            process.wait(timeout=2)
        self.assertFalse(self.path.exists())

    def test_timed_out_queued_eval_is_not_applied_later(self):
        process = self.start_fixture()
        status = self.cli("status", pid=process.pid)
        target = {"pid": process.pid, "instance": status["instance_id"]}
        self.mark(".pause").touch()
        error = self.eval_file('(setf *draft* "applied too late")', **target, code="ui_timeout")
        self.assertIn("cancelled", error["error"])
        self.mark(".pause").unlink()
        self.assertEqual(self.cli("status", **target)["state"], status["state"])


if __name__ == "__main__":
    unittest.main(verbosity=2)

#!/usr/bin/env python3
"""Deterministic subprocess implementing a small fragment of the installed SDK wire."""

import json
import os
import signal
import sys

assert sys.argv[1:] == ["--profile", "sdk"]
for stream in (sys.stdin, sys.stdout, sys.stderr):
    stream.reconfigure(encoding="utf-8")


def emit(**fields):
    print(json.dumps({"jsonrpc": "2.0", **fields}, ensure_ascii=False), flush=True)


def event(session, kind, seq, **data):
    body = {"type": kind, "seq": seq, "time": 1760000000000 + seq, "data": data}
    if kind in ("user/message", "assistant/message", "tool/result"):
        body["surfaceOp"] = "append"
    emit(method="session.event", params={"sessionId": session, "event": body})


def status(session, state):
    emit(method="session.status", params={"sessionId": session, "status": state})


def text(value):
    return {"type": "text", "text": value}


active = None
answers = set()
ignore_shutdown = False
unknown_answered = False
gui = os.environ.get("DSH_UI_SDK_FAKE_MODE") == "gui"
gui_pending = {}
gui_seq = {}


def gui_event(session, kind, **data):
    sequence = gui_seq.get(session, 0)
    event(session, kind, sequence, **data)
    gui_seq[session] = sequence + 1


for line in sys.stdin:
    rpc = json.loads(line)
    assert rpc["jsonrpc"] == "2.0"
    rpc_id = rpc["id"]
    method = rpc.get("method")
    params = rpc.get("params", {})
    if method == "initialize":
        assert params["cwd"].rstrip("/") == os.getcwd()
        assert params["provider"] == "deepseek-official"
        assert params["approvalRequests"] is True
        assert params["capabilities"]["userQuestions"] is True
        if params["model"] == "fail-handshake":
            emit(id=rpc_id, error={"code": -32603, "message": "fake route unavailable"})
            continue
        if params["model"] == "bad-handshake":
            emit(id=rpc_id, result={})
            continue
        if params["model"] == "stall-handshake":
            continue
        ignore_shutdown = params["model"] == "ignore-shutdown"
        ignore_stdin = params["model"] == "ignore-stdin"
        if ignore_shutdown or ignore_stdin:
            signal.signal(signal.SIGTERM, signal.SIG_IGN)
        else:
            # This must not fill a pipe and deadlock initialization. Stderr is
            # intentionally one long non-JSON line.
            print("stderr-only " + "X" * 131072, file=sys.stderr, flush=True)
        emit(id=rpc_id, result={"serverInfo": {"name": "deepseek-harness-sdk-runtime", "version": "0.0.1"}})
        if ignore_stdin:
            while True:
                signal.pause()
    elif method == "session/query":
        session = params["sessionId"]
        assert set(params) == {"sessionId", "contentBlocks"}
        [block] = params["contentBlocks"]
        assert block["type"] == "text"
        prompt = block["text"]
        if gui:
            serial = gui_seq.get(session, 0)
            message_id = f"gui-message-{serial}"
            call_id = f"gui-call-{serial}"
            approval_id = f"gui-approval-{serial}"
            gui_pending[approval_id] = (session, call_id)
            emit(id=rpc_id, result={"kind": "prompt", "messageId": message_id})
            status(session, "running")
            gui_event(session, "user/message", id=message_id, role="user", source={"kind": "user"}, content=[text(prompt)])
            gui_event(session, "tool/call", turn=serial, step=0, callId=call_id, name="bash",
                      arguments=json.dumps({"command": "printf hello"}))
            emit(id=approval_id, method="approval/request", params={"sessionId": session, "toolName": "bash",
                                                                    "callId": call_id, "reason": "Fake SDK smoke test"})
            continue
        if prompt == "crash":
            print("fake child crash after input", file=sys.stderr, flush=True)
            sys.exit(23)
        if prompt == "/example":
            emit(method="session.query.completed", params={"sessionId": session, "commandId": "cmd1",
                                                           "finalResponse": "done", "finishReason": "completed"})
            emit(id=rpc_id, result={"kind": "command", "execution": {"commandId": "cmd1"}})
            continue
        if prompt == "cancel":
            question = {"requestId": "cancel-uuid", "sessionId": session,
                        "questions": [{"id": "c", "question": "Already obsolete?"}]}
            emit(id="c-rpc", method="user-question/ask", params=question)
            emit(method="user-question.cancelled", params={k: question[k] for k in ("requestId", "sessionId")})
            emit(id=rpc_id, result={"kind": "prompt", "messageId": "m-cancel"})
            continue
        assert prompt == "Laß 🌍\n/shutdown payload", prompt
        active = (rpc_id, session)
        # CRLF and a malformed line must not corrupt subsequent frames.
        sys.stdout.write('{"jsonrpc":"2.0","method":"subagent.started","params":{"parentSessionId":"root","childSessionId":"child"}}\r\n')
        print("not-json!", flush=True)
        status(session, "running")
        event(session, "user/message", 0, id="m1", role="user", source={"kind": "user"}, content=[text(prompt)])
        event(session, "tool/call", 1, turn=0, step=0, callId="call1", name="test/tool", arguments='{"x":1}')
        # Intentionally reuse the outbound query id across the opposite
        # direction, then wait for the UI's answers before returning the query.
        emit(id=rpc_id, method="approval/request", params={"sessionId": session, "toolName": "test/tool",
                                                           "callId": "call1", "reason": "test approval"})
        emit(id="q-rpc", method="user-question/ask", params={"requestId": "q-uuid", "sessionId": session,
             "questions": [{"id": "bird", "question": "Choose", "options": [{"label": "Adler"}],
                            "multiSelect": False}]})
        emit(id="unknown-rpc", method="unsupported/host-method", params={})
    elif method == "session/resume":
        if gui or params["sessionId"] == "persisted-id":
            emit(id=rpc_id, result={})
        else:
            emit(id=rpc_id, error={"code": -32603, "message": "fake persisted session not found",
                                  "data": {"sessionId": params["sessionId"]}})
    elif method == "shutdown":
        assert "params" not in rpc
        if ignore_shutdown:
            while True:
                signal.pause()
        emit(id=rpc_id, result={})
        sys.exit(0)
    elif gui and rpc_id in gui_pending:
        session, call_id = gui_pending.pop(rpc_id)
        outcome = rpc["result"]["outcome"]
        assert outcome in ("allowed-once", "rejected", "cancelled")
        allowed = outcome == "allowed-once"
        gui_event(session, "tool/result", turn=0, step=0,
                  message={"role": "tool", "toolCallId": call_id, "content": [text("hello" if allowed else "Befehl nicht ausgeführt")],
                           "isError": not allowed})
        gui_event(session, "assistant/message", turn=0, step=1, stream=[],
                  message={"role": "assistant", "content": [text("Hallo vom SDK-Fake!" if allowed else "Keine Freigabe erteilt.")]})
        gui_event(session, "turn/end", turn=0, reason={"kind": "completed"})
        status(session, "idle")
    elif rpc_id == "unknown-rpc":
        assert rpc["error"]["code"] == -32601
        unknown_answered = True
    else:
        assert active is not None, rpc
        query_id, session = active
        if rpc_id == query_id:
            assert rpc["result"] == {"outcome": "allowed-once"}
            answers.add("approval")
        elif rpc_id == "q-rpc":
            assert rpc["result"] == {"answers": [{"id": "bird", "selected": ["Adler"]}]}
            answers.add("question")
        else:
            raise AssertionError(f"unexpected answer {rpc_id}")
    if active and answers == {"approval", "question"} and unknown_answered:
        query_id, session = active
        emit(id=query_id, result={"kind": "prompt", "messageId": "m1"})
        event(session, "tool/result", 2, turn=0, step=0,
              message={"role": "tool", "toolCallId": "call1", "content": [text("ok")]})
        event(session, "assistant/message", 3, turn=0, step=1, stream=[],
              message={"role": "assistant", "content": [text("Hallo 🌍"), {"type": "reasoning", "text": "reason"}]})
        event(session, "turn/end", 4, turn=0, reason={"kind": "completed"})
        status(session, "idle")
        active = None

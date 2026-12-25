"""Client and MCP adapter behaviour that needs no server: handshake checks,
timeouts, disconnects, bounded queues and malformed tool arguments."""

from __future__ import annotations

import base64
import hashlib
import io
import json
import os
import queue
import shutil
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch

from x3drc.client import (Client, ConnectionClosed, RpcError, StdioTransport, Submission,
                          WebSocketTransport, Writer, _WS_GUID)
from x3drc.mcp import Adapter, serve


class FakeTransport:
    """Answers requests from a script; `drop()` ends the connection."""

    def __init__(self, answer=None):
        self.inbox: "queue.Queue[str | None]" = queue.Queue()
        self.answer = answer or (lambda msg: None)
        self.close_code = None

    def send(self, text: str) -> None:
        reply = self.answer(json.loads(text))
        if reply is not None:
            self.inbox.put(json.dumps(reply))

    def push(self, msg: dict) -> None:
        self.inbox.put(json.dumps(msg))

    def drop(self) -> None:
        self.inbox.put(None)

    def receive(self) -> str:
        text = self.inbox.get()
        if text is None:
            raise ConnectionClosed(1006, "dropped")
        return text

    def close(self) -> None:
        self.drop()


class ArgumentTests(unittest.TestCase):
    def test_one_address_in_place_of_a_list_is_refused_before_it_is_sent(self):
        client = Client(FakeTransport(), hello=False)
        self.addCleanup(client.close)
        for call in (client.read, client.subscribe):
            with self.assertRaisesRegex(TypeError, r"such as \['Lamp#intensity'\]"):
                call("Lamp#intensity")

    def test_every_public_member_has_a_docstring(self):
        import inspect
        import x3drc
        bare = [f"{name}.{member}" for name in x3drc.__all__ if inspect.isclass(cls := getattr(x3drc, name))
                for member in vars(cls) if not member.startswith("_") and not inspect.getdoc(getattr(cls, member))]
        self.assertEqual(bare, [])


def empty_scene(msg):
    if msg["method"] == "scene.query":
        return {"jsonrpc": "2.0", "id": msg["id"], "result": {"nodes": [], "next": None}}
    return None


def tool_error(reply: dict) -> dict:
    assert reply["result"]["isError"], reply
    return json.loads(reply["result"]["content"][0]["text"])["error"]


def submit_answer(msg):
    if msg["method"] == "update.submit":
        return {"jsonrpc": "2.0", "id": msg["id"], "result": {"submission": "s-1"}}
    if msg["method"] in ("events.subscribe",):
        return {"jsonrpc": "2.0", "id": msg["id"], "result": {"subscription": "sub-1", "tick": 0}}
    if msg["method"] == "events.unsubscribe":
        return {"jsonrpc": "2.0", "id": msg["id"], "result": {}}
    return None  # never answered


class ClientRobustness(unittest.TestCase):
    def test_wait_wakes_when_the_connection_drops(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        sub = c.submit([{"op": "set", "at": "A#x", "value": 1}])
        wait = sub._wake.wait

        def drop_while_waiting(timeout):
            t.drop()
            self.assertTrue(wait(timeout), "disconnect did not signal the submission waiter")

        with patch.object(sub._wake, "wait", side_effect=drop_while_waiting):
            with self.assertRaises(ConnectionClosed):
                sub.wait(timeout=10)

    def test_a_request_cut_off_by_a_disconnect_raises_connection_closed(self):
        t = FakeTransport()
        c = Client(t, hello=False)
        t.answer = lambda _: t.drop()
        with self.assertRaises(ConnectionClosed) as closed:
            c.call("scene.read", {"fields": []}, timeout=10)
        self.assertEqual(closed.exception.code, 1006)

    def test_unanswered_request_raises_timeout_error(self):
        c = Client(FakeTransport(), hello=False)
        with self.assertRaises(TimeoutError):
            c.call("scene.read", {"fields": []}, timeout=0.05)
        self.assertEqual(c._pending, {})

    def test_finished_submissions_are_not_kept(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        sub = c.submit([{"op": "set", "at": "A#x", "value": 1}])
        t.push({"jsonrpc": "2.0", "method": "update.status",
                "params": {"submission": "s-1", "state": "processed"}})
        sub.wait(timeout=5)
        self.assertEqual(c._submissions, {})

    def test_notifications_are_bounded(self):
        t = FakeTransport()
        c = Client(t, hello=False, max_notifications=10)
        for i in range(50):
            t.push({"jsonrpc": "2.0", "method": "x.note", "params": {"i": i}})
        t.drop()
        c._reader.join(5)
        self.assertEqual(c.notifications.qsize(), 10)
        self.assertEqual(c.notifications.get_nowait()["params"]["i"], 40)

    def test_subscription_changes_are_bounded(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        sub = c.subscribe(["A#x"], max_changes=10)
        for i in range(50):
            t.push({"jsonrpc": "2.0", "method": "events.frame",
                    "params": {"world": "w-1", "tick": i, "time": i,
                               "changes": [{"sub": "sub-1", "h": "n-1", "field": "x", "value": i}]}})
        t.drop()
        c._reader.join(5)
        self.assertEqual(len(sub.changes), 10)
        self.assertEqual(sub.dropped, 40)
        self.assertEqual(sub.next(timeout=1)["value"], 40)

    def test_on_done_runs_each_callback_once(self):
        calls = []
        for _ in range(200):
            sub = Submission(None, "s-1")
            racer = threading.Thread(target=sub._update, args=({"submission": "s-1", "state": "processed"},))
            racer.start()
            sub.on_done(calls.append)
            racer.join()
        self.assertEqual(len(calls), 200)


    def test_a_change_right_behind_the_subscribe_answer_is_kept(self):
        t = FakeTransport()

        def answer(msg):
            t.push(submit_answer(msg))
            t.push({"jsonrpc": "2.0", "method": "events.frame",
                    "params": {"world": "w-1", "tick": 1, "time": 1,
                               "changes": [{"sub": "sub-1", "h": "n-1", "field": "x", "value": 7}]}})
        t.answer = answer
        sub = Client(t, hello=False).subscribe(["A#x"])
        self.assertEqual(sub.next(timeout=5)["value"], 7)

    def test_next_on_a_dropped_connection_gives_what_is_left_and_then_raises(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        sub = c.subscribe(["A#x"])
        with self.assertRaises(queue.Empty):
            sub.next(timeout=0.01)
        t.push({"jsonrpc": "2.0", "method": "events.frame",
                "params": {"tick": 1, "time": 1, "changes": [{"sub": "sub-1", "value": 1}]}})
        threading.Timer(0.05, t.drop).start()
        self.assertEqual(sub.next(timeout=None)["value"], 1)
        with self.assertRaises(ConnectionClosed):
            sub.next(timeout=None)

    def test_a_failing_callback_leaves_the_connection_open(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        sub = c.submit([])
        errors = []

        def request(_):
            try:
                c.ping()
            except RuntimeError as e:
                errors.append(e)
            raise LookupError("callback")
        sub.on_done(request)
        with self.assertLogs("x3drc", "ERROR"):
            t.push({"jsonrpc": "2.0", "method": "update.status",
                    "params": {"submission": "s-1", "state": "processed"}})
            c._reader.join(0.2)
        self.assertIn("another thread", str(errors[0]))
        self.assertFalse(c.closed)

    def test_a_refused_hello_closes_the_transport(self):
        code = ("import json, sys\nm = json.loads(input())\n"
                "print(json.dumps({'jsonrpc': '2.0', 'id': m['id'], 'error': {'code': -32010}}), flush=True)\n"
                "sys.stdin.read()")
        t = StdioTransport([sys.executable, "-c", code])
        with self.assertRaises(RpcError):
            Client(t)
        self.assertIsNotNone(t.proc.returncode)

    def test_a_request_to_an_ended_process_is_a_closed_connection(self):
        c = Client(StdioTransport([sys.executable, "-c", ""]), hello=False)
        with self.assertRaises(ConnectionClosed):
            c.ping()
        c.close()

    def test_long_stdio_lines(self):
        t = StdioTransport([sys.executable, "-c", "import sys; sys.stdout.reconfigure(newline='\\n')\n"
                            "print('x' * 3000000 + '\\ny\\n' + 'z' * 70000)"])
        self.assertEqual([len(t.receive()) for _ in range(3)], [3000000, 1, 70000])
        t.close()


class TimingOutClient:
    closed = False

    def __init__(self):
        self.fail = True
        self.ops = []

    def submit(self, ops):
        self.ops.append(ops)
        if self.fail:
            raise TimeoutError("no response")
        sub = Submission(self, "s-ok")
        sub._update({"submission": sub.id, "state": "processed"})
        return sub


class WriterTimeouts(unittest.TestCase):
    def test_a_timed_out_batch_is_kept_for_the_next_write(self):
        client = TimingOutClient()
        w = Writer(client)
        w.write("A#x", 1)
        self.assertIsInstance(w.errors[0], TimeoutError)
        self.assertEqual(w.pending, {"A#x": 1})
        client.fail = False
        w.write("B#y", 2)
        w.wait_idle()
        self.assertEqual(client.ops[-1], [{"op": "set", "at": "A#x", "value": 1},
                                          {"op": "set", "at": "B#y", "value": 2}])


class DroppingClient:
    """A Client whose connection drops while the submission waits for its answer."""
    closed = False

    def __init__(self):
        self.ops = []

    def submit(self, ops):
        self.ops.append(ops)
        if len(self.ops) == 1:
            raise ConnectionClosed(1006, "dropped")
        sub = Submission(self, "s-ok")
        sub._update({"submission": sub.id, "state": "processed"})
        return sub


class WriterDisconnects(unittest.TestCase):
    def test_a_batch_cut_off_by_a_disconnect_is_kept(self):
        t = FakeTransport()
        c = Client(t, hello=False)
        t.answer = lambda _: t.drop()
        w = Writer(c)
        w.write("A#x", 1)
        self.assertIsInstance(w.errors[0], ConnectionClosed)
        self.assertEqual(w.pending, {"A#x": 1})

    def test_the_kept_batch_goes_out_with_the_next_write(self):
        client = DroppingClient()
        w = Writer(client)
        w.write("A#x", 1)
        w.write("B#y", 2)
        w.wait_idle()
        self.assertEqual(client.ops[-1], [{"op": "set", "at": "A#x", "value": 1},
                                          {"op": "set", "at": "B#y", "value": 2}])


    def test_writes_after_a_drop_say_so(self):
        t = FakeTransport(submit_answer)
        c = Client(t, hello=False)
        w = Writer(c)
        w.write("A#x", 1)
        t.drop()
        c._reader.join(5)
        with self.assertRaises(ConnectionClosed):
            w.wait_idle(timeout=5)
        with self.assertRaises(ConnectionClosed):
            w.write("A#x", 2)


def fake_upgrade_server(family, host, respond):
    """One connection: reads the upgrade request, answers with `respond(request, key)`."""
    srv = socket.socket(family, socket.SOCK_STREAM)
    srv.bind((host, 0))
    srv.listen(1)
    seen = {}

    def run():
        conn, _ = srv.accept()
        data = b""
        while b"\r\n\r\n" not in data:
            data += conn.recv(4096)
        request = data.decode()
        seen["request"] = request
        key = next(line.split(":", 1)[1].strip() for line in request.split("\r\n")
                   if line.lower().startswith("sec-websocket-key:"))
        conn.sendall(respond(request, key).encode())
        conn.close()
        srv.close()

    threading.Thread(target=run, daemon=True).start()
    return srv.getsockname()[1], seen


def accept_of(key):
    return base64.b64encode(hashlib.sha1((key + _WS_GUID).encode()).digest()).decode()


def upgrade(accept, protocol="x3drc.0"):
    lines = ["HTTP/1.1 101 Switching Protocols", "Upgrade: websocket", "Connection: Upgrade",
             f"Sec-WebSocket-Accept: {accept}"]
    if protocol:
        lines.append(f"Sec-WebSocket-Protocol: {protocol}")
    return "\r\n".join(lines) + "\r\n\r\n"


class Handshake(unittest.TestCase):
    def test_a_wrong_accept_key_is_refused(self):
        port, _ = fake_upgrade_server(socket.AF_INET, "127.0.0.1", lambda r, k: upgrade("bm90IGl0"))
        with self.assertRaisesRegex(ConnectionClosed, "Sec-WebSocket-Accept"):
            WebSocketTransport(f"ws://127.0.0.1:{port}/x3drc")

    def test_a_refused_upgrade_says_why(self):
        for answer, message in (
                ("HTTP/1.1 403 Forbidden\r\nContent-Length: 20\r\n\r\nhost is not allowed\n",
                 "connection closed: upgrade refused: HTTP/1.1 403 Forbidden: host is not allowed"),
                ("HTTP/1.1 200 OK\r\n\r\n<!doctype html>", "connection closed: upgrade refused: HTTP/1.1 200 OK"),
                ("SSH-2.0-OpenSSH_9.6\r\n", "connection closed: the server's answer is not a WebSocket upgrade")):
            with self.subTest(answer=answer):
                port, _ = fake_upgrade_server(socket.AF_INET, "127.0.0.1", lambda r, k: answer)
                with self.assertRaises(ConnectionClosed) as e:
                    WebSocketTransport(f"ws://127.0.0.1:{port}/x3drc")
                self.assertEqual(str(e.exception), message)

    def test_a_missing_subprotocol_is_refused(self):
        port, _ = fake_upgrade_server(socket.AF_INET, "127.0.0.1",
                                      lambda r, k: upgrade(accept_of(k), protocol=None))
        with self.assertRaisesRegex(ConnectionClosed, "subprotocol"):
            WebSocketTransport(f"ws://127.0.0.1:{port}/x3drc")

    def test_a_correct_answer_is_accepted(self):
        port, _ = fake_upgrade_server(socket.AF_INET, "127.0.0.1", lambda r, k: upgrade(accept_of(k)))
        t = WebSocketTransport(f"ws://127.0.0.1:{port}/x3drc")
        self.assertEqual(t.subprotocol, "x3drc.0")
        t.sock.close()

    @unittest.skipUnless(socket.has_ipv6, "no IPv6")
    def test_ipv6_literal_host_header_is_bracketed(self):
        try:
            port, seen = fake_upgrade_server(socket.AF_INET6, "::1", lambda r, k: upgrade(accept_of(k)))
        except OSError:
            self.skipTest("::1 is unavailable")
        t = WebSocketTransport(f"ws://[::1]:{port}/x3drc")
        t.sock.close()
        self.assertIn(f"Host: [::1]:{port}\r\n", seen["request"])

    def test_other_schemes_are_rejected(self):
        with self.assertRaises(ValueError):
            WebSocketTransport("http://127.0.0.1:1/x3drc")


@unittest.skipUnless(shutil.which("openssl"), "no openssl to make a certificate")
class Tls(unittest.TestCase):
    def test_requests_go_out_while_the_reader_waits(self):
        with tempfile.TemporaryDirectory() as folder:
            cert, key = os.path.join(folder, "cert.pem"), os.path.join(folder, "key.pem")
            subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key,
                            "-out", cert, "-days", "2", "-subj", "/CN=localhost",
                            "-addext", "subjectAltName=DNS:localhost"], check=True, capture_output=True)
            server_side = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            server_side.load_cert_chain(cert, key)
            client_side = ssl.create_default_context(cafile=cert)
        srv = socket.create_server(("127.0.0.1", 0))

        def run():
            conn = server_side.wrap_socket(srv.accept()[0], server_side=True)
            stream = conn.makefile("rwb")
            headers = {}
            while line := stream.readline().strip().decode():
                name, _, value = line.partition(":")
                headers[name.lower()] = value.strip()
            stream.write(upgrade(accept_of(headers["sec-websocket-key"])).encode())
            stream.flush()
            while (head := stream.read(2)) and head[0] & 0x0F == 1:  # until the close frame
                n = head[1] & 0x7F
                if n == 126:
                    n = int.from_bytes(stream.read(2), "big")
                mask, body = stream.read(4), stream.read(n)
                msg = json.loads(bytes(b ^ mask[i % 4] for i, b in enumerate(body)))
                reply = json.dumps({"id": msg["id"], "result": msg["params"]}).encode()
                stream.write(bytes([0x81, 126]) + len(reply).to_bytes(2, "big") + reply)
                stream.flush()
            conn.close()

        threading.Thread(target=run, daemon=True).start()
        c = Client(WebSocketTransport(f"wss://localhost:{srv.getsockname()[1]}/x3drc",
                                      ssl_context=client_side), hello=False)
        failures = []

        def ask(i):
            for j in range(50):
                sent = {"v": [i, j, "x" * 200]}
                if c.call("echo", sent) != sent:
                    failures.append((i, j))
        threads = [threading.Thread(target=ask, args=(i,)) for i in range(4)]
        for t in threads:
            t.start()
        for t in threads:
            t.join(30)
        self.assertEqual(failures, [])
        self.assertFalse(c.closed)
        c.transport.close()
        c._reader.join(5)
        self.assertTrue(c.closed)
        srv.close()


class McpRobustness(unittest.TestCase):
    def run_lines(self, client, lines):
        out = io.StringIO()
        serve(Adapter(client), io.StringIO("".join(json.dumps(m) + "\n" for m in lines)), out)
        return [json.loads(line) for line in out.getvalue().splitlines()]

    def test_malformed_arguments_and_timeouts_do_not_end_the_server(self):
        c = Client(FakeTransport(submit_answer), hello=False)
        call = lambda i, name, args: {"jsonrpc": "2.0", "id": i, "method": "tools/call",
                                      "params": {"name": name, "arguments": args}}
        replies = self.run_lines(c, [
            call(1, "x3d_watch", {"fields": "A#x"}),
            call(2, "x3d_watch", {"fields": ["A#x"], "seconds": "soon"}),
            call(3, "x3d_read", {"fields": [1, 2]}),
            call(4, "x3d_write", {"ops": "set"}),
            {"jsonrpc": "2.0", "id": 5, "method": "tools/call", "params": ["x"]},
            {"jsonrpc": "2.0", "id": 6, "method": "ping"},
        ])
        self.assertEqual([r["id"] for r in replies], [1, 2, 3, 4, 5, 6])
        for r in replies[:4]:
            self.assertEqual(tool_error(r)["kind"], "invalid_arguments", r)
        self.assertEqual(replies[4]["error"]["code"], -32602)
        self.assertEqual(replies[5]["result"], {})

    def test_argument_errors_are_tool_errors_before_any_wire_call(self):
        sent = []
        c = Client(FakeTransport(lambda msg: sent.append(msg)), hello=False)
        cases = [
            ("x3d_describe", {"at": 5}, "arguments.at must be a string"),
            ("x3d_watch", {"fields": ["A#x"], "seconds": "2"}, "arguments.seconds must be a number"),
            ("x3d_watch", {"fields": ["A#x"], "policy": 5}, "arguments.policy must be one of latest, every"),
            ("x3d_watch", {"fields": ["A#x"], "seconds": 31}, "arguments.seconds must be at most 30"),
            ("x3d_query", {"limit": "3"}, "arguments.limit must be an integer"),
            ("x3d_query", {"exposed": 1}, "arguments.exposed must be a boolean"),
            ("x3d_query", {"nmae": "Lamp"}, "arguments: unknown member nmae"),
            ("x3d_write", {"ops": [{"op": "set"}]}, "arguments.ops[0].at is required"),
            ("x3d_write", {"ops": [{"op": "move", "at": "A#x"}]},
             "arguments.ops[0].op must be one of set, setIndex, append, removeIndex, clear, send"),
            ("x3d_describe", {}, "arguments.at is required"),
        ]
        replies = self.run_lines(c, [
            {"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": {"name": name, "arguments": args}}
            for i, (name, args, _) in enumerate(cases)])
        for (_, _, message), r in zip(cases, replies, strict=True):
            self.assertEqual(tool_error(r), {"kind": "invalid_arguments", "message": message})
        self.assertEqual(sent, [])

    def test_an_unknown_tool_is_a_protocol_error(self):
        c = Client(FakeTransport(), hello=False)
        reply, = self.run_lines(c, [{"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                                     "params": {"name": "x3d_nope", "arguments": {}}}])
        self.assertEqual(reply["error"]["code"], -32602)
        self.assertIn("x3d_query", reply["error"]["message"])

    def test_initialize_answers_a_version_it_speaks(self):
        c = Client(FakeTransport(empty_scene), hello=False)
        replies = self.run_lines(c, [
            {"jsonrpc": "2.0", "id": i, "method": "initialize", "params": {"protocolVersion": v}}
            for i, v in enumerate(("2025-06-18", "2025-11-25", "2024-11-05"))])
        self.assertEqual([r["result"]["protocolVersion"] for r in replies],
                         ["2025-06-18", "2025-11-25", "2025-11-25"])
        self.assertNotIn("resultType", replies[0]["result"])
        self.assertIn("exposes none", replies[0]["result"]["instructions"])

    def test_requests_that_carry_their_version_need_no_handshake(self):
        c = Client(FakeTransport(empty_scene), hello=False)

        def ask(i, method, version="2026-07-28", **params):
            return {"jsonrpc": "2.0", "id": i, "method": method, "params": {**params, "_meta": {
                "io.modelcontextprotocol/protocolVersion": version,
                "io.modelcontextprotocol/clientCapabilities": {}}}}
        discover, tools, query, old, removed, bare = self.run_lines(c, [
            ask(1, "server/discover"), ask(2, "tools/list"), ask(3, "tools/call", name="x3d_query"),
            ask(4, "tools/list", version="1900-01-01"), ask(5, "ping"),
            {"jsonrpc": "2.0", "id": 6, "method": "server/discover"}])
        self.assertEqual(discover["result"]["supportedVersions"], ["2026-07-28"])
        self.assertEqual(discover["result"]["capabilities"], {"tools": {"listChanged": False}})
        for r in (discover, tools, query):
            self.assertEqual(r["result"]["resultType"], "complete")
            self.assertEqual(r["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"], "x3drc-mcp")
        for r in (discover, tools):
            self.assertIn("ttlMs", r["result"])
            self.assertEqual(r["result"]["cacheScope"], "private")
        self.assertFalse(query["result"]["isError"])
        self.assertEqual(old["error"]["code"], -32022)
        self.assertEqual(old["error"]["data"], {"supported": ["2026-07-28"], "requested": "1900-01-01"})
        self.assertEqual(removed["error"]["code"], -32601)
        self.assertEqual(bare["error"]["code"], -32602)

    def test_unreadable_lines_do_not_end_the_server(self):
        out = io.StringIO()
        serve(Adapter(Client(FakeTransport(), hello=False)), io.BytesIO(
            b"\xff\xfe\n" + b"[" * 200000 + b"\n" + b'{"jsonrpc":"2.0","id":1,"method":"ping"}\n'), out)
        replies = [json.loads(line) for line in out.getvalue().splitlines()]
        self.assertEqual([r.get("error", {}).get("code") for r in replies], [-32700, -32700, None])

    def test_a_request_timeout_is_a_tool_error(self):
        c = Client(FakeTransport(), hello=False)
        c.call = lambda *a, **k: (_ for _ in ()).throw(TimeoutError("slow"))
        replies = self.run_lines(c, [{"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                                      "params": {"name": "x3d_status", "arguments": {}}}])
        self.assertTrue(replies[0]["result"]["isError"])


if __name__ == "__main__":
    unittest.main()

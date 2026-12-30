"""X3DRC 0.2 acceptance: adversarial traces over real WebSocket and stdio.

Runs x3drc-serve (X3DRC_SERVE) on fixtures/world.x3d with fixtures/policy.json
and drives it with the reference Python client and raw sockets. The loopback
suite (x3drc_server_test) covers what needs host access: faults, capture cost,
oversized reads and the codec rows that no fixture node stores.
"""

from __future__ import annotations

import ctypes
import json
import os
import re
import select
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
from contextlib import ExitStack
from pathlib import Path

from x3drc import Client, ConnectionClosed, RpcError
from x3drc.client import WebSocketTransport
from x3drc.mcp import TOOLS, Adapter

SERVE = os.environ.get("X3DRC_SERVE", "x3drc-serve")
FIXTURES = Path(__file__).parent / "fixtures"
WORLD = FIXTURES / "world.x3d"
POLICY = FIXTURES / "policy.json"
CONSOLE = Path(__file__).parents[2] / "console" / "index.html"


# Windows gives a program Ctrl+C and Ctrl+Break through its console. The server
# has a console of its own, so that only this helper joins it and sends the key.
CONSOLE_KEY = """import ctypes, sys
k = ctypes.windll.kernel32
k.FreeConsole()
if not k.AttachConsole(int(sys.argv[1])):
    sys.exit("no console to join")
k.SetConsoleCtrlHandler(None, True)
k.GenerateConsoleCtrlEvent(int(sys.argv[2]), 0)
"""
if os.name == "nt":
    # A parent that ignores Ctrl+C hands that down; the servers must not get it.
    ctypes.windll.kernel32.SetConsoleCtrlHandler(None, False)


class Server:
    """x3drc-serve on a free loopback port."""

    def __init__(self, *extra: str, paused: bool = False, limits: dict | None = None, policy: Path = POLICY):
        self.audit = tempfile.NamedTemporaryFile("r", suffix=".log", delete=False)
        args = [SERVE, str(WORLD), "--policy", str(policy), "--listen", "127.0.0.1:0", "--rate", "100",
                "--audit", self.audit.name, *extra]
        if paused:
            args.append("--paused")
        for k, v in (limits or {}).items():
            args += ["--limit", f"{k}={v}"]
        self.proc = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                     stderr=subprocess.PIPE, text=True,
                                     creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        line = self.proc.stderr.readline()
        m = re.search(r"ws://127\.0\.0\.1:(\d+)/x3drc", line)
        if not m:
            self.proc.kill()
            raise RuntimeError(f"x3drc-serve did not start: {line}{self.proc.stderr.read()}")
        self.port = int(m.group(1))
        self.url = f"ws://127.0.0.1:{self.port}/x3drc"
        self.stderr: list[str] = []
        self._stderr_reader = threading.Thread(target=lambda: self.stderr.extend(self.proc.stderr), daemon=True)
        self._stderr_reader.start()

    def connect(self, token: str | None = "op-token", **kw) -> Client:
        return Client.websocket(self.url, token=token, **kw)

    def toggle_clock(self) -> None:
        if os.name == "nt":
            self._press(signal.CTRL_BREAK_EVENT)
        else:
            self.proc.send_signal(signal.SIGUSR1)

    def _press(self, key: int) -> None:
        # Ctrl+Break ends the helper too, once it is sent.
        subprocess.run([sys.executable, "-c", CONSOLE_KEY, str(self.proc.pid), str(int(key))],
                       stdin=subprocess.DEVNULL, timeout=10)

    def audit_lines(self) -> list[str]:
        return Path(self.audit.name).read_text().splitlines()

    def stop(self) -> None:
        if os.name == "nt":  # terminate() would leave the server no time to say goodbye
            self._press(signal.CTRL_C_EVENT)
        else:
            self.proc.terminate()
        try:
            self.proc.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self._stderr_reader.join(timeout=5)
        self.proc.stderr.close()
        self.audit.close()
        os.unlink(self.audit.name)


def wait_for(cond, timeout: float = 10.0, step: float = 0.01) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if cond():
            return True
        time.sleep(step)
    return cond()


def raw_upgrade(port: int, headers: dict[str, str], path: str = "/x3drc") -> int:
    """The HTTP status of an upgrade request with exactly these extra headers."""
    with socket.create_connection(("127.0.0.1", port), timeout=5) as s:
        lines = [f"GET {path} HTTP/1.1", "Upgrade: websocket", "Connection: Upgrade",
                 "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==", "Sec-WebSocket-Version: 13"]
        lines += [f"{k}: {v}" for k, v in headers.items()]
        s.sendall(("\r\n".join(lines) + "\r\n\r\n").encode())
        return int(s.recv(4096).split(b" ", 2)[1])


def kind(e: RpcError) -> str:
    return e.kind


class AcceptanceBase(unittest.TestCase):
    server: Server

    @classmethod
    def setUpClass(cls):
        cls.server = Server()

    @classmethod
    def tearDownClass(cls):
        cls.server.stop()


class Handshake(AcceptanceBase):
    def test_hello_first(self):
        c = Client.websocket(self.server.url, hello=False)
        with self.assertRaises(RpcError) as e:
            c.call("scene.query")
        self.assertEqual(e.exception.code, -32002)
        self.assertEqual(e.exception.kind, "not_initialized")
        c.close()

    def test_version_negotiation(self):
        c = Client.websocket(self.server.url, hello=False)
        with self.assertRaises(RpcError) as e:
            c.call("session.hello", {"protocol": {"min": "0.3", "max": "1.0"}, "auth": {"token": "op-token"}})
        self.assertEqual(e.exception.kind, "version_mismatch")
        r = c.call("session.hello", {"protocol": {"min": "0.0", "max": "0.9"}, "auth": {"token": "op-token"}})
        self.assertEqual(r["protocol"], "0.2")
        c.close()

    def test_bad_token_closes(self):
        c = Client.websocket(self.server.url, hello=False)
        with self.assertRaises(RpcError) as e:
            c.hello(token="nope")
        self.assertEqual(e.exception.kind, "auth_failed")
        self.assertTrue(wait_for(lambda: c.closed))
        self.assertEqual(c.close_code, 4003)

    def test_role_comes_from_the_token(self):
        for token, role in (("obs-token", "observer"), ("op-token", "operator"), ("ed-token", "editor"),
                            ("adm-token", "admin")):
            with self.server.connect(token) as c:
                self.assertEqual(c.session["role"], role)
        # A client cannot pick its role.
        c = Client.websocket(self.server.url, hello=False)
        r = c.call("session.hello", {"protocol": {"min": "0.1", "max": "0.1"}, "auth": {"token": "obs-token"},
                                     "role": "admin"})
        self.assertEqual(r["role"], "observer")
        self.assertEqual(r["granted"], ["events.subscribe", "scene.read"])
        c.close()

    def test_bearer_header(self):
        c = Client(WebSocketTransport(self.server.url, bearer="ed-token"))
        self.assertEqual(c.session["role"], "editor")
        c.close()
        self.assertEqual(raw_upgrade(self.server.port, {"Host": "127.0.0.1", "Sec-WebSocket-Protocol": "x3drc.0",
                                                        "Authorization": "Bearer wrong"}), 401)

    def test_pre_auth_byte_limit(self):
        c = Client.websocket(self.server.url, hello=False)
        pad = "x" * 40000
        for _ in range(2):
            c.send_raw(json.dumps({"jsonrpc": "2.0", "method": "noise", "params": {"pad": pad}}))
        self.assertTrue(wait_for(lambda: c.closed))
        self.assertEqual(c.close_code, 4001)

    def test_oversized_frame_lengths_close_without_crashing(self):
        # Before hello. A continuation length that wraps message size + length
        # (and the buffer arithmetic after it) once a fragment is buffered, a
        # length with the reserved top bit, and lengths over maxMessageBytes.
        mask = b"\0\0\0\0"
        first = bytes([0x01, 0x8A]) + mask + b"0123456789"  # unfinished text fragment
        cases = [(first, 0x00, (1 << 64) - 10, 1002), (b"", 0x81, (1 << 64) - 1, 1002),
                 (b"", 0x81, (1 << 63) - 1, 1009), (first, 0x80, (1 << 20) - 9, 1009)]
        for prefix, b0, length, expected in cases:
            with self.subTest(length=hex(length)):
                t = WebSocketTransport(self.server.url)
                # The first case stops after the length: the old arithmetic read past the buffer.
                tail = b"" if prefix and b0 == 0x00 else mask + b"x" * 64
                t.sock.sendall(prefix + bytes([b0, 0xFF]) + length.to_bytes(8, "big") + tail)
                with self.assertRaises(ConnectionClosed) as closed:
                    t.receive()
                self.assertEqual(closed.exception.code, expected)
                t.sock.close()
        with self.server.connect() as c:  # the server is still up
            self.assertIn("value", c.read(["Lamp#intensity"])["fields"][0])

    def test_invalid_utf8_text_closes_1007(self):
        t = WebSocketTransport(self.server.url)
        t.sock.sendall(t._frame(0x1, b'{"jsonrpc":"2.0","method":"x","params":{"s":"\xed\xa0\x80"}}'))
        with self.assertRaises(ConnectionClosed) as closed:
            t.receive()
        self.assertEqual(closed.exception.code, 1007)
        t.sock.close()

    def test_an_invalid_id_is_answered_with_null(self):
        with self.server.connect() as c:
            c.send_raw(json.dumps({"jsonrpc": "2.0", "id": {"x": 1}, "method": "session.ping"}))
            msg = c.notifications.get(timeout=5)
            self.assertIsNone(msg["id"])
            self.assertEqual(msg["error"]["code"], -32600)

    def test_continuation_fragments_are_capped(self):
        # Empty continuation frames add no bytes, so only a fragment cap ends them.
        mask = b"\0\0\0\0"
        t = WebSocketTransport(self.server.url)
        t.sock.sendall(bytes([0x01, 0x81]) + mask + b"{" + (bytes([0x00, 0x80]) + mask) * 2000)
        with self.assertRaises(ConnectionClosed) as closed:
            t.receive()
        self.assertEqual(closed.exception.code, 1009)
        t.sock.close()

    def test_hello_timeout(self):
        c = Client.websocket(self.server.url, hello=False)
        self.assertTrue(wait_for(lambda: c.closed, timeout=8))
        self.assertEqual(c.close_code, 4001)

    def test_batch_rejected(self):
        with self.server.connect() as c:
            c.send_raw(json.dumps([{"jsonrpc": "2.0", "id": 99, "method": "session.ping"}]))
            msg = c.notifications.get(timeout=5)
            self.assertEqual(msg["error"]["code"], -32600)
            self.assertIsNone(msg["id"])

    def test_fragmented_message_reassembled(self):
        c = Client.websocket(self.server.url, token="op-token", fragment_size=7)
        self.assertEqual(c.session["role"], "operator")
        r = c.read(["Lamp#intensity"])
        self.assertIn("value", r["fields"][0])
        c.close()

    def test_unknown_method_and_params(self):
        with self.server.connect() as c:
            with self.assertRaises(RpcError) as e:
                c.call("scene.nope")
            self.assertEqual(e.exception.code, -32601)
            with self.assertRaises(RpcError) as e:
                c.call("update.submit", {"ops": [{"op": "set", "at": "Lamp#intensity", "value": 0.3, "mode": "x"}]})
            self.assertEqual(e.exception.code, -32602)


class PendingUpgrades(unittest.TestCase):
    def test_idle_connections_past_the_pending_upgrade_cap_give_way(self):
        server = Server()
        idle = []
        try:
            for _ in range(16):  # WebSocketOptions::maxPendingHandshakes
                idle.append(socket.create_connection(("127.0.0.1", server.port), timeout=5))
            # A client still gets in; the oldest idle connection made room for it.
            with server.connect() as c:
                self.assertIn("value", c.read(["Lamp#intensity"])["fields"][0])
            self.assertEqual(idle[0].recv(1), b"")
            self.assertFalse(select.select(idle[1:], [], [], 0)[0])
        finally:
            for s in idle:
                s.close()
            server.stop()

    def test_upgraded_connections_that_never_log_in_give_way(self):
        server = Server(limits={"helloTimeoutMs": 60000})
        idle = []
        try:
            for _ in range(16):  # Limits::maxSessions
                idle.append(RawSession(server.url))
            with server.connect() as c:
                self.assertIn("value", c.read(["Lamp#intensity"])["fields"][0])
            with self.assertRaises(ConnectionClosed) as closed:
                for _ in idle[0].messages(timeout=10):
                    pass
            self.assertEqual(closed.exception.code, 4001)
        finally:
            for raw in idle:
                raw.t.sock.close()
            server.stop()

    def test_refused_bearer_token_is_audited(self):
        server = Server()
        try:
            status = raw_upgrade(server.port, {"Host": "127.0.0.1", "Sec-WebSocket-Protocol": "x3drc.0",
                                               "Authorization": "Bearer guess"})
            self.assertEqual(status, 401)
            self.assertTrue(wait_for(lambda: any(a.startswith("auth_failed") for a in server.audit_lines())))
            self.assertNotIn("guess", "".join(server.audit_lines()))
        finally:
            server.stop()

    def test_request_head_over_16_kib_is_refused_even_when_complete(self):
        server = Server()
        try:
            status = raw_upgrade(server.port, {"Host": "127.0.0.1", "Sec-WebSocket-Protocol": "x3drc.0",
                                               "X-Pad": "x" * 20000})
            self.assertEqual(status, 431)
        finally:
            server.stop()


class Addressing(AcceptanceBase):
    def test_handles_are_per_session(self):
        with self.server.connect() as a, self.server.connect() as b:
            h = a.query(name="Lamp")["nodes"][0]["h"]
            self.assertIn("value", a.read([f"${h}#intensity"])["fields"][0])
            other = b.read([f"${h}#intensity", "$n-424242#on"])["fields"]
            # A handle is issued once in a world, so a's names nothing for b.
            self.assertNotEqual(b.query(name="Lamp")["nodes"][0]["h"], h)
            self.assertEqual(other[0]["error"]["data"]["kind"], "stale_handle")
            self.assertEqual(other[1]["error"]["data"]["kind"], "not_found")

    def test_hostile_names_round_trip(self):
        with self.server.connect() as c:
            for escaped in ("A%3A%3AB", "%24x", "a%2541"):
                nodes = c.query(name=escaped)["nodes"]
                self.assertEqual(len(nodes), 1, escaped)
                self.assertEqual(nodes[0]["path"], escaped)
                c.submit([{"op": "set", "at": f"{escaped}#translation", "value": [1, 2, 3]}]).wait()
                self.assertEqual(c.read([f"{nodes[0]['path']}#translation"])["fields"][0]["value"], [1, 2, 3])

    def test_aliases_name_one_target(self):
        with self.server.connect() as c:
            s = c.submit([{"op": "set", "at": "Marker#set_translation", "value": [1, 0, 0]},
                          {"op": "set", "at": "Marker#translation_changed", "value": [4, 0, 0]}])
            self.assertEqual(s.wait()["ops"], ["superseded", "applied"])
            self.assertEqual(c.read(["Marker#translation"])["fields"][0]["value"], [4, 0, 0])


class AdmissionAndPreflight(AcceptanceBase):
    def test_one_bad_op_rejects_everything(self):
        with self.server.connect() as c:
            before = c.read(["Lamp#color"])["fields"][0]["value"]
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "set", "at": "Lamp#color", "value": [1, 0, 0]},
                          {"op": "set", "at": "Lamp#intensity", "value": 1.4}])
            self.assertEqual(e.exception.kind, "invalid_value")
            self.assertEqual(e.exception.data["op"], 1)
            self.assertEqual(e.exception.data["range"], [0, 1])
            c.submit([{"op": "set", "at": "Marker#translation", "value": [1, 0, 0]}]).wait()
            self.assertEqual(c.read(["Lamp#color"])["fields"][0]["value"], before)

    def test_clear_then_set_index_fails_admission(self):
        with self.server.connect() as c:
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "clear", "at": "Path#keyValue"},
                          {"op": "setIndex", "at": "Path#keyValue", "index": 0, "value": 2}])
            self.assertEqual(e.exception.kind, "index_out_of_range")
            self.assertEqual(e.exception.data["op"], 1)

    def test_node_deleted_between_accept_and_execution(self):
        srv = Server(paused=True)
        try:
            with srv.connect() as c:
                kill = c.submit([{"op": "set", "at": "Marker#visible", "value": False}])
                moved = c.submit([{"op": "set", "at": "Victim#translation", "value": [1, 1, 1]}])
                after = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.25}])
                srv.toggle_clock()
                self.assertEqual(kill.wait()["state"], "processed")
                status = moved.wait()
                self.assertEqual(status["state"], "failed")
                self.assertEqual(status["effects"], "none")
                self.assertEqual(status["error"]["data"]["kind"], "stale_handle")
                self.assertEqual(after.wait()["state"], "processed")
                self.assertEqual(c.read(["Lamp#intensity"])["fields"][0]["value"], 0.25)
                with self.assertRaises(RpcError) as e:
                    c.describe("Victim")
                self.assertEqual(e.exception.kind, "not_found")
        finally:
            srv.stop()

    def test_stale_handle(self):
        srv = Server()
        try:
            with srv.connect() as c:
                h = c.query(name="Victim")["nodes"][0]["h"]
                c.submit([{"op": "set", "at": "Marker#visible", "value": False}]).wait()
                with self.assertRaises(RpcError) as e:
                    c.describe(f"${h}")
                self.assertEqual(e.exception.kind, "stale_handle")
        finally:
            srv.stop()


class Submit(AcceptanceBase):
    def test_one_submission_per_tick_fifo_across_sessions(self):
        srv = Server(paused=True)
        try:
            with srv.connect() as a, srv.connect() as b:
                subs = [a.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.1}]),
                        b.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.2}]),
                        a.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.3}])]
                srv.toggle_clock()
                ticks = [s.wait()["tick"] for s in subs]
                self.assertEqual(ticks, sorted(ticks))
                self.assertEqual(len(set(ticks)), 3)
                self.assertEqual(ticks[1] - ticks[0], 1)
                self.assertEqual(a.read(["Lamp#intensity"])["fields"][0]["value"], 0.3)
        finally:
            srv.stop()

    def test_composition_outcomes(self):
        with self.server.connect() as c:
            s = c.submit([{"op": "set", "at": "Path#keyValue", "value": [0, 1]},
                          {"op": "setIndex", "at": "Path#keyValue", "index": 0, "value": 5},
                          {"op": "setIndex", "at": "Path#keyValue", "index": 0, "value": 6},
                          {"op": "append", "at": "Path#keyValue", "value": 7},
                          {"op": "removeIndex", "at": "Path#keyValue", "index": 1}])
            self.assertEqual(s.wait()["ops"], ["applied", "superseded", "applied", "applied", "applied"])
            self.assertEqual(c.read(["Path#keyValue"])["fields"][0]["value"], [6, 7])

    def test_queue_caps(self):
        srv = Server(paused=True, limits={"maxQueuedSubmits": 3, "maxQueuedSubmitBytes": 100000})
        try:
            with srv.connect() as c:
                for i in range(3):
                    c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.1 * i}])
                with self.assertRaises(RpcError) as e:
                    c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.9}])
                self.assertEqual(e.exception.kind, "resource_limit")
                self.assertEqual(e.exception.data["limit"], "maxQueuedSubmits")
            srv2 = Server(paused=True, limits={"maxQueuedSubmitBytes": 400})
            try:
                with srv2.connect() as c:
                    c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.1}])
                    with self.assertRaises(RpcError) as e:
                        c.submit([{"op": "set", "at": "Path#keyValue", "value": [0.5] * 100}])
                    self.assertEqual(e.exception.data["limit"], "maxQueuedSubmitBytes")
            finally:
                srv2.stop()
        finally:
            srv.stop()

    def test_disconnect_cancels_queued_work(self):
        srv = Server(paused=True)
        try:
            a = srv.connect()
            a.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.9}])
            a.transport.close()  # drop the connection without session.close
            self.assertTrue(wait_for(lambda: any("cancelled" in line for line in srv.audit_lines())))
            with srv.connect() as b:
                after = b.submit([{"op": "set", "at": "Marker#translation", "value": [1, 0, 0]}])
                srv.toggle_clock()
                after.wait()
                self.assertEqual(b.read(["Lamp#intensity"])["fields"][0]["value"], 0.5)
        finally:
            srv.stop()

    def test_session_close_cancels_with_status(self):
        srv = Server(paused=True)
        try:
            c = srv.connect()
            s = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.9}])
            c.close()
            self.assertEqual(s.state, "cancelled")
            self.assertEqual(s.final["error"]["data"]["kind"], "cancelled")
        finally:
            srv.stop()

    def test_writer_coalesces(self):
        with self.server.connect() as c:
            w = c.writer()
            for i in range(50):
                w.write("Marker#translation", [i, 0, 0])
            w.wait_idle()
            self.assertLess(len(w.results), 50)
            self.assertEqual(c.read(["Marker#translation"])["fields"][0]["value"], [49, 0, 0])


class Values(AcceptanceBase):
    def write_read(self, c: Client, at: str, value):
        c.submit([{"op": "set", "at": at, "value": value}]).wait()
        return c.read([at])["fields"][0]["value"]

    def test_wire_forms(self):
        with self.server.connect("adm-token") as c:
            self.assertEqual(self.write_read(c, "Marker#rotation", [0, 1, 0, 1.5]), [0, 1, 0, 1.5])
            self.assertEqual(self.write_read(c, "Lamp#color", [1, 0.5, 0.25]), [1, 0.5, 0.25])
            self.assertEqual(self.write_read(c, "Path#keyValue", [0.1, 0.2]), [0.1, 0.2])
            self.assertEqual(self.write_read(c, "F#fogType", "EXPONENTIAL"), "EXPONENTIAL")
            self.assertEqual(self.write_read(c, "Sw#whichChoice", 2147483647), 2147483647)

    def test_rejections_carry_pointers(self):
        with self.server.connect("adm-token") as c:
            cases = [("Sw#whichChoice", 1.5, ""), ("Sw#whichChoice", 2147483648, ""),
                     ("Sw#whichChoice", -2, ""),
                     ("Lamp#intensity", 1e39, ""), ("Lamp#intensity", "NaN", ""),
                     ("Marker#translation", [1, 2], ""), ("Path#keyValue", [1, "x"], "/1"),
                     ("F#fogType", "FOGGY", "")]
            for at, value, pointer in cases:
                with self.assertRaises(RpcError, msg=at) as e:
                    c.submit([{"op": "set", "at": at, "value": value}])
                self.assertEqual(e.exception.kind, "invalid_value", at)
                self.assertEqual(e.exception.data["pointer"], pointer, at)
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "append", "at": "Path#keyValue", "value": [1]}])
            self.assertEqual(e.exception.kind, "invalid_value")


class Utf8(AcceptanceBase):
    def test_a_lone_surrogate_is_refused_and_readers_stay_connected(self):
        with self.server.connect("obs-token") as observer, self.server.connect("adm-token") as admin:
            sub = observer.subscribe(["Link#description"])
            for value in ("ok\ud800", ["ok", "\udc00"]):
                at = "Link#description" if isinstance(value, str) else "Link#url"
                with self.assertRaises(RpcError) as e:
                    admin.submit([{"op": "set", "at": at, "value": value}])
                self.assertEqual(e.exception.kind, "invalid_value")
            self.assertEqual(admin.submit([{"op": "set", "at": "Link#description",
                                            "value": "caf\u00e9 \U0001f600"}]).wait()["state"], "processed")
            self.assertEqual(admin.read(["Link#description"])["fields"][0]["value"], "caf\u00e9 \U0001f600")
            self.assertEqual(sub.next(timeout=5)["value"], "caf\u00e9 \U0001f600")
            self.assertEqual(observer.ping()["world"], observer.session["clock"]["world"])
            self.assertFalse(observer.closed)
            observer.unsubscribe(sub)


class Reads(AcceptanceBase):
    def test_one_boundary_with_per_field_errors(self):
        with self.server.connect() as c:
            r = c.read(["Lamp#intensity", "Secret#transparency", "Lamp#nope", "Sh#appearance", "Lamp#on"])
            self.assertRegex(r["world"], "^w-[0-9a-f]{16}$")
            self.assertIsInstance(r["tick"], int)
            kinds = [f.get("error", {}).get("data", {}).get("kind") for f in r["fields"]]
            self.assertEqual(kinds, [None, "not_found", "not_found", "denied", None])
        with self.server.connect("ed-token") as c:
            ref = c.read(["Sh#appearance"])["fields"][0]["value"]
            self.assertRegex(ref["$ref"], r"^n-\d+$")
            self.assertEqual(c.describe(f"${ref['$ref']}")["type"], "Appearance")


class Events(AcceptanceBase):
    def test_initial_values_and_script_output_in_the_same_frame(self):
        with self.server.connect() as c:
            sub = c.subscribe(["Lamp#intensity", "Doubler#output"], policy="every", initial=True)
            self.assertEqual([i["at"] for i in sub.initial], ["Lamp#intensity", "Doubler#output"])
            st = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.375}]).wait()
            seen: dict[str, dict] = {}
            while len(seen) < 2:
                ch = sub.next()
                if ch["tick"] == st["tick"]:
                    seen[ch["field"]] = ch
            self.assertEqual(seen["intensity"]["value"], 0.375)
            self.assertEqual(seen["output"]["value"], 0.75)

    def test_latest_frames_and_barriers(self):
        with self.server.connect() as c:
            order: list[str] = []
            orig = c._notify

            def record(msg):
                order.append(msg.get("method"))
                orig(msg)
            c._notify = record
            sub = c.subscribe(["Big#point"], policy="latest")
            first = sub.next()
            self.assertEqual(first["sub"], sub.id)
            self.assertEqual(len(first["value"]), 1500)
            ticks = [first["tick"]] + [sub.next()["tick"] for _ in range(5)]
            self.assertEqual(ticks, sorted(set(ticks)))
            s = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.2}])
            s.wait()
            self.assertEqual([x["state"] for x in s.statuses], ["submitted", "processed"])
            c.unsubscribe(sub)
            n = len(order)
            c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.3}]).wait()
            self.assertNotIn("events.frame", order[n:])

    def test_deleted_node_ends_selection(self):
        srv = Server()
        try:
            with srv.connect("ed-token") as c:
                sub = c.subscribe(["Victim#translation"])
                c.submit([{"op": "set", "at": "Marker#visible", "value": False}]).wait()
                self.assertTrue(wait_for(lambda: sub.lost))
                self.assertEqual(sub.lost[0]["reason"], "deleted")
                self.assertEqual(sub.lost[0]["at"], "Victim#translation")
        finally:
            srv.stop()

    def test_subscriptions_take_readable_fields_only(self):
        with self.server.connect("ed-token") as c:
            with self.assertRaises(RpcError) as e:
                c.subscribe(["Doubler#input"])
            self.assertEqual(e.exception.kind, "access")


class RawSession:
    """A WebSocket session with no reader thread, so the test decides when to read."""

    def __init__(self, url: str, rcvbuf: int = 1 << 17):
        self.t = WebSocketTransport(url)
        self.t.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, rcvbuf)
        self.next_id = 1

    def send(self, method: str, params: dict) -> None:
        self.t.send(json.dumps({"jsonrpc": "2.0", "id": self.next_id, "method": method, "params": params}))
        self.next_id += 1

    def messages(self, timeout: float):
        """Messages until the connection closes or `timeout` passes quietly."""
        self.t.sock.settimeout(timeout)
        while True:
            try:
                yield json.loads(self.t.receive())
            except (socket.timeout, TimeoutError):
                return


class BackPressure(unittest.TestCase):
    def test_stalled_client_overflows_without_stalling_another(self):
        srv = Server(limits={"softOutgoingBytes": 65536, "hardOutgoingBytes": 1 << 26})
        try:
            stalled = RawSession(srv.url)
            stalled.send("session.hello", {"protocol": {"min": "0.1", "max": "0.1"}, "auth": {"token": "op-token"}})
            stalled.send("events.subscribe", {"select": [{"at": "Big#point"}], "policy": "every"})
            with srv.connect() as live:
                lsub = live.subscribe(["Big#point"], policy="every")
                # 300 frames at --rate 100 is 3 s; an unoptimized build that
                # encodes Big#point twice a tick on a busy macOS runner takes
                # about 10 s. A stalled live client would never finish.
                deadline = time.monotonic() + 30
                ticks = []
                for _ in range(300):
                    remaining = deadline - time.monotonic()
                    self.assertGreater(remaining, 0, "live client stalled before receiving 300 frames")
                    ticks.append(lsub.next(timeout=remaining)["tick"])
                # The live client keeps receiving frames while the other stalls.
                self.assertEqual(ticks, sorted(ticks))
            overflow, frames_after = None, 0
            deadline = time.monotonic() + 30
            for m in stalled.messages(timeout=2):
                if time.monotonic() > deadline:
                    break
                if m.get("method") == "events.overflow":
                    overflow = m["params"]
                elif m.get("method") == "events.frame" and overflow:
                    frames_after += 1
                    if frames_after > 3:
                        break
            self.assertIsNotNone(overflow)
            self.assertLessEqual(overflow["fromTick"], overflow["toTick"])
            self.assertGreater(frames_after, 0)
        finally:
            srv.stop()

    def test_control_message_over_hard_cap_closes_4008(self):
        srv = Server(limits={"softOutgoingBytes": 4096, "hardOutgoingBytes": 300000})
        try:
            raw = RawSession(srv.url)
            raw.send("session.hello", {"protocol": {"min": "0.1", "max": "0.1"}, "auth": {"token": "op-token"}})
            self.assertTrue(wait_for(lambda: any(line.startswith("hello ") for line in srv.audit_lines())))
            with ExitStack() as sessions:
                probe = sessions.enter_context(srv.connect())
                # The clock drives the interpolator that fills Big#point.
                self.assertTrue(wait_for(lambda: probe.read(["Big#point"])["fields"][0]["value"]))
                # With all 16 session slots occupied, an upgrade succeeds only
                # after the server releases the raw session's slot.
                for _ in range(14):
                    sessions.enter_context(srv.connect())

                def upgrade_status():
                    return raw_upgrade(srv.port, {"Host": "127.0.0.1", "Sec-WebSocket-Protocol": "x3drc.0"})

                self.assertEqual(upgrade_status(), 503)
                # Responses are never dropped: unread ones pile up until one no
                # longer fits under the hard cap, and the server closes. Read
                # soon after that: WebSocketOptions::closeTimeout (5 s) later
                # the server drops the connection and what it had queued.
                def overflowed():
                    for _ in range(5):
                        raw.send("scene.read", {"fields": ["Big#point"] * 8})
                    return upgrade_status() == 101

                self.assertTrue(wait_for(overflowed), "raw session slot stayed occupied")
                with self.assertRaises(ConnectionClosed) as closed:
                    for _ in raw.messages(timeout=10):
                        pass
                self.assertEqual(closed.exception.code, 4008)
                self.assertEqual(closed.exception.reason, "outgoing queue full")
        finally:
            srv.stop()


class Liveness(unittest.TestCase):
    def test_stopped_host(self):
        srv = Server(paused=True)
        try:
            with srv.connect() as c:
                p = c.ping()
                self.assertFalse(p["ticking"])
                s = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.1}])
                self.assertFalse(c.ping()["ticking"])
                self.assertEqual(s.state, "accepted")
                srv.toggle_clock()
                self.assertEqual(s.wait()["state"], "processed")
                self.assertTrue(c.ping()["ticking"])
        finally:
            srv.stop()


class Security(AcceptanceBase):
    def test_observer_and_operator_see_the_policy_surface(self):
        with self.server.connect("obs-token") as c:
            paths = {n["path"] for n in c.query_all()}
            self.assertIn("Lamp", paths)
            self.assertNotIn("Root", paths)
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.2}])
            self.assertEqual(e.exception.kind, "denied")
        with self.server.connect() as c:
            names = {f["name"] for f in c.describe("Lamp")["fields"]}
            self.assertEqual(names, {"intensity", "on", "color"})
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "set", "at": "Lamp#location", "value": [0, 0, 0]}])
            self.assertEqual(e.exception.kind, "denied")
            with self.assertRaises(RpcError) as e:
                c.describe("Root")
            self.assertEqual(e.exception.kind, "not_found")

    def test_denylist_below_admin(self):
        writes = [("Link#url", ["evil.x3d"]), ("Shader#language", "HLSL"), ("Dis#address", "10.0.0.1"),
                  ("Dis#port", 1), ("Dis#networkMode", "networkReader")]
        for token in ("op-token", "ed-token"):
            with self.server.connect(token) as c:
                for at, value in writes:
                    with self.assertRaises(RpcError, msg=f"{token} {at}") as e:
                        c.submit([{"op": "set", "at": at, "value": value}])
                    self.assertEqual(e.exception.kind, "denied", f"{token} {at}")
                self.assertEqual(c.submit([{"op": "set", "at": "Dis#translation", "value": [1, 2, 3]}]).wait()["state"],
                                 "processed")
        with self.server.connect("adm-token") as c:
            self.assertEqual(c.submit([{"op": "set", "at": "Link#url", "value": ["ok.x3d"]}]).wait()["state"],
                             "processed")

    def test_origin_and_host_checks(self):
        port = self.server.port
        base = {"Sec-WebSocket-Protocol": "x3drc.0"}
        self.assertEqual(raw_upgrade(port, {**base, "Host": "127.0.0.1"}), 101)
        self.assertEqual(raw_upgrade(port, {**base, "Host": "localhost:1"}), 101)
        self.assertEqual(raw_upgrade(port, {**base, "Host": "evil.example"}), 403)
        self.assertEqual(raw_upgrade(port, {**base, "Host": "127.0.0.1", "Origin": "http://evil.example"}), 403)
        self.assertEqual(raw_upgrade(port, {**base, "Host": "127.0.0.1", "Origin": "http://console.example"}), 101)
        self.assertEqual(raw_upgrade(port, {"Host": "127.0.0.1"}), 400)  # no x3drc.0
        self.assertEqual(raw_upgrade(port, {**base, "Host": "127.0.0.1"}, path="/other"), 404)

    def test_a_refused_client_is_told_why(self):
        url = f"ws://127.0.0.1:{self.server.port}/x3drc"
        for kw, message in (({}, "auth.token is required"), ({"token": "nope"}, "no such token"),
                            ({"bearer": "nope"}, "401 Unauthorized: the server's policy has no such bearer token"),
                            ({"origin": "http://evil.example"}, "403 Forbidden: this Origin is not allowed")):
            with self.subTest(kw=kw), self.assertRaises((RpcError, ConnectionClosed)) as e:
                Client.websocket(url, **kw)
            self.assertIn(message, str(e.exception))

    def test_value_errors_name_the_type(self):
        with self.server.connect() as c:
            for value, message in (([1, 0], "color (SFColor): expected 3 numbers, not 2"),
                                   ("1 0 0", "color (SFColor): expected an array of 3 numbers"),
                                   ([[1, 0, 0]], "flat array, not nested")):
                with self.subTest(value=value), self.assertRaises(RpcError) as e:
                    c.submit([{"op": "set", "at": "Lamp#color", "value": value}])
                self.assertIn(message, e.exception.message)

    def test_encoding_attributes_are_not_fields(self):
        with self.server.connect("ed-token") as c:
            names = {f["name"] for f in c.describe("Lamp")["fields"]}
            self.assertFalse(names & {"DEF", "USE", "class", "id", "style", "IS"}, names)
            with self.assertRaises(RpcError) as e:
                c.submit([{"op": "set", "at": "Lamp#DEF", "value": "Other"}])
            self.assertEqual(e.exception.kind, "not_found")

    def test_audit_log(self):
        with self.server.connect() as c:
            c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.3}]).wait()
        lines = self.server.audit_lines()
        self.assertTrue(any(line.startswith("accepted ") and 'client="x3drc-python 0.2"' in line for line in lines))
        self.assertTrue(any(line.startswith("processed ") and "tick=" in line for line in lines))


class PolicyChecks(unittest.TestCase):
    def policy(self, text: str) -> Path:
        f = tempfile.NamedTemporaryFile("w", suffix=".json", delete=False)
        f.write(text)
        f.close()
        self.addCleanup(os.unlink, f.name)
        return Path(f.name)

    def test_policy_hosts_match_in_any_letter_case(self):
        srv = Server(policy=self.policy('{"hosts": ["LocalHost", "Scene.Example.com"]}'))
        try:
            base = {"Sec-WebSocket-Protocol": "x3drc.0"}
            for host in ("localhost", "LOCALHOST:1", "scene.example.com", "SCENE.example.COM"):
                self.assertEqual(raw_upgrade(srv.port, {**base, "Host": host}), 101, host)
            self.assertEqual(raw_upgrade(srv.port, {**base, "Host": "127.0.0.1"}), 403)
        finally:
            srv.stop()

    def test_expose_rules_that_match_nothing_are_refused(self):
        for rule, message in (('{"at": "Lmap", "fields": ["intensity"]}', "no such node"),
                              ('{"type": "pointlight", "fields": ["on"]}', "no such node type"),
                              ('{"at": "Lamp", "fields": ["intensty"]}', "no field intensty"),
                              ('{"at": "Lamp", "fields": ["set_intensity"]}', "name the field intensity")):
            with self.subTest(rule=rule):
                out = subprocess.run([SERVE, str(WORLD), "--policy", str(self.policy(f'{{"expose": [{rule}]}}')),
                                      "--stdio"], stdin=subprocess.DEVNULL, capture_output=True, text=True,
                                     timeout=30)
                self.assertEqual(out.returncode, 2, out.stderr)
                self.assertIn(message, out.stderr)

    def run_serve(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run([SERVE, *args], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)

    def test_a_policy_that_exposes_nothing_is_noted(self):
        note = "the policy exposes nothing"
        self.assertIn(note, self.run_serve(str(WORLD), "--stdio").stderr)
        self.assertNotIn(note, self.run_serve(str(WORLD), "--stdio", "--stdio-role", "editor").stderr)
        self.assertNotIn(note, self.run_serve(str(WORLD), "--stdio", "--policy", str(POLICY)).stderr)

    def test_help_and_bad_options(self):
        out = self.run_serve("--help")
        self.assertEqual((out.returncode, out.stderr), (0, ""))
        self.assertTrue(out.stdout.startswith("usage: x3drc-serve SCENE"))
        out = self.run_serve(str(WORLD), "--bogus")
        self.assertEqual((out.returncode, out.stderr),
                         (1, "x3drc-serve: unknown option: --bogus\nSee x3drc-serve --help.\n"))

        out = self.run_serve(str(WORLD), "--stdio", "--listen=here")
        self.assertEqual((out.returncode, out.stderr),
                         (1, "x3drc-serve: --listen takes HOST:PORT with a port from 0 to 65535, not 'here'\n"
                             "See x3drc-serve --help.\n"))
        out = self.run_serve("nowhere.x3d", "--stdio")
        self.assertEqual((out.returncode, out.stderr),
                         (2, "x3drc-serve: cannot read 'nowhere.x3d': no such file\n"))
        for listen in ("127.0.0.1", "127.0.0.1:http", "127.0.0.1:70000"):
            self.assertEqual(self.run_serve(str(WORLD), "--listen", listen).returncode, 1, listen)
        for side in ("0", "9000"):
            out = self.run_serve(str(WORLD), "--stdio", "--limit", f"maxPictureSide={side}")
            self.assertEqual(out.returncode, 1, out.stderr)
        out = self.run_serve(str(WORLD), "--stdio", "--console", tempfile.gettempdir())
        self.assertEqual(out.returncode, 2, out.stderr)
        self.assertIn("cannot open", out.stderr)

    def test_inlines_load_as_the_x3d_commands_load_them(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "model.gltf").write_text('{"asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], '
                                             '"nodes": [{"name": "FromModel", "translation": [1, 2, 3]}]}')
            scene = Path(d, "scene.x3d")
            scene.write_text("<X3D profile='Full' version='4.0'><Scene>"
                             "<Inline DEF='Model' url='\"model.gltf\"'/><Inline DEF='Gone' url='\"gone.x3d\"'/>"
                             "</Scene></X3D>")
            self.assertIn("could not load 'gone.x3d'", self.run_serve(str(scene), "--stdio").stderr)
            with Client.stdio([SERVE, str(scene), "--stdio", "--stdio-role", "editor"],
                              stderr=subprocess.DEVNULL) as c:
                rows = c.tree(depth=4)
                self.assertIn("FromModel", [row.get("def") for row in rows], rows)
            broken = Path(d, "broken.x3d")
            broken.write_text("<X3D><Scene>")
            out = self.run_serve(str(broken), "--stdio")
            self.assertEqual(out.returncode, 2, out.stderr)
            self.assertIn("x3drc-serve: failed to parse '", out.stderr)

    def test_rate_takes_a_whole_number_in_range(self):
        for rate in ("5x", "1e-12", "0", "nan", "2000"):
            with self.subTest(rate=rate):
                out = subprocess.run([SERVE, str(WORLD), "--stdio", "--rate", rate], stdin=subprocess.DEVNULL,
                                     capture_output=True, text=True, timeout=30)
                self.assertEqual(out.returncode, 1, out.stderr)


class Structure(AcceptanceBase):
    def test_an_editor_reads_the_tree_routes_and_text(self):
        with self.server.connect("ed-token") as c:
            self.assertEqual(c.session["protocol"], "0.2")
            rows = c.tree(depth=0)
            names = [row.get("def") for row in rows]
            self.assertEqual(names[:2], ["Lamp", "Marker"])
            self.assertEqual([row["index"] for row in rows], list(range(len(rows))))
            below = c.tree("Sh")
            self.assertEqual([(row.get("field"), row["type"], row["depth"]) for row in below],
                             [(None, "Shape", 0), ("appearance", "Appearance", 1), ("material", "Material", 2)])
            lamp = rows[0]["h"]
            self.assertEqual([(r["from"], r["to"]["field"]) for r in c.routes("Lamp")],
                             [({"h": lamp, "field": "intensity"}, "input")])
            self.assertGreater(len(c.routes()), 3)
            self.assertEqual(c.describe("Ap")["placements"], [{"into": below[0]["h"], "field": "appearance", "index": 0}])
            self.assertIn("<Material", c.export("Sh")["text"])
            self.assertTrue(json.loads(c.export("Sh", encoding="JSON")["text"])["X3D"])
        with self.server.connect() as c:
            with self.assertRaises(RpcError) as e:
                c.tree()
            self.assertEqual(e.exception.kind, "denied")

    def test_a_change_by_a_script_is_announced(self):
        srv = Server()
        try:
            with srv.connect("ed-token") as c:
                sub = c.watch_structure()
                root = c.tree("Root", depth=1)
                self.assertEqual([row.get("def") for row in root], ["Root", "Victim"])
                c.submit([{"op": "set", "at": "Marker#visible", "value": False}]).wait()
                change = sub.next()
                self.assertEqual(change["parents"], [root[0]["h"]])
                self.assertEqual(change["world"], c.session["clock"]["world"])
                self.assertEqual(len(c.tree("Root", depth=1)), 1)
                sub.close()
        finally:
            srv.stop()

    def test_the_end_of_the_world_has_its_own_close_code(self):
        srv = Server()
        c = srv.connect("ed-token")
        srv.stop()
        self.assertTrue(wait_for(lambda: c.closed))
        self.assertEqual(c.close_code, 4010)


class Editing(AcceptanceBase):
    def test_a_box_comes_moves_goes_and_comes_back(self):
        with self.server.connect("ed-token") as c, self.server.connect("ed-token") as other:
            self.assertIn("update.structure", c.session["granted"])
            sub = other.watch_structure()
            made = c.insert("<Transform DEF='NewBox'><Shape><Box/></Shape><TouchSensor DEF='NewTouch'/></Transform>")
            box = made["names"]["NewBox"]
            self.assertEqual(made["nodes"], [{"h": box, "type": "Transform"}])
            self.assertTrue(sub.next()["roots"])
            self.assertEqual(c.add_route("NewTouch#isActive", "NewBox#visible"), {})
            self.assertEqual(len(c.routes("NewTouch")), 1)
            c.remove_route("NewTouch#isActive", "NewBox#visible")
            root = other.query(name="Root")["nodes"][0]["h"]
            self.assertEqual(other.move("NewBox", into="$" + root), {"into": root, "field": "children"})
            c.insert(node="$" + box, before="Lamp")
            with self.assertRaises(RpcError) as e:
                c.remove("NewBox")
            self.assertEqual((e.exception.kind, e.exception.data["reason"]), ("placement_changed", "several_places"))
            self.assertEqual(c.remove("NewBox", from_={"into": "Root"}), {})
            self.assertEqual(c.remove("NewBox", all=True), {"removed": {"h": box, "type": "Transform"}})
            self.assertEqual(c.query(name="NewTouch")["nodes"], [])
            c.insert(node="$" + box)
            self.assertEqual(c.query(name="NewBox")["nodes"][0]["h"], box)
            c.remove("NewBox")

    def test_ops_go_with_the_edits(self):
        with self.server.connect("ed-token") as c:
            status = c.edit([{"edit": "insert", "as": "v", "text": "<Viewpoint DEF='Seat'/>"}],
                            [{"op": "set", "at": "$v#position", "value": [0, 0, 7]},
                             {"op": "send", "at": "$v#set_bind", "value": True}]).wait()
            self.assertEqual(status["ops"], ["applied", "applied"])
            self.assertEqual([f["value"] for f in c.read(["Seat#position", "Seat#isBound"])["fields"]], [[0, 0, 7], True])
            c.remove("Seat")

    def test_refusals(self):
        with self.server.connect("ed-token") as c:
            before = c.export()["text"]
            for text, kind in (("<Shape><Bax/></Shape>", "invalid_scene_text"), ("<Script/>", "denied"),
                               ("<Inline url='\"x.x3d\"'/>", "denied")):
                with self.assertRaises(RpcError) as e:
                    c.insert(text)
                self.assertEqual(e.exception.kind, kind)
            self.assertEqual(c.export()["text"].count("<"), before.count("<"))
        with self.server.connect() as c:
            with self.assertRaises(RpcError) as e:
                c.insert("<Group/>")
            self.assertEqual((e.exception.kind, e.exception.message), ("denied", "update.structure needs the editor role"))

    def test_messages_say_what_to_correct(self):
        with self.server.connect("ed-token") as c:
            c.insert("<Group DEF='Outer'><Group DEF='Inner'/></Group>")
            for edit, message in (
                    ({"text": "<Group visble='true'/>"}, "a problem in line 1: unknown field 'visble' on Group"),
                    ({"text": "<Shape a='1'/>\n<Shape b='1'/>"}, "2 problems, the first in line 1: unknown field 'a' on Shape"),
                    ({"text": "<Group>\n<Shape>\n</Group>"}, "in line 3: XML: end tag </Group> does not match <Shape>"),
                    ({"text": "<Group USE='Root'/>"}, "an insert with node instead of text"),
                    ({"text": "<Inline url='\"x.x3d\"'/>"}, "a node of type Inline needs the admin role (line 1)"),
                    ({"text": "<Material/>", "into": "Outer"}, "goes into a field 'material', and Group has none"),
                    ({"node": "Outer", "into": "Inner"}, "a node cannot go inside itself")):
                with self.subTest(edit=edit), self.assertRaises(RpcError) as e:
                    c.edit([{"edit": "insert", **edit}])
                self.assertIn(message, str(e.exception))
            c.insert(node="Inner")
            with self.assertRaises(RpcError) as e:
                c.remove("Inner")
            self.assertIn("say which one with from", str(e.exception))
            c.remove("Inner", all=True)
            c.remove("Outer")


class Stdio(unittest.TestCase):
    def test_session_over_stdio(self):
        c = Client.stdio([SERVE, str(WORLD), "--policy", str(POLICY), "--stdio", "--rate", "100"])
        self.assertEqual(c.session["role"], "operator")
        sub = c.subscribe(["Lamp#intensity"], initial=True)
        self.assertEqual(sub.initial[0]["value"], 0.5)
        s = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.125}])
        self.assertEqual(s.wait()["state"], "processed")
        self.assertEqual(sub.next()["value"], 0.125)
        with self.assertRaises(RpcError) as e:
            c.submit([{"op": "set", "at": "Link#url", "value": ["x.x3d"]}])
        self.assertEqual(e.exception.kind, "denied")
        c.close()
        self.assertEqual(c.transport.proc.returncode, 0)

    def test_stdio_role_and_line_limit(self):
        c = Client.stdio([SERVE, str(WORLD), "--policy", str(POLICY), "--stdio", "--stdio-role", "observer",
                          "--limit", "maxMessageBytes=2000"])
        self.assertEqual(c.session["role"], "observer")
        c.send_raw(json.dumps({"jsonrpc": "2.0", "id": 5, "method": "session.ping", "params": {"pad": "x" * 5000}}))
        msg = c.notifications.get(timeout=5)
        self.assertEqual(msg["error"]["data"]["kind"], "resource_limit")
        self.assertEqual(c.ping()["world"], c.session["clock"]["world"])
        c.close()


class Mcp(unittest.TestCase):
    def test_tools_over_stdio(self):
        env = dict(os.environ, X3DRC_SERVE=SERVE)
        proc = subprocess.Popen([sys.executable, "-m", "x3drc.mcp", "--serve", str(WORLD), "--policy", str(POLICY)],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)

        def rpc(i, method, params=None):
            proc.stdin.write(json.dumps({"jsonrpc": "2.0", "id": i, "method": method, "params": params or {}}) + "\n")
            proc.stdin.flush()
            return json.loads(proc.stdout.readline())

        try:
            init = rpc(1, "initialize", {"protocolVersion": "2025-06-18", "capabilities": {},
                                         "clientInfo": {"name": "t", "version": "0"}})
            self.assertEqual(init["result"]["serverInfo"]["name"], "x3drc-mcp")
            proc.stdin.write(json.dumps({"jsonrpc": "2.0", "method": "notifications/initialized"}) + "\n")
            tools = {t["name"] for t in rpc(2, "tools/list")["result"]["tools"]}
            self.assertEqual(tools, {"x3d_query", "x3d_describe", "x3d_read", "x3d_write", "x3d_watch", "x3d_status",
                                     "x3d_tree", "x3d_routes", "x3d_export", "x3d_edit", "x3d_save", "x3d_render",
                                     "x3d_click"})
            w = rpc(3, "tools/call", {"name": "x3d_write", "arguments": {
                "ops": [{"op": "set", "at": "Lamp#intensity", "value": 0.75}]}})
            self.assertFalse(w["result"]["isError"])
            self.assertEqual(json.loads(w["result"]["content"][0]["text"])["state"], "processed")
            r = rpc(4, "tools/call", {"name": "x3d_read", "arguments": {"fields": ["Lamp#intensity"]}})
            self.assertEqual(json.loads(r["result"]["content"][0]["text"])["fields"][0]["value"], 0.75)
            bad = rpc(5, "tools/call", {"name": "x3d_write", "arguments": {
                "ops": [{"op": "set", "at": "Link#url", "value": ["x"]}]}})
            self.assertTrue(bad["result"]["isError"])
            self.assertEqual(json.loads(bad["result"]["content"][0]["text"])["error"]["kind"], "denied")
        finally:
            proc.stdin.close()
            proc.wait(timeout=10)


class McpEditing(unittest.TestCase):
    def test_the_example_in_the_tool_description_works(self):
        client = Client.stdio([SERVE, str(WORLD), "--policy", str(POLICY), "--stdio", "--stdio-role", "editor",
                               "--rate", "100"])
        self.addCleanup(client.close)
        adapter = Adapter(client)
        self.assertIn("x3d_edit", adapter.instructions())
        text = next(t["description"] for t in TOOLS if t["name"] == "x3d_edit")
        example = next(line for line in text.split("\n") if line.startswith("{"))
        status = adapter.call_tool("x3d_edit", json.loads(example))
        self.assertEqual((status["state"], status["ops"]), ("processed", ["applied"]))
        self.assertEqual(sorted(status["edits"][0]["names"]), ["RedBox", "Touch"])
        self.assertEqual(client.read(["RedBox#scale"])["fields"][0]["value"], [2, 2, 2])
        with self.assertRaises(ValueError):
            adapter.call_tool("x3d_edit", {"edits": [{"edit": "copy", "node": "RedBox"}]})
        # What only the server can tell is a bad argument too.
        result = adapter.handle({"id": 1, "method": "tools/call", "params": {
            "name": "x3d_edit", "arguments": {"edits": [{"edit": "remove", "node": "RedBox", "into": "Root"}]}}})["result"]
        self.assertTrue(result["isError"])
        error = json.loads(result["content"][0]["text"])["error"]
        self.assertEqual((error["kind"], error["message"]), ("invalid_arguments", "unknown member 'into' in remove"))

    def test_an_editor_hears_that_the_policy_allows_no_edits(self):
        client = Client.stdio([SERVE, str(WORLD), "--stdio", "--stdio-role", "editor"])
        self.addCleanup(client.close)
        self.assertIn("x3d_edit is off", Adapter(client).instructions())


class McpRole(unittest.TestCase):
    def initialize(self, *flags: str) -> str:
        env = dict(os.environ, X3DRC_SERVE=SERVE)
        proc = subprocess.Popen([sys.executable, "-m", "x3drc.mcp", "--serve", str(WORLD), *flags],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, env=env)
        try:
            proc.stdin.write(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "0"}}}) + "\n")
            proc.stdin.flush()
            return json.loads(proc.stdout.readline())["result"]["instructions"]
        finally:
            proc.stdin.close()
            proc.wait(timeout=10)
            proc.stdout.close()

    def test_serve_keeps_the_policy_stdio_role(self):
        with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
            f.write('{"stdio": "observer"}')
        self.addCleanup(os.unlink, f.name)
        self.assertIn("as the observer role", self.initialize("--policy", f.name))
        self.assertIn("as the editor role", self.initialize("--policy", f.name, "--role", "editor"))
        self.assertIn("as the operator role", self.initialize())


class Console(unittest.TestCase):
    def test_console_page_is_served_and_its_origin_upgrades(self):
        srv = Server("--console", str(CONSOLE))
        try:
            with socket.create_connection(("127.0.0.1", srv.port), timeout=5) as s:
                s.sendall(f"GET / HTTP/1.1\r\nHost: 127.0.0.1:{srv.port}\r\n\r\n".encode())
                data = b""
                while chunk := s.recv(65536):
                    data += chunk
            self.assertTrue(data.startswith(b"HTTP/1.1 200"))
            self.assertIn(b"X3DRC console", data)
            host = f"127.0.0.1:{srv.port}"
            self.assertEqual(raw_upgrade(srv.port, {"Host": host, "Origin": f"http://{host}",
                                                    "Sec-WebSocket-Protocol": "x3drc.0"}), 101)
            # A client without an Origin header is not a browser and is not refused.
            self.assertEqual(raw_upgrade(srv.port, {"Host": host, "Sec-WebSocket-Protocol": "x3drc.0"}), 101)
            with srv.connect() as c:
                self.assertEqual(c.ping()["world"], c.session["clock"]["world"])
        finally:
            srv.stop()


if __name__ == "__main__":
    unittest.main()

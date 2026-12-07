"""X3DRC 0.1 client over WebSocket or stdio, standard library only.

    with Client.websocket("ws://127.0.0.1:8765/x3drc", token="op") as c:
        lamp = c.query(name="Lamp")["nodes"][0]["h"]
        sub = c.submit([{"op": "set", "at": f"${lamp}#intensity", "value": 0.4}])
        print(sub.wait())                      # the terminal update.status

The client never retries update.submit on its own: when a connection drops,
a submission without a terminal status has an unknown outcome
(Submission.state stays "accepted" or "submitted") and Submission.wait()
raises ConnectionClosed. Writer.write() coalesces changes: while one
submission is in flight, later writes merge into the next; a batch whose
update.submit got no answer goes back into the pending writes and is sent
with the next write() (its failure is in Writer.errors).
"""

from __future__ import annotations

import base64
import hashlib
import itertools
import json
import os
import queue
import socket
import ssl
import subprocess
import threading
import time
import urllib.parse
from typing import Any, Callable, Iterable

PROTOCOL = "0.1"
SUBPROTOCOL = "x3drc.0"
TERMINAL = ("processed", "failed", "cancelled")
_WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


class RpcError(Exception):
    """A JSON-RPC error response; `kind` is X3DRC's stable error name."""

    def __init__(self, error: dict):
        self.code = error.get("code")
        self.message = error.get("message", "")
        self.data = error.get("data") or {}
        self.kind = self.data.get("kind", "")
        super().__init__(f"{self.code} {self.kind}: {self.message}")


class ConnectionClosed(Exception):
    """The transport closed; `code` is the WebSocket close code when known."""

    def __init__(self, code: int | None = None, reason: str = ""):
        self.code = code
        self.reason = reason
        super().__init__(f"connection closed ({code}) {reason}".strip())


# Handed to each waiting request when the connection closes.
_CLOSED: dict = {"closed": True}


# --- transports ---------------------------------------------------------------


class WebSocketTransport:
    """A minimal RFC 6455 client: text messages, masking, fragmentation.
    wss:// URLs (a TLS-terminating proxy in front of the server) use `ssl_context`,
    by default the system trust store."""

    def __init__(self, url: str, *, bearer: str | None = None, origin: str | None = None,
                 host_header: str | None = None, subprotocols: Iterable[str] = (SUBPROTOCOL,),
                 fragment_size: int | None = None, timeout: float = 10.0,
                 ssl_context: ssl.SSLContext | None = None):
        u = urllib.parse.urlparse(url)
        if u.scheme not in ("ws", "wss") or not u.hostname:
            raise ValueError("a ws:// or wss:// URL with a host is required")
        secure = u.scheme == "wss"
        port = u.port or (443 if secure else 80)
        self.fragment_size = fragment_size
        self.close_code: int | None = None
        self.close_reason = ""
        sock = socket.create_connection((u.hostname, port), timeout=timeout)
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        if secure:
            context = ssl_context or ssl.create_default_context()
            sock = context.wrap_socket(sock, server_hostname=u.hostname)
        self.sock = sock
        key = base64.b64encode(os.urandom(16)).decode()
        # An IPv6 literal goes in brackets (RFC 7230 §5.4, RFC 3986 §3.2.2).
        hostname = f"[{u.hostname}]" if ":" in u.hostname else u.hostname
        host = host_header or (hostname if u.port is None else f"{hostname}:{port}")
        lines = [f"GET {u.path or '/'} HTTP/1.1", f"Host: {host}", "Upgrade: websocket",
                 "Connection: Upgrade", f"Sec-WebSocket-Key: {key}", "Sec-WebSocket-Version: 13"]
        protocols = list(subprotocols)
        if protocols:
            lines.append("Sec-WebSocket-Protocol: " + ", ".join(protocols))
        if origin:
            lines.append(f"Origin: {origin}")
        if bearer:
            lines.append(f"Authorization: Bearer {bearer}")
        self.sock.sendall(("\r\n".join(lines) + "\r\n\r\n").encode())
        head = b""
        while b"\r\n\r\n" not in head:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ConnectionClosed(None, "closed during the handshake")
            head += chunk
        head, self.buffer = head.split(b"\r\n\r\n", 1)
        status_line, *header_lines = head.decode("latin-1").split("\r\n")
        self.status = int(status_line.split()[1])
        if self.status != 101:
            self.sock.close()
            raise ConnectionClosed(None, f"upgrade refused: {status_line}")
        headers: dict[str, str] = {}
        for line in header_lines:
            name, _, value = line.partition(":")
            headers[name.strip().lower()] = value.strip()
        expected = base64.b64encode(hashlib.sha1((key + _WS_GUID).encode()).digest()).decode()
        self.subprotocol = headers.get("sec-websocket-protocol") or None
        if headers.get("sec-websocket-accept") != expected:
            self.sock.close()
            raise ConnectionClosed(None, "the upgrade answer has a wrong Sec-WebSocket-Accept")
        if self.subprotocol not in (protocols or [None]):
            self.sock.close()
            raise ConnectionClosed(None, f"the server chose subprotocol {self.subprotocol!r}")
        self.sock.settimeout(None)
        self.send_lock = threading.Lock()

    def _frame(self, opcode: int, payload: bytes, fin: bool = True) -> bytes:
        head = bytes([(0x80 if fin else 0) | opcode])
        n = len(payload)
        if n < 126:
            head += bytes([0x80 | n])
        elif n < 65536:
            head += bytes([0x80 | 126]) + n.to_bytes(2, "big")
        else:
            head += bytes([0x80 | 127]) + n.to_bytes(8, "big")
        mask = os.urandom(4)
        return head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload))

    def send(self, text: str) -> None:
        data = text.encode()
        with self.send_lock:
            if self.fragment_size and len(data) > self.fragment_size:
                parts = [data[i:i + self.fragment_size] for i in range(0, len(data), self.fragment_size)]
                for i, part in enumerate(parts):
                    self.sock.sendall(self._frame(0x1 if i == 0 else 0x0, part, i == len(parts) - 1))
            else:
                self.sock.sendall(self._frame(0x1, data))

    def _read(self, n: int) -> bytes:
        while len(self.buffer) < n:
            chunk = self.sock.recv(65536)
            if not chunk:
                raise ConnectionClosed(self.close_code, self.close_reason)
            self.buffer += chunk
        out, self.buffer = self.buffer[:n], self.buffer[n:]
        return out

    def receive(self) -> str:
        message = b""
        while True:
            b0, b1 = self._read(2)
            opcode, n = b0 & 0x0F, b1 & 0x7F
            if n == 126:
                n = int.from_bytes(self._read(2), "big")
            elif n == 127:
                n = int.from_bytes(self._read(8), "big")
            payload = self._read(n)
            if opcode == 0x8:
                self.close_code = int.from_bytes(payload[:2], "big") if len(payload) >= 2 else 1005
                self.close_reason = payload[2:].decode(errors="replace")
                try:
                    with self.send_lock:
                        self.sock.sendall(self._frame(0x8, payload[:2]))
                except OSError:
                    pass
                raise ConnectionClosed(self.close_code, self.close_reason)
            if opcode == 0x9:
                with self.send_lock:
                    self.sock.sendall(self._frame(0xA, payload))
                continue
            if opcode == 0xA:
                continue
            message += payload
            if b0 & 0x80:
                return message.decode()

    def close(self) -> None:
        try:
            with self.send_lock:
                self.sock.sendall(self._frame(0x8, (1000).to_bytes(2, "big")))
        except OSError:
            pass
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        self.sock.close()


class StdioTransport:
    """One JSON-RPC message per line to and from a child process."""

    def __init__(self, argv: list[str], *, stderr=None):
        self.proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=stderr, bufsize=0)
        self.close_code: int | None = None
        self.send_lock = threading.Lock()

    def send(self, text: str) -> None:
        if "\n" in text:
            raise ValueError("a stdio message is one line")
        with self.send_lock:
            self.proc.stdin.write(text.encode() + b"\n")
            self.proc.stdin.flush()

    def receive(self) -> str:
        line = self.proc.stdout.readline()
        if not line:
            raise ConnectionClosed(None, "the server process ended")
        return line.decode().rstrip("\n")

    def close(self) -> None:
        try:
            self.proc.stdin.close()
        except OSError:
            pass
        try:
            self.proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            self.proc.wait()
        self.proc.stdout.close()


# --- the client ---------------------------------------------------------------


class Submission:
    """One update.submit; its state follows update.status notifications."""

    def __init__(self, client: "Client", sid: str):
        self.client = client
        self.id = sid
        self.state = "accepted"
        self.statuses: list[dict] = []
        self._done = threading.Event()
        self._wake = threading.Event()  # terminal status or connection lost
        self._callbacks: list[Callable[["Submission"], None]] = []
        self._callback_lock = threading.Lock()

    @property
    def done(self) -> bool:
        return self._done.is_set()

    @property
    def final(self) -> dict | None:
        return self.statuses[-1] if self.done else None

    def wait(self, timeout: float | None = 10.0) -> dict:
        """The terminal status. Raises TimeoutError, or ConnectionClosed when
        the connection dropped first (the outcome is then unknown)."""
        self._wake.wait(timeout)
        if not self._done.is_set():
            if self.client.closed:
                raise ConnectionClosed(None, f"{self.id} outcome unknown")
            raise TimeoutError(f"{self.id} is still {self.state}")
        return self.statuses[-1]

    def on_done(self, fn: Callable[["Submission"], None]) -> None:
        """Call `fn` once, when the submission reaches a terminal status (at
        once if it already has)."""
        with self._callback_lock:
            if not self.done:
                self._callbacks.append(fn)
                return
        fn(self)

    def _update(self, status: dict) -> None:
        self.state = status["state"]
        self.statuses.append(status)
        if self.state in TERMINAL:
            with self._callback_lock:
                self._done.set()
                callbacks, self._callbacks = self._callbacks, []
            self._wake.set()
            for fn in callbacks:
                fn(self)


class Subscription:
    """Changes for one subscription, from events.frame notifications. At most
    `max_changes` wait in `changes`: past that the oldest is dropped and
    counted in `dropped`, so a subscription nobody reads stays bounded."""

    def __init__(self, client: "Client", result: dict, max_changes: int = 10000):
        self.client = client
        self.id = result["subscription"]
        self.tick = result.get("tick")
        self.initial = result.get("initial", [])
        self.changes: "queue.Queue[dict]" = queue.Queue(maxsize=max_changes)
        self.dropped = 0
        self.overflows: list[dict] = []
        self.lost: list[dict] = []

    def _put(self, change: dict) -> None:
        while True:
            try:
                self.changes.put_nowait(change)
                return
            except queue.Full:
                try:
                    self.changes.get_nowait()
                    self.dropped += 1
                except queue.Empty:
                    pass

    def next(self, timeout: float | None = 5.0) -> dict:
        """The next change: {sub, h, field, value, tick, time}."""
        return self.changes.get(timeout=timeout)

    def drain(self) -> list[dict]:
        out = []
        while True:
            try:
                out.append(self.changes.get_nowait())
            except queue.Empty:
                return out

    def close(self) -> None:
        self.client.unsubscribe(self)


class Client:
    def __init__(self, transport, *, token: str | None = None, name: str = "x3drc-python",
                 version: str = "0.1", want: Iterable[str] | None = None, hello: bool = True,
                 max_notifications: int = 10000):
        self.transport = transport
        self.closed = False
        self.close_code: int | None = None
        self._ids = itertools.count(1)
        self._pending: dict[int, "queue.Queue[dict]"] = {}
        self._lock = threading.Lock()
        self._submissions: dict[str, Submission] = {}
        self._early: dict[str, list[dict]] = {}
        self._subs: dict[str, Subscription] = {}
        # Every notification, newest kept: past max_notifications the oldest
        # is dropped, so a client that never reads this queue stays bounded.
        self.notifications: "queue.Queue[dict]" = queue.Queue(maxsize=max_notifications)
        self._reader = threading.Thread(target=self._read, daemon=True)
        self._reader.start()
        self.session: dict | None = None
        if hello:
            self.session = self.hello(token=token, name=name, version=version, want=want)

    @classmethod
    def websocket(cls, url: str, *, token: str | None = None, bearer: str | None = None,
                  origin: str | None = None, fragment_size: int | None = None, **kw) -> "Client":
        return cls(WebSocketTransport(url, bearer=bearer, origin=origin, fragment_size=fragment_size),
                   token=token, **kw)

    @classmethod
    def stdio(cls, argv: list[str], *, stderr=None, **kw) -> "Client":
        return cls(StdioTransport(argv, stderr=stderr), **kw)

    def __enter__(self) -> "Client":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    # --- plumbing --------------------------------------------------------------

    def _read(self) -> None:
        try:
            while True:
                msg = json.loads(self.transport.receive())
                if not isinstance(msg, dict):
                    continue
                if "id" in msg and "method" not in msg:
                    with self._lock:
                        q = self._pending.get(msg["id"])
                    if q is not None:
                        q.put(msg)
                    else:
                        # An error with "id": null (parse error, batch, oversized
                        # message) answers no request this client can name.
                        self._post(msg)
                    continue
                self._notify(msg)
        except (ConnectionClosed, OSError, ValueError) as e:
            self.close_code = getattr(e, "code", None) or getattr(self.transport, "close_code", None)
        finally:
            with self._lock:
                self.closed = True
                pending = list(self._pending.values())
                waiting = list(self._submissions.values())
            for q in pending:
                q.put(_CLOSED)
            for sub in waiting:
                sub._wake.set()

    def _post(self, msg: dict) -> None:
        while True:
            try:
                self.notifications.put_nowait(msg)
                return
            except queue.Full:
                try:
                    self.notifications.get_nowait()
                except queue.Empty:
                    pass

    def _notify(self, msg: dict) -> None:
        method, params = msg.get("method"), msg.get("params", {})
        if method == "update.status":
            with self._lock:
                sub = self._submissions.get(params["submission"])
                if sub is None:
                    self._early.setdefault(params["submission"], []).append(params)
                elif params.get("state") in TERMINAL:
                    # Finished submissions are not tracked further.
                    del self._submissions[sub.id]
            if sub is not None:
                sub._update(params)
        elif method == "events.frame":
            for change in params.get("changes", []):
                with self._lock:
                    s = self._subs.get(change["sub"])
                if s is not None:
                    s._put(dict(change, tick=params["tick"], time=params["time"]))
        elif method in ("events.overflow", "events.lost"):
            with self._lock:
                s = self._subs.get(params["sub"])
            if s is not None:
                (s.overflows if method == "events.overflow" else s.lost).append(params)
        self._post(msg)

    def send_raw(self, text: str) -> None:
        self.transport.send(text)

    def request(self, method: str, params: dict | None = None, timeout: float = 10.0) -> dict:
        """The full response message for one request."""
        rid = next(self._ids)
        q: "queue.Queue[dict]" = queue.Queue()
        with self._lock:
            if self.closed:
                raise ConnectionClosed(self.close_code, "connection closed")
            self._pending[rid] = q
        try:
            msg = {"jsonrpc": "2.0", "id": rid, "method": method}
            if params is not None:
                msg["params"] = params
            self.transport.send(json.dumps(msg, separators=(",", ":"), allow_nan=False))
            try:
                resp = q.get(timeout=timeout)
            except queue.Empty:
                raise TimeoutError(f"no response to {method} within {timeout} s") from None
            if resp is _CLOSED:
                raise ConnectionClosed(self.close_code, "connection closed")
            return resp
        finally:
            with self._lock:
                self._pending.pop(rid, None)

    def call(self, method: str, params: dict | None = None, timeout: float = 10.0) -> Any:
        """The result of one request; raises RpcError for an error response."""
        resp = self.request(method, params, timeout)
        if "error" in resp:
            raise RpcError(resp["error"])
        return resp["result"]

    # --- methods ---------------------------------------------------------------

    def hello(self, *, token: str | None = None, name: str = "x3drc-python", version: str = "0.1",
              want: Iterable[str] | None = None) -> dict:
        params: dict = {"protocol": {"min": PROTOCOL, "max": PROTOCOL},
                        "client": {"name": name, "version": version}}
        if token is not None:
            params["auth"] = {"token": token}
        if want is not None:
            params["want"] = list(want)
        return self.call("session.hello", params)

    def ping(self) -> dict:
        return self.call("session.ping")

    def query(self, **params) -> dict:
        return self.call("scene.query", params)

    def query_all(self, **params) -> list[dict]:
        nodes, cursor = [], None
        while True:
            page = self.query(**params, **({"cursor": cursor} if cursor else {}))
            nodes += page["nodes"]
            cursor = page["next"]
            if not cursor:
                return nodes

    def describe(self, at: str) -> dict:
        return self.call("scene.describe", {"at": at})

    def read(self, fields: list[str]) -> dict:
        return self.call("scene.read", {"fields": fields})

    def submit(self, ops: list[dict]) -> Submission:
        result = self.call("update.submit", {"ops": ops})
        sub = Submission(self, result["submission"])
        with self._lock:
            early = self._early.pop(sub.id, [])
            if not any(st.get("state") in TERMINAL for st in early):
                self._submissions[sub.id] = sub
            if self.closed:
                sub._wake.set()
        for status in early:
            sub._update(status)
        return sub

    def subscribe(self, select: list[str], *, policy: str = "latest", initial: bool = False,
                  max_changes: int = 10000) -> Subscription:
        result = self.call("events.subscribe", {"select": [{"at": a} for a in select],
                                                "policy": policy, "initial": initial})
        s = Subscription(self, result, max_changes)
        with self._lock:
            self._subs[s.id] = s
        return s

    def unsubscribe(self, sub: Subscription | str) -> None:
        sid = sub if isinstance(sub, str) else sub.id
        self.call("events.unsubscribe", {"subscription": sid})
        with self._lock:
            self._subs.pop(sid, None)

    def close(self) -> None:
        if not self.closed:
            try:
                self.call("session.close", timeout=2.0)
            except Exception:
                pass
        self.transport.close()
        self._reader.join(timeout=2.0)

    def writer(self) -> "Writer":
        return Writer(self)


class Writer:
    """Coalesces writes: while one submission is in flight, later writes to
    the same address merge (the last wins) into the next submission."""

    def __init__(self, client: Client):
        self.client = client
        self.pending: dict[str, Any] = {}
        self.inflight: Submission | None = None
        self.results: list[dict] = []
        self.errors: list[Exception] = []
        # Re-entrant: a submission that is already finished when submit()
        # returns runs _done inside _flush_locked.
        self._lock = threading.RLock()

    def write(self, at: str, value: Any) -> None:
        with self._lock:
            self.pending.pop(at, None)
            self.pending[at] = value
            if self.inflight is None:
                self._flush_locked()

    def _flush_locked(self) -> None:
        if not self.pending or self.client.closed:
            return
        batch = self.pending
        ops = [{"op": "set", "at": at, "value": v} for at, v in batch.items()]
        self.pending = {}
        try:
            self.inflight = self.client.submit(ops)
        except RpcError as e:
            self.errors.append(e)
            self.inflight = None
            return
        except (TimeoutError, ConnectionClosed, OSError) as e:
            # No answer: the writes go back to pending (newer ones win) for the
            # next write() to retry, and the failure is recorded.
            self.errors.append(e)
            self.inflight = None
            self.pending = {**batch, **self.pending}
            return
        self.inflight.on_done(self._done)

    def _done(self, sub: Submission) -> None:
        with self._lock:
            self.results.append(sub.final)
            if self.inflight is sub:
                self.inflight = None
                threading.Thread(target=self._flush_later, daemon=True).start()

    def _flush_later(self) -> None:
        with self._lock:
            if self.inflight is None:
                self._flush_locked()

    def wait_idle(self, timeout: float = 10.0) -> None:
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            with self._lock:
                if self.inflight is None and not self.pending:
                    return
            time.sleep(0.005)
        raise TimeoutError("writes still in flight")

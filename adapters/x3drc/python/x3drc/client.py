"""X3DRC 0.2 client over WebSocket or stdio, standard library only.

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
import collections
import hashlib
import itertools
import json
import logging
import os
import queue
import selectors
import socket
import ssl
import subprocess
import threading
import time
import urllib.parse
from typing import Any, Callable, Iterable

PROTOCOL = "0.2"
OLDEST_PROTOCOL = "0.1"
SUBPROTOCOL = "x3drc.0"
TERMINAL = ("processed", "failed", "cancelled")
_Selector = getattr(selectors, "PollSelector", selectors.SelectSelector)
_log = logging.getLogger("x3drc")
_WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


class RpcError(Exception):
    """A JSON-RPC error response; `kind` is X3DRC's stable error name."""

    def __init__(self, error: dict):
        self.code = error.get("code")
        self.message = error.get("message", "")
        self.data = error.get("data") or {}
        self.kind = self.data.get("kind", "")
        super().__init__(f"{self.code} {self.kind}".rstrip() + f": {self.message}")


class ConnectionClosed(Exception):
    """The transport closed; `code` is the WebSocket close code when known."""

    def __init__(self, code: int | None = None, reason: str = ""):
        self.code = code
        self.reason = reason
        super().__init__("connection closed" + (f" ({code})" if code else "") + (f": {reason}" if reason else ""))


def _no_str(addresses) -> None:
    # A str is a sequence too: its letters would be sent as addresses.
    if isinstance(addresses, str):
        raise TypeError(f"expected a list of addresses, such as [{addresses!r}], not a str")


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
        self.sock = sock
        self._tls = secure
        self.send_lock = threading.Lock()
        try:
            if secure:
                context = ssl_context or ssl.create_default_context()
                self.sock = context.wrap_socket(sock, server_hostname=u.hostname)
            self._upgrade(u, port, bearer, origin, host_header, list(subprotocols))
        except BaseException:
            self.sock.close()
            raise
        # One OpenSSL connection takes one call at a time. A reader blocked in
        # recv would hold it, so TLS sockets do not block and wait outside it.
        self._tls_lock = threading.Lock()
        self.sock.settimeout(0 if secure else None)

    def _upgrade(self, u, port, bearer, origin, host_header, protocols) -> None:
        key = base64.b64encode(os.urandom(16)).decode()
        # An IPv6 literal goes in brackets (RFC 7230 §5.4, RFC 3986 §3.2.2).
        hostname = f"[{u.hostname}]" if ":" in u.hostname else u.hostname
        host = host_header or (hostname if u.port is None else f"{hostname}:{port}")
        target = (u.path or "/") + (f"?{u.query}" if u.query else "")
        lines = [f"GET {target} HTTP/1.1", f"Host: {host}", "Upgrade: websocket",
                 "Connection: Upgrade", f"Sec-WebSocket-Key: {key}", "Sec-WebSocket-Version: 13"]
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
            if head[:7] != b"HTTP/1."[:len(head)] or len(head) > 65536:
                raise ConnectionClosed(None, "the server's answer is not a WebSocket upgrade")
        head, self.buffer = head.split(b"\r\n\r\n", 1)
        status_line, *header_lines = head.decode("latin-1").split("\r\n")
        status = status_line.split()[1:2]
        self.status = int(status[0]) if status and status[0].isdigit() else 0
        if self.status != 101:
            why = self._refusal()
            raise ConnectionClosed(None, f"upgrade refused: {status_line}" + (f": {why}" if why else ""))
        headers: dict[str, str] = {}
        for line in header_lines:
            name, _, value = line.partition(":")
            headers[name.strip().lower()] = value.strip()
        expected = base64.b64encode(hashlib.sha1((key + _WS_GUID).encode()).digest()).decode()
        self.subprotocol = headers.get("sec-websocket-protocol") or None
        if headers.get("sec-websocket-accept") != expected:
            raise ConnectionClosed(None, "the upgrade answer has a wrong Sec-WebSocket-Accept")
        if self.subprotocol not in (protocols or [None]):
            raise ConnectionClosed(None, f"the server chose subprotocol {self.subprotocol!r}")

    def _refusal(self) -> str:
        """The first line of a refused upgrade's body, where the server says why."""
        body = self.buffer
        try:
            self.sock.settimeout(1)
            while len(body) < 1024 and (chunk := self.sock.recv(1024)):
                body += chunk
        except OSError:
            pass
        line = body.decode(errors="replace").strip().partition("\n")[0].strip()
        return line[:200] if line.isprintable() and not line.startswith("<") else ""

    def _wait_tls(self, call):
        """Run a non-blocking TLS call, waiting for the socket outside the lock."""
        while True:
            try:
                with self._tls_lock:
                    return call()
            except ssl.SSLWantReadError:
                event = selectors.EVENT_READ
            except ssl.SSLWantWriteError:
                event = selectors.EVENT_WRITE
            # Not epoll: it forgets a socket that close() closes, and never returns.
            with _Selector() as selector:
                selector.register(self.sock, event)
                # Look again each second: a close() from another thread does not
                # always end the wait (macOS), and `call` then raises.
                selector.select(1)

    def _send(self, data: bytes) -> None:
        if not self._tls:
            self.sock.sendall(data)
            return
        view = memoryview(data)
        while view:
            view = view[self._wait_tls(lambda: self.sock.send(view)):]

    def _recv(self) -> bytes:
        if not self._tls:
            return self.sock.recv(65536)
        return self._wait_tls(lambda: self.sock.recv(65536))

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
        key = (mask * (n // 4 + 1))[:n]
        return head + mask + (int.from_bytes(payload, "big") ^ int.from_bytes(key, "big")).to_bytes(n, "big")

    def send(self, text: str) -> None:
        """Send one message."""
        data = text.encode()
        with self.send_lock:
            if self.fragment_size and len(data) > self.fragment_size:
                parts = [data[i:i + self.fragment_size] for i in range(0, len(data), self.fragment_size)]
                for i, part in enumerate(parts):
                    self._send(self._frame(0x1 if i == 0 else 0x0, part, i == len(parts) - 1))
            else:
                self._send(self._frame(0x1, data))

    def _read(self, n: int) -> bytes:
        while len(self.buffer) < n:
            chunk = self._recv()
            if not chunk:
                raise ConnectionClosed(self.close_code, self.close_reason)
            self.buffer += chunk
        out, self.buffer = self.buffer[:n], self.buffer[n:]
        return out

    def receive(self) -> str:
        """The next message; raises ConnectionClosed at the end."""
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
                        self._send(self._frame(0x8, payload[:2]))
                except OSError:
                    pass
                raise ConnectionClosed(self.close_code, self.close_reason)
            if opcode == 0x9:
                with self.send_lock:
                    self._send(self._frame(0xA, payload))
                continue
            if opcode == 0xA:
                continue
            message += payload
            if b0 & 0x80:
                return message.decode()

    def close(self) -> None:
        """Send a close frame and close the socket."""
        try:
            with self.send_lock:
                self._send(self._frame(0x8, (1000).to_bytes(2, "big")))
        except OSError:
            pass
        with self._tls_lock:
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
        self._buffer = bytearray()

    def send(self, text: str) -> None:
        """Send one message, which must be one line."""
        if "\n" in text:
            raise ValueError("a stdio message is one line")
        with self.send_lock:
            data = memoryview(text.encode() + b"\n")
            while data:  # a signal can cut a raw write short
                data = data[self.proc.stdin.write(data):]

    def receive(self) -> str:
        """The next message; raises ConnectionClosed when the process closed its output."""
        scanned = 0
        while (end := self._buffer.find(b"\n", scanned)) < 0:
            scanned = len(self._buffer)
            chunk = self.proc.stdout.read(65536)
            if not chunk:
                raise ConnectionClosed(None, self._ended())
            self._buffer += chunk
        line = self._buffer[:end].decode()
        del self._buffer[:end + 1]
        return line

    def _ended(self) -> str:
        try:
            code = self.proc.wait(timeout=1)
        except subprocess.TimeoutExpired:
            return "the server process closed its output"
        return "the server process ended" + (f" with exit code {code}" if code else "")

    def close(self) -> None:
        """Close the process's input and wait for its end; kill it after 5 seconds."""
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
    """One update.submit or update.structure; its state follows update.status notifications."""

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
        """Whether a terminal status arrived."""
        return self._done.is_set()

    @property
    def final(self) -> dict | None:
        """The terminal status, or None before it."""
        return self.statuses[-1] if self.done else None

    def wait(self, timeout: float | None = 10.0) -> dict:
        """The terminal status. Raises TimeoutError, or ConnectionClosed when
        the connection dropped first (the outcome is then unknown)."""
        self._wake.wait(timeout)
        if not self._done.is_set():
            if self.client.closed:
                raise ConnectionClosed(self.client.close_code, f"the outcome of {self.id} is unknown")
            raise TimeoutError(f"no outcome for {self.id} within {timeout} s; it is still {self.state}")
        return self.statuses[-1]

    def on_done(self, fn: Callable[["Submission"], None]) -> None:
        """Call `fn` once, when the submission reaches a terminal status (at
        once if it already has). The call usually comes from the client's
        reader thread, where a request would wait for itself: hand further
        requests to another thread. An exception from `fn` is logged."""
        with self._callback_lock:
            if not self.done:
                self._callbacks.append(fn)
                return
        self._run(fn)

    def _run(self, fn: Callable[["Submission"], None]) -> None:
        try:
            fn(self)
        except Exception:
            _log.exception("an on_done callback of %s failed", self.id)

    def _update(self, status: dict) -> None:
        self.state = status["state"]
        self.statuses.append(status)
        if self.state in TERMINAL:
            with self._callback_lock:
                self._done.set()
                callbacks, self._callbacks = self._callbacks, []
            self._wake.set()
            for fn in callbacks:
                self._run(fn)


class Subscription:
    """Changes for one subscription, from events.frame or events.structure
    notifications. At most `max_changes` wait in `changes`: past that the
    oldest is dropped and counted in `dropped`, so a subscription nobody
    reads stays bounded."""

    def __init__(self, client: "Client", result: dict, max_changes: int = 10000):
        self.client = client
        self.id = result["subscription"]
        self.tick = result.get("tick")
        self.initial = result.get("initial", [])
        self.changes: "collections.deque[dict]" = collections.deque()
        self.max_changes = max_changes
        self.dropped = 0
        self.overflows: list[dict] = []
        self.lost: list[dict] = []
        self._ready = threading.Condition()

    def _put(self, change: dict) -> None:
        with self._ready:
            if self.max_changes and len(self.changes) >= self.max_changes:
                self.changes.popleft()
                self.dropped += 1
            self.changes.append(change)
            self._ready.notify()

    def _wake(self) -> None:
        with self._ready:
            self._ready.notify_all()

    def next(self, timeout: float | None = 5.0) -> dict:
        """The next change: {sub, h, field, value, tick, time}, or for
        watch_structure() {sub, world, tick} with parents, roots, routes or
        resync. Raises queue.Empty on timeout, or ConnectionClosed once the
        connection has dropped and no change is left."""
        with self._ready:
            self._ready.wait_for(lambda: self.changes or self.client.closed, timeout)
            if self.changes:
                return self.changes.popleft()
        if self.client.closed:
            raise ConnectionClosed(self.client.close_code, self.client.close_reason)
        raise queue.Empty

    def drain(self) -> list[dict]:
        """Take every queued change, without waiting."""
        with self._ready:
            out = list(self.changes)
            self.changes.clear()
        return out

    def close(self) -> None:
        """End the subscription."""
        self.client.unsubscribe(self)


class Client:
    """An X3DRC session over a transport, usually from Client.websocket() or
    Client.stdio(). Use it in a with block or close() it. Requests raise
    RpcError when the server refuses them, TimeoutError without an answer and
    ConnectionClosed after a drop. `session` holds the server's answer to the
    hello: role, granted, limits and clock.

    A node address is a DEF name ("Lamp"), a handle with a dollar sign
    ("$n-1") or a path ("/roots/0", "Rig::Head"); a field address adds the
    field ("Lamp#intensity")."""

    def __init__(self, transport, *, token: str | None = None, name: str = "x3drc-python",
                 version: str = PROTOCOL, want: Iterable[str] | None = None, hello: bool = True,
                 max_notifications: int = 10000):
        self.transport = transport
        self.closed = False
        self._closing = False
        self.close_code: int | None = None
        self.close_reason = ""
        self._ids = itertools.count(1)
        # Request id to its waiting queue and what the reader makes of the result.
        self._pending: dict[int, tuple["queue.Queue[dict]", Callable[[dict], Any] | None]] = {}
        self._lock = threading.Lock()
        self._submissions: dict[str, Submission] = {}
        self._subs: dict[str, Subscription] = {}
        # Every notification, newest kept: past max_notifications the oldest
        # is dropped, so a client that never reads this queue stays bounded.
        self.notifications: "queue.Queue[dict]" = queue.Queue(maxsize=max_notifications)
        self._reader = threading.Thread(target=self._read, daemon=True)
        self._reader.start()
        self.session: dict | None = None
        if hello:
            try:
                self.session = self.hello(token=token, name=name, version=version, want=want)
            except BaseException:
                # The caller gets no client to close.
                self._shut()
                raise

    @classmethod
    def websocket(cls, url: str, *, token: str | None = None, bearer: str | None = None,
                  origin: str | None = None, fragment_size: int | None = None, **kw) -> "Client":
        """Connect to a server at a ws:// or wss:// URL. `token` goes in the hello and
        `bearer` in an Authorization header. Further keywords go to Client()."""
        return cls(WebSocketTransport(url, bearer=bearer, origin=origin, fragment_size=fragment_size),
                   token=token, **kw)

    @classmethod
    def stdio(cls, argv: list[str], *, stderr=None, **kw) -> "Client":
        """Start a server as a child process, such as ["x3drc-serve", "scene.x3d", "--stdio"],
        and talk to it over its stdin and stdout. close() ends it."""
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
                        q, accept = self._pending.get(msg["id"], (None, None))
                    if q is not None:
                        if accept is not None and "result" in msg:
                            # Here, before the next message, which may
                            # already be about the object it makes.
                            msg["result"] = accept(msg["result"])
                        q.put(msg)
                    else:
                        # An error with "id": null (parse error, batch, oversized
                        # message) answers no request this client can name.
                        self._post(msg)
                    continue
                self._notify(msg)
        except Exception as e:  # a closed transport, or a message outside the protocol
            if not self._closing and not isinstance(e, (ConnectionClosed, OSError)):
                _log.warning("the connection ended on an unreadable message: %r", e)
            self.close_code = getattr(e, "code", None) or getattr(self.transport, "close_code", None)
            self.close_reason = getattr(e, "reason", "") if isinstance(e, ConnectionClosed) else str(e)
        finally:
            with self._lock:
                self.closed = True
                pending = list(self._pending.values())
                waiting = list(self._submissions.values())
                subscriptions = list(self._subs.values())
            for q, _ in pending:
                q.put(_CLOSED)
            for sub in waiting:
                sub._wake.set()
            for s in subscriptions:
                s._wake()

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
                if sub is not None and params.get("state") in TERMINAL:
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
        elif method == "events.structure":
            with self._lock:
                s = self._subs.get(params["sub"])
            if s is not None:
                s._put(params)
        elif method in ("events.overflow", "events.lost"):
            with self._lock:
                s = self._subs.get(params["sub"])
            if s is not None:
                (s.overflows if method == "events.overflow" else s.lost).append(params)
        self._post(msg)

    def send_raw(self, text: str) -> None:
        """Send text as it is, without waiting for an answer."""
        self.transport.send(text)

    def request(self, method: str, params: dict | None = None, timeout: float = 10.0) -> dict:
        """The full response message for one request."""
        return self._request(method, params, timeout)

    def _request(self, method: str, params: dict | None, timeout: float,
                 accept: Callable[[dict], Any] | None = None) -> dict:
        if threading.current_thread() is self._reader:
            raise RuntimeError(f"{method} from an on_done callback: the thread that calls it reads the "
                               "answers, so make requests from another thread")
        msg = {"jsonrpc": "2.0", "id": next(self._ids), "method": method}
        if params is not None:
            msg["params"] = params
        text = json.dumps(msg, separators=(",", ":"), allow_nan=False)
        rid = msg["id"]
        q: "queue.Queue[dict]" = queue.Queue()
        with self._lock:
            if self.closed:
                raise ConnectionClosed(self.close_code, self.close_reason)
            self._pending[rid] = q, accept
        try:
            try:
                self.transport.send(text)
            except (OSError, ValueError) as e:  # ValueError: its file is closed
                raise ConnectionClosed(self.close_code, str(e)) from e
            try:
                resp = q.get(timeout=timeout)
            except queue.Empty:
                raise TimeoutError(f"no response to {method} within {timeout} s") from None
            if resp is _CLOSED:
                raise ConnectionClosed(self.close_code, self.close_reason)
            return resp
        finally:
            with self._lock:
                self._pending.pop(rid, None)

    def call(self, method: str, params: dict | None = None, timeout: float = 10.0) -> Any:
        """The result of one request; raises RpcError for an error response."""
        return self._result(self.request(method, params, timeout))

    @staticmethod
    def _result(resp: dict) -> Any:
        if "error" in resp:
            raise RpcError(resp["error"])
        return resp["result"]

    # --- methods ---------------------------------------------------------------

    def hello(self, *, token: str | None = None, name: str = "x3drc-python", version: str = PROTOCOL,
              want: Iterable[str] | None = None) -> dict:
        """Open the session; the constructor does this. `want` limits what the role grants to these methods."""
        params: dict = {"protocol": {"min": OLDEST_PROTOCOL, "max": PROTOCOL},
                        "client": {"name": name, "version": version}}
        if token is not None:
            params["auth"] = {"token": token}
        if want is not None:
            params["want"] = list(want)
        return self.call("session.hello", params)

    def ping(self) -> dict:
        """The world's clock: {world, tick, time, ticking, lastTickAgeMs}."""
        return self.call("session.ping")

    def query(self, **params) -> dict:
        """One page of nodes, as {nodes, next}. Select with name, type, exported or exposed;
        pass limit for the page size and `next` as cursor for the page after."""
        return self.call("scene.query", params)

    def _pages(self, method: str, key: str, params: dict) -> list[dict]:
        out, cursor = [], None
        while True:
            page = self.call(method, {**params, **({"cursor": cursor} if cursor else {})})
            out += page[key]
            cursor = page["next"]
            if not cursor:
                return out

    def query_all(self, **params) -> list[dict]:
        """Every node that query() finds, from all pages."""
        return self._pages("scene.query", "nodes", params)

    def describe(self, at: str) -> dict:
        """A node's handle, path, type and fields, with what may be read and written."""
        return self.call("scene.describe", {"at": at})

    def read(self, fields: list[str]) -> dict:
        """The values of field addresses at one moment, in `fields`. Each entry has its own
        `value` or `error`."""
        _no_str(fields)
        return self.call("scene.read", {"fields": fields})

    def tree(self, at: str | None = None, depth: int = 2) -> list[dict]:
        """The rows of `depth` levels below the node `at`, or below the root nodes."""
        return self._pages("scene.tree", "rows", {"depth": depth, **({"at": at} if at else {})})

    def routes(self, at: str | None = None) -> list[dict]:
        """The scene's ROUTEs, or those that start or end at the node `at`."""
        return self._pages("scene.routes", "routes", {"at": at} if at else {})

    def export(self, at: str | None = None, encoding: str = "XML", *, check: bool = False) -> dict:
        """The scene as it is now, or the node `at`, as an X3D document in `text`.
        `omitted` lists what the text could not hold. With `check` the server also reads the
        text back: `loads` says whether that went well, and `problem` why not; `valid` says whether
        `x3d validate` accepts it, and `findings` what it reports."""
        return self.call("scene.export", {"encoding": encoding, **({"at": at} if at else {}),
                                          **({"check": True} if check else {})}, timeout=30.0)

    def render(self, view: dict | None = None, *, width: int | None = None,
               height: int | None = None) -> dict:
        """A picture of the scene as of the last tick: `png` holds the file's bytes, `coverage` the
        share of the pixels that differ from the background, and `empty` says why there are none.
        `view` has one of `viewpoint` (DEF, description, number or $handle), `frame` (a node
        address) and `from` with `to` (points); without it the picture shows the current view."""
        given = {"view": view, "width": width, "height": height}
        out = self.call("view.render", {k: v for k, v in given.items() if v is not None}, timeout=60.0)
        return {**out, "png": base64.b64decode(out["png"])}

    def click(self, at: str | None = None, *, x: float | None = None, y: float | None = None,
              to: list[float] | None = None, view: dict | None = None, width: int | None = None,
              height: int | None = None) -> Submission:
        """Press and release the node `at` where the view shows it, or the position `x`, `y` of the
        picture that render() makes of the same view and size: 0, 0 is its top left corner and 1, 1
        its bottom right. `to`, a position [x, y], drags before the release. The final status has
        `click`: what the press met."""
        given = {"at": at, "x": x, "y": y, "to": to, "view": view, "width": width, "height": height}
        return self._submit("pointer.click", {k: v for k, v in given.items() if v is not None})

    def submit(self, ops: list[dict]) -> Submission:
        """Send writes that enter one tick together, such as
        {"op": "set", "at": "Lamp#intensity", "value": 0.4}. When one is refused, none is
        applied. The outcome comes later: see Submission.wait()."""
        return self._submit("update.submit", {"ops": ops})

    def _submit(self, method: str, params: dict) -> Submission:
        def accept(result: dict) -> Submission:
            sub = Submission(self, result["submission"])
            with self._lock:
                self._submissions[sub.id] = sub
            return sub
        sub = self._result(self._request(method, params, 10.0, accept))
        if self.closed:
            sub._wake.set()
        return sub

    def edit(self, edits: list[dict], ops: Iterable[dict] = ()) -> Submission:
        """Edits of the structure and ops as one change of the scene. The
        final status has `edits`, one result for each."""
        return self._submit("update.structure", {"edits": edits, "ops": list(ops)})

    def _edit(self, edit: str, **members) -> dict:
        given = {k.rstrip("_"): v for k, v in members.items() if v is not None}
        status = self.edit([{"edit": edit, **given}]).wait()
        if status["state"] != "processed":
            raise RpcError(status["error"])
        return status["edits"][0]

    def insert(self, text: str | None = None, *, node: str | None = None, into: str | None = None,
               field: str | None = None, before: str | None = None) -> dict:
        """Add new nodes from X3D text, or put `node` in one more place."""
        return self._edit("insert", text=text, node=node, into=into, field=field, before=before)

    def move(self, node: str, *, into: str | None = None, field: str | None = None,
             before: str | None = None, from_: dict | None = None) -> dict:
        """Move a node, which keeps its handle, values and ROUTEs."""
        return self._edit("move", node=node, into=into, field=field, before=before, from_=from_)

    def remove(self, node: str, *, from_: dict | None = None, all: bool = False) -> dict:
        """Take a node from its place, from one of several, or from all."""
        return self._edit("remove", node=node, from_=from_, all=all or None)

    def add_route(self, from_: str, to: str) -> dict:
        """Add a ROUTE between two field addresses."""
        return self._edit("addRoute", from_=from_, to=to)

    def remove_route(self, from_: str, to: str) -> dict:
        """Take out a ROUTE between two field addresses."""
        return self._edit("removeRoute", from_=from_, to=to)

    def subscribe(self, select: list[str], *, policy: str = "latest", initial: bool = False,
                  max_changes: int = 10000) -> Subscription:
        """Watch field addresses. `policy` "latest" gives a field's value at the end of each
        tick it changed in, "every" each value in order. `initial` asks for the values now."""
        _no_str(select)
        return self._subscribe({"select": [{"at": a} for a in select], "policy": policy, "initial": initial},
                               max_changes)

    def watch_structure(self, *, max_changes: int = 10000) -> Subscription:
        """Changes of the scene's structure. Subscribe first and read the tree after, so that
        no change falls between."""
        return self._subscribe({"structure": True}, max_changes)

    def _subscribe(self, params: dict, max_changes: int) -> Subscription:
        def accept(result: dict) -> Subscription:
            s = Subscription(self, result, max_changes)
            with self._lock:
                self._subs[s.id] = s
            return s
        return self._result(self._request("events.subscribe", params, 10.0, accept))

    def unsubscribe(self, sub: Subscription | str) -> None:
        """End a subscription, given as the object or its id."""
        sid = sub if isinstance(sub, str) else sub.id
        self.call("events.unsubscribe", {"subscription": sid})
        with self._lock:
            self._subs.pop(sid, None)

    def close(self) -> None:
        """End the session and the connection, and a server that stdio() started."""
        if not self.closed:
            try:
                self.call("session.close", timeout=2.0)
            except Exception:
                pass
        self._shut()

    def _shut(self) -> None:
        self._closing = True
        self.transport.close()
        if threading.current_thread() is not self._reader:
            self._reader.join(timeout=2.0)

    def writer(self) -> "Writer":
        """A Writer, for values that change faster than ticks."""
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
        """Queue a set. Raises ConnectionClosed once the connection has dropped."""
        with self._lock:
            if self.client.closed:
                raise ConnectionClosed(self.client.close_code, self.client.close_reason)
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
        """Wait until every write has its outcome. Raises TimeoutError, or ConnectionClosed
        when the connection dropped first."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            with self._lock:
                if self.inflight is None and not self.pending:
                    return
                if self.client.closed:
                    raise ConnectionClosed(self.client.close_code, "writes not confirmed")
            time.sleep(0.005)
        raise TimeoutError("writes still in flight")

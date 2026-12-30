---
title: X3DRC server
summary: "The X3DRC server adapter: the component a host ticks, its WebSocket and stdio transports, and the tools built on it."
tags: [subsystem, x3drc, protocol, control, websocket, mcp]
updated: 2026-12-30
related:
  - ../x3drc.md
  - ../../how-to/x3drc-embed-the-server.md
  - ../x3drc-serve.md
  - ../x3drc-python.md
  - ../../explanation/x3drc.md
  - ../../explanation/decisions/0094-x3drc-control-protocol.md
  - execution-context.md
  - event-cascade.md
---

# X3DRC server

## Purpose

`adapters/x3drc` serves the [X3DRC 0.2 wire protocol](../x3drc.md) for a scene a host runs.
The server is a component the host owns and ticks on its owner thread: it reads, describes
and watches fields between ticks, and carries at most one queued submission into each tick
through retained ingress. Transports run their own IO threads and reach the server only
through `Channel` queues. The adapter is outside the runtime library: it builds only with
`X3D_CPP_BUILD_X3DRC` (on in the `dev`, `ci`, `san` and `install` presets). It runs on
Linux, macOS and Windows.

[C hosts](../c-api/sessions.md#x3drc) can attach a loopback listener to a
running session. Both C tick calls then go through this server.

## Key files

| File / directory | Role |
|---|---|
| `adapters/x3drc/include/x3drc/server.hpp` | `Server`, `Channel`, `Policy`, `Limits`, `ServerOptions` |
| `adapters/x3drc/include/x3drc/transport.hpp` | `WebSocketListener`, `StdioTransport` |
| `adapters/x3drc/src/server.cpp` | Sessions, method dispatch, admission, queue, preflight, frames, faults |
| `adapters/x3drc/src/structure.cpp` | Edits of the structure: new nodes from text, the dry run and the change itself, the count of what clients added |
| `adapters/x3drc/src/rights.cpp` | The denylist, what an editor's text may hold, the policy's `urls`, the walk along ROUTEs |
| `adapters/x3drc/src/codec.cpp` | Strict JSON value codec over `FieldValue` |
| `adapters/x3drc/src/address.cpp` | Address grammar: `$handle` and `#field` around a [node path text](execution-context.md#node-identity-and-paths) |
| `adapters/x3drc/src/policy.cpp` | Policy file parsing |
| `adapters/x3drc/src/websocket.cpp`, `socket.hpp` | RFC 6455 listener: handshake checks, framing, console page; the calls it makes to POSIX sockets or Winsock |
| `adapters/x3drc/src/stdio.cpp` | Line-framed transport over two file descriptors |
| `adapters/x3drc/include/x3drc/script_host.hpp`, `adapters/x3drc/src/script_host.cpp` | `ProxyScriptEngine` and the `ScriptHostLink` seam: Script programs in another process or Worker ([External Script hosts](../../explanation/external-script-hosts.md)); built as `x3drc_script_host`, which the C ABI links for `x3d_script_host` |
| `adapters/x3drc/src/script_host_process.cpp`, `script_host_process_windows.cpp` | `makeProcessLink` (a child process over a socket pair, or two pipes on Windows) and `javaHostCommand` |
| `adapters/x3drc/ecmascript/` | `ecmascript_host.js`, the ECMAScript binding on the script-host wire, and `node_host.js`, a Node shell for parity tests |
| `adapters/x3drc/java/` | Java Script host, built into `x3drc-script-host.jar` ([Run Java Scripts](../../how-to/run-java-scripts.md)) |
| `adapters/x3drc/tools/x3drc_serve.cpp` | `x3drc-serve`: load, tick at a fixed rate, serve |
| `adapters/x3drc/python/x3drc/` | Python client (`client.py`) and MCP adapter (`mcp.py`, with `_watch.py` for what it tells of changes), stdlib only |
| `adapters/x3drc/console/index.html` | Browser console that `x3drc-serve --console` serves |
| `docs/wiki/reference/x3drc-registry.yaml` | Methods and notifications with JSON Schema |
| `cmake/x3d/x3drc.cmake` | Targets `x3drc`, `x3drc_serve`, `x3drc_java_host` (the jar, with a JDK 17+), tests |

## Interfaces and seams

### Exposed interface

```cpp
namespace x3d::x3drc {
class Server {
public:
  Server(runtime::RuntimeSession &session, ServerOptions options);
  std::shared_ptr<Channel> open(ChannelInfo info); // any thread; null once maxSessions are logged in
  void refusedLogin(const std::string &peer);      // any thread: for the audit log
  void service();                                  // owner thread: handle messages
  void tick(double now, runtime::X3DExecutionContext::TickTimings *timings = nullptr);
  void waitForWork(std::chrono::steady_clock::time_point deadline);
  bool faulted() const;
  const std::string &faultReason() const; // submission, tick and exception
  std::size_t sessionCount() const;
};
class WebSocketListener { public: WebSocketListener(Server &, Policy, WebSocketOptions); std::uint16_t port() const; };
class StdioTransport { public: StdioTransport(Server &, Role, int in = 0, int out = 1, std::size_t maxMessageBytes = 1u << 20); bool finished() const; };
}
```

A host loop: `server.waitForWork(nextTick)`, then `server.tick(now)` at each tick time.
`tick` calls `service()`, pops the next submission, preflights it, and runs
`RuntimeSession::tick(now, timings, ingress, &outcomes)`. Frames and statuses go out after
the tick settles. A cancellation at runtime entry cancels the selected
submission and propagates to the host without faulting the server.
A host exception in a tick with no submission is rethrown to the host.

### Seam points

| Seam | Use |
|---|---|
| `Channel` | A transport calls `receive`, `closedByPeer`, `popOutgoing`, `closeRequested` and `setWake`. Tests use a loopback channel (`adapters/x3drc/tests/harness.hpp`). |
| `ChannelInfo::preauthorized` | A transport that authenticated the peer (stdio's launch role, a WebSocket bearer token) skips the hello token. |
| `ServerOptions::audit` | One line per hello, refused login (including a refused bearer token, which the listener reports through `refusedLogin`), admitted submission and outcome. Client names are cut to 128 bytes. |
| `ServerOptions::picture` | Draws one picture of the session for `view.render`; without it the server refuses the method. `x3drc-serve` gives one that uses `x3d_picture` (`examples/cpu_raster/cpuraster/Picture.hpp`), so the server itself has no renderer. |
| Runtime primitives | `X3DExecutionContext::observe` (field events, including Script outputOnly fields), `addNodeDetachListener`, `nodeById`/`idOf`, retained ingress with `RetainedOutcome`, `findByPath`/`pathOf`, `effectiveFields`, `FieldInfo::enumTokens`. |

### Behaviour notes

| Area | Behaviour |
|---|---|
| Threads | One owner thread runs the server and the runtime. Each transport has its own IO thread; `Channel` members are mutex-guarded. |
| Policy | `Server`'s constructor checks each expose rule against the loaded scene and throws `std::invalid_argument` for an unknown node type, an `at` the scene does not hold (outside an Inline context) or a field name the selected nodes do not have. |
| Field tables | The generated tables without the XML encoding attributes (`DEF`, `USE`, `class`, `id`, `style`, `IS`), then the author fields. |
| Text | `quote()` writes only well-formed UTF-8 (a byte that starts no valid sequence becomes U+FFFD); string values must be well-formed UTF-8 (`validUtf8`), so a lone surrogate escape fails as `invalid_value`. |
| Service | Each `service()` handles one message per session, then goes round again until `Limits::serviceBudget` (4 ms) has passed. The rest stays queued and `waitForWork` returns at once, so neither the tick nor another session waits for a flood. A WebSocket peer that left loses its unhandled messages; piped input is answered to its end. |
| Large values | `encodeValueWithin` stops at the room left in the reply or frame. One read, and one tick's frames for all sessions, encode a field once. After values that did not fit have cost four times the reply or frame, only values up to 4 KiB are tried. |
| Session slots | A connection that has not said hello, and brought no bearer token, gives its slot to a newer one when `maxSessions` are open (oldest first, close code 4001). |
| Structure | `scene.tree`, `scene.routes` and `scene.describe` read `RuntimeSession::authored()`, and `scene.export` writes with `writeScene`, then loads and validates the text when asked to `check`. The ROUTE list is kept until the scene's topology revision or the ROUTE table changes. A structure subscription holds the two revisions it last announced and nothing per change, so a slow peer costs no memory and loses nothing. |
| Edits | An `update.structure` is a submission with an `EditPlan`. Its text is parsed, checked and made part of the session on receipt, outside the scene. The tick runs `RuntimeSession::editScene` as the first thing before `tick`, then the ops as retained ingress and `send` as posted events, so the new nodes take part in that tick. A session keeps the last 32 nodes it removed. |
| Clicks | A `pointer.click` is a submission with a `ClickPlan`. The tick it reaches aims with `aimAtNode` or `aimAtPoint` ([Views and presses](../runtime-session.md)) and presses, with a pointer of its own through `X3DExecutionContext::borrowPointer`, so the host can go on setting its pointer; each later tick moves on along the drag or releases. The queue waits meanwhile. The host has its pointer back after the release, and also when the client leaves, the host cancels the tick, the world faults or the server is destroyed. After a click that was cut short, the next one waits until a tick has let the button go. It needs `InteractionOptions::pointingSensors` in the session. |
| Handles | One counter numbers the handles of all sessions, so none is issued twice. A session's handle table drops the handles of deleted nodes each time it doubles past 1,024. A dropped handle still answers `stale_handle`. |
| Admission | Runs on receipt in `service()`: composes ops per field into candidates and checks everything a whole write decides. |
| Preflight | Runs at the submission's tick before any write: node identity, the editor's rights, live index bounds, specification ranges (`validateRanges`) of the final candidate. |
| Faults | A failure after writes started marks the world faulted: queued submissions are cancelled, selections end with `events.lost {reason: "faulted"}`, and later writes and subscriptions get `faulted`. |
| Back-pressure | Frames are the only lossy messages. A frame is built within the soft cap (past it, `every` changes drop and `latest` values become `resource_limit` errors), so a frame that waits always goes out once the queue drains. Over the soft cap, `latest` selections coalesce and `every` frames drop with `events.overflow`, and no frame is built for that peer until it has made room; a non-lossy message over the hard cap closes with 4008. Inbound, each channel holds at most `maxInboundBytes` of received, unserviced messages; over it the connection closes with 4008. |
| WebSocket | Loopback unless `allowRemote`. See [WebSocket connections](#websocket-connections). |
| Tokens | `Policy::roleOf` compares a hello or bearer token against every policy token in full, in time independent of where a guess differs. Policy file errors name a token by position (`tokens[0]`), never by its text. |
| stdio | A line over `maxMessageBytes` is answered with `resource_limit`, not read whole. The writer waits for POLLOUT (or shutdown) before each write of at most `PIPE_BUF` bytes, so a blocking stdout whose reader stopped never holds shutdown. On Windows, where pipes cannot be waited for, shutdown cancels the blocked calls. |
| Script host processes | The program is a path or a name on `PATH`, never one from the current directory, and inherits only its stdin, stdout and stderr. Windows refuses a batch file, and a write that outlasts its deadline there ends the host, because the system does not say how much of it was read. |
| Script hosts | A Script's writes to its own fields are stored before they are posted, so reads of its outputOnly fields see the last value. A Script names only node handles it was given; `sai.loadClass` fetches as `AssetKind::Script` and never climbs above the Script url's directories. |

### WebSocket connections

| Part | Rule |
|---|---|
| Upgrade | Checks Host (any letter case), path, upgrade headers, Origin (only when the header is present), subprotocol and bearer token, in that order |
| Text | A message that is not UTF-8 closes with 1007 |
| `WebSocketOptions::maxPendingHandshakes` (16) | Bounds connections still in the upgrade. Twice that bounds closing ones, the oldest giving way |
| `maxMessageFragments` (1024) | Bounds the frames of one message |
| `--console` | Serves the console at `/` with a restrictive CSP and allows its own origin |
| `accept()` out of descriptors or memory | The listener leaves new connections in the backlog for 100 ms at a time |
| TCP keepalive | Drops a peer that vanished after about two minutes. Behind a TLS proxy it covers only the hop to the proxy |
| Wake-up | Channels wake the IO thread through a shared pipe (Windows: a UDP socket connected to itself), so a server that outlives its listener stays safe |
| Windows ports | Claimed with `SO_EXCLUSIVEADDRUSE`, since `SO_REUSEADDR` there would let another program take the port and collect tokens |

A connection closes after a refused upgrade, a protocol error or a session the server ended:

1. The server sends what is left, ends only its own side and reads until the peer closes, so a peer that
   is still sending receives the close code instead of a reset. At most `maxPendingHandshakes`
   connections wait like this.
2. After `WebSocketOptions::closeTimeout` (5 s) the connection is dropped, drained or not, so a peer that
   stops reading cannot keep sockets and queued bytes past its session.

Destroying the listener makes one nonblocking write of what each peer already has queued, such as a fault
notice, before closing it with code 4010.

## How it is tested

| Test | Covers |
|---|---|
| `ctest --preset ci -R x3drc_server_test` | The codec and the server, over loopback channels and real sockets. The areas are listed below |
| `ctest --preset ci -R x3drc_acceptance` | `adapters/x3drc/tests/acceptance/` (Python `unittest`): `x3drc-serve` over real WebSocket (including hostile frame lengths, fragment floods, and idle connections past the upgrade and session caps) and stdio, the Python client (handshake checks, timeouts, disconnects), the MCP adapter (malformed arguments, both protocol generations, pictures, clicks, watching a change, saving, a wrong setup and a dropped connection) and the console page |
| `uv run pytest tests/test_x3drc_registry.py` | The registry, the wire reference and the server dispatch name the same methods and notifications |
| `x3d_extract_tests` (`control_primitives_test.cpp`) | The runtime primitives the server uses |

`x3drc_server_test` covers:

- sessions: handshake, addressing, admission, security, describe, connections that never log in,
  detach, liveness and faults;
- values: FIFO, composition and filtered outcomes, preflight after deletion, reads, events, capture cost
  and field growth by append;
- load: queue caps, back-pressure (including a frame larger than the soft cap), 4008 (outgoing and
  inbound) and turn-taking under a flood;
- structure: a client's tree that follows `events.structure` against the whole tree after random edits,
  a slow client included, and edits with their refusals, rights, limits and undo;
- pictures and clicks (`view_test.cpp`): who may, views, what covers a node, drags, a client that leaves
  with the button down;
- stdio shutdown against a stalled reader, a server that outlives its WebSocket listener, and a
  non-reading peer dropped after `closeTimeout`.

## Related specs and ADRs

- [ADR-0094: External control through the X3DRC wire protocol](../../explanation/decisions/0094-x3drc-control-protocol.md)
- [X3DRC 0.2 wire protocol](../x3drc.md)
- [x3drc-serve](../x3drc-serve.md)
- [X3DRC Python client and MCP adapter](../x3drc-python.md)
- [Embed the X3DRC server](../../how-to/x3drc-embed-the-server.md)
- [Why X3DRC](../../explanation/x3drc.md)
- [Execution context](execution-context.md)
- [Event cascade](event-cascade.md)

---
title: X3DRC Python client and MCP adapter
summary: API reference for the x3drc Python package — Client, Submission, Subscription, Writer, the transports and errors — and the x3drc.mcp tools.
tags: [reference, x3drc, python, mcp, client]
updated: 2026-12-30
related:
  - x3drc.md
  - ../how-to/x3drc-python-client.md
  - ../how-to/x3drc-edit-a-scene.md
  - ../how-to/x3drc-mcp-agent.md
---

# X3DRC Python client and MCP adapter

Package `x3drc` in `adapters/x3drc/python` (version 0.2.0, Python 3.10+, no dependencies).
Modules: `x3drc.client` and `x3drc.mcp`. [Install it](../how-to/get-the-tools.md#install-the-python-packages) from the
download page or with `pip install adapters/x3drc/python`; both add the `x3drc-mcp` command. Task guides:
[Drive a scene from Python](../how-to/x3drc-python-client.md),
[Edit and save a running scene](../how-to/x3drc-edit-a-scene.md) and
[Connect an MCP agent](../how-to/x3drc-mcp-agent.md).

## `Client`

```python
Client(transport, *, token=None, name="x3drc-python", version="0.2", want=None, hello=True,
       max_notifications=10000)
Client.websocket(url, *, token=None, bearer=None, origin=None, fragment_size=None, **kw)
Client.stdio(argv, *, stderr=None, **kw)
```

The constructor starts a reader thread and, unless `hello=False`, sends `session.hello`; the
result is `client.session`; a refused hello closes the transport. `bearer` sends an `Authorization: Bearer` header instead of a
hello token; `origin` sends an `Origin` header. A `Client` is a context manager that closes
on exit.

| Method | Wire call | Returns |
|---|---|---|
| `hello(*, token, name, version, want)` | `session.hello` | The hello result |
| `ping()` | `session.ping` | `{world, tick, time, ticking, lastTickAgeMs}` |
| `query(**params)` | `scene.query` | One page: `{nodes, next}`. Select with `name`, `type`, `exported` or `exposed`; `limit` sets the page size and `cursor` takes `next` |
| `query_all(**params)` | `scene.query`, every page | A list of nodes |
| `describe(at)` | `scene.describe` | `{h, path, type, fields}`, and for editors where the node stands and the box of each place |
| `tree(at=None, depth=2)` | `scene.tree`, every page | The rows below `at` or below the root nodes, as a list |
| `routes(at=None)` | `scene.routes`, every page | The ROUTEs of the scene or at one node, as a list |
| `export(at=None, encoding="XML", *, check=False)` | `scene.export` | `{world, tick, time, text, omitted?}`; with `check`, also `loads`, `valid`, `problem?` and `findings?` |
| `render(view=None, *, width=None, height=None)` | `view.render` | The [result](x3drc.md#pictures-and-clicks) with `png` as `bytes` |
| `click(at=None, *, x=None, y=None, to=None, view=None, width=None, height=None)` | `pointer.click` | A `Submission`, whose final status has `click` |
| `read(fields)` | `scene.read` | `{world, tick, time, fields}` |
| `submit(ops)` | `update.submit` | A `Submission` |
| `edit(edits, ops=())` | `update.structure` | A `Submission`, whose final status has [`edits`](x3drc.md#editing-the-structure) |
| `subscribe(select, *, policy="latest", initial=False, max_changes=10000)` | `events.subscribe` | A `Subscription` |
| `watch_structure(*, max_changes=10000)` | `events.subscribe` with `structure` | A `Subscription` whose changes are [`events.structure`](x3drc.md#structure) params |
| `unsubscribe(sub)` | `events.unsubscribe` | `None` |
| `close()` | `session.close`, then closes the transport | `None` |
| `writer()` | | A `Writer` |
| `call(method, params=None, timeout=10.0)` | any | The result; raises `RpcError`, `TimeoutError` with no response in time, or `ConnectionClosed` when the connection drops first |
| `request(method, params=None, timeout=10.0)` | any | The whole response message; raises `TimeoutError` with no response in time |
| `send_raw(text)` | | Sends text as is |

| Attribute | Content |
|---|---|
| `session` | The hello result (`role`, `granted`, `x3d`, `clock`, `limits`, …) |
| `notifications` | `queue.Queue` of every notification, and of error responses with `"id": null`; past `max_notifications` the oldest is dropped |
| `closed`, `close_code`, `close_reason` | Whether the transport closed, its WebSocket close code, and why |

Each of these makes one edit, waits for its outcome and returns the edit's result. They raise
`RpcError` when the edit is refused, also when that happens at its tick.

| Method | Returns |
|---|---|
| `insert(text=None, *, node=None, into=None, field=None, before=None)` | For `text`, `{nodes: [{h, type}], into?, field?, names?, local?}`; for `node`, `{into?, field?}` |
| `move(node, *, into=None, field=None, before=None, from_=None)` | `{into?, field?}` |
| `remove(node, *, from_=None, all=False)` | `{removed?: {h, type}}` |
| `add_route(from_, to)`, `remove_route(from_, to)` | `{}` |

## `Submission`

| Member | Content |
|---|---|
| `id` | The submission id (`u-…`) |
| `state` | `accepted`, `submitted`, `processed`, `failed` or `cancelled` |
| `statuses` | Every `update.status` received, in order |
| `done`, `final` | Whether a terminal status arrived, and that status |
| `wait(timeout=10.0)` | The terminal status; raises `TimeoutError`, or `ConnectionClosed` as soon as the connection drops first (the outcome is unknown) |
| `on_done(fn)` | Calls `fn(submission)` once: at the terminal status, on the reader thread, or at once if already done. An exception from it is logged to the `x3drc` logger. A request made on the reader thread raises `RuntimeError`, since its answer could not arrive |

## `Subscription`

| Member | Content |
|---|---|
| `id`, `tick` | The subscription id (`o-…`) and the tick it started at |
| `initial` | `[{at, h, value or error}]` when subscribed with `initial=True` |
| `next(timeout=5.0)` | The next change `{sub, h, field, value, tick, time}`; raises `queue.Empty` on timeout, or `ConnectionClosed` once the connection dropped and every queued change is read |
| `changes` | The queued changes, a `collections.deque` |
| `drain()` | Every queued change |
| `dropped` | Changes dropped, oldest first, because more than `max_changes` waited unread |
| `overflows`, `lost` | `events.overflow` and `events.lost` params for this subscription |
| `close()` | Unsubscribes |

## `Writer`

`client.writer()` keeps at most one submission in flight. `write(at, value)` queues a `set`;
writes to the same address before the next submission merge, the last value winning.

| Member | Content |
|---|---|
| `write(at, value)` | Queue a set, submitting at once if nothing is in flight; raises `ConnectionClosed` after a drop |
| `wait_idle(timeout=10.0)` | Block until nothing is pending or in flight; raises `TimeoutError`, or `ConnectionClosed` when the connection drops first |
| `results` | Terminal status of each submission |
| `errors` | `RpcError`s from submissions refused at admission, and `TimeoutError` or `ConnectionClosed` when `update.submit` got no answer; that batch returns to the pending writes (newer values win) and goes with the next `write` |

## Transports and errors

| Name | Content |
|---|---|
| `WebSocketTransport(url, *, bearer, origin, fragment_size, ssl_context)` | RFC 6455 client, subprotocol `x3drc.0`, text messages, masking and fragmentation. `ws://` or `wss://` (through a TLS-terminating proxy; `ssl_context` defaults to the system trust store). Checks `Sec-WebSocket-Accept` and the chosen subprotocol; brackets an IPv6 literal in `Host` |
| `StdioTransport(argv, *, stderr)` | Starts `argv` and exchanges one message per line |
| `RpcError` | `code`, `message`, `data`, and `kind` (from `data.kind`) |
| `ConnectionClosed` | `code` (WebSocket close code when known) and `reason`: what the server said when it refused the upgrade or closed, or how the child process ended |
| `PROTOCOL`, `OLDEST_PROTOCOL`, `SUBPROTOCOL` | `"0.2"`, `"0.1"`, `"x3drc.0"` |

The client never retries a request or a submission; only `Writer` re-sends a batch that got no answer, with its next write.

## MCP adapter

```text
x3drc-mcp (--connect URL [--token TOKEN] | --serve SCENE [--policy FILE] [--role ROLE])
          [--server-binary PATH] [--write-dir DIR]
```

An MCP server on stdin and stdout, one message per line.

| Client | Protocol versions | Methods |
|---|---|---|
| Opens with an `initialize` handshake | `2025-11-25`, `2025-06-18` | `initialize`, `ping`, `tools/list`, `tools/call` |
| Names its version in each request's `_meta` | `2026-07-28` | `server/discover`, `tools/list`, `tools/call` |

A handshake that asks for another version is answered with `2025-11-25`; a request whose
`_meta` names another version gets error `-32022` with the supported ones. The `instructions`
of `initialize` and `server/discover` tell the agent its role, how to find and address fields,
whether the policy exposes nothing to it, and whether it may edit, look and click. The tools that
change something, `x3d_write`, `x3d_edit`, `x3d_click` and `x3d_save`, are not annotated
`readOnlyHint`; `x3d_edit` and `x3d_save` are annotated `destructiveHint`.

| Option | Default | Effect |
|---|---|---|
| `--connect URL` | | Connect to a running server over WebSocket |
| `--token TOKEN` | | Hello token for `--connect` |
| `--serve SCENE` | | Start `x3drc-serve SCENE --stdio` as a child, with `--stdio-role ROLE` when `--role` is given |
| `--policy FILE` | | Passed to the child under `--serve` |
| `--role ROLE` | The policy's `stdio` role, else `operator` | Stdio role under `--serve` |
| `--server-binary PATH` | `$X3DRC_SERVE`, else `x3drc-serve` on `PATH` | The server binary for `--serve` |
| `--write-dir DIR` | None: `x3d_save` is refused | The folder below which `x3d_save` may write |

It exits 0 when stdin closes and 1 on a command line that does not parse: an unknown option, a missing
value, or neither `--connect` nor `--serve`. Nothing else ends it. An option that does not go with the
others, or a role that does not exist, is a [failure](#failures) that the agent hears of.

| Tool | Arguments | Wire calls | Result |
|---|---|---|---|
| `x3d_query` | `name`, `type`, `exported`, `exposed`, `cursor`, `limit` | `scene.query` | One page |
| `x3d_describe` | `at` | `scene.describe` | The description |
| `x3d_tree` | `at`, `depth`, `cursor`, `limit` | `scene.tree` | One page |
| `x3d_routes` | `at`, `cursor`, `limit` | `scene.routes` | One page |
| `x3d_export` | `at`, `encoding` | `scene.export` | `{world, tick, time, text, omitted?}` |
| `x3d_save` | `file` (`.x3d`, `.x3dv`, `.x3dj` or `.json`), `at`, `overwrite` | `scene.export` with `check` | `{file, bytes, loads, valid, problem?, findings?, omitted?, …}` |
| `x3d_read` | `fields` | `scene.read` | The read result |
| `x3d_render` | `view`, `width`, `height` | `view.render` | An image, and the rest of the result as text |
| `x3d_click` | `at`, or `x` and `y`; `to`, `view`, `width`, `height`, `watch`, `seconds` | `pointer.click`, then waits up to 30 s | The terminal status, with `effects` and `watched` |
| `x3d_write` | `ops`, `watch`, `seconds` | `update.submit`, then waits up to 30 s | The terminal status, with `watched` |
| `x3d_edit` | `edits`, `ops`, `watch`, `seconds` | `update.structure`, then waits up to 30 s | The terminal status, with `watched` |
| `x3d_watch` | `fields`, `seconds`, `policy`, `detail` | `events.subscribe` with `initial`, then `events.unsubscribe` | `{seconds, fields}`; with `detail: "changes"`, `{initial, changes, lost, overflow}` |
| `x3d_status` | | `session.ping` | The clock |

`seconds` is 0 to 30, default 1. In `x3d_write`, `x3d_edit` and `x3d_click`, `watch` names fields to
watch from before the change until `seconds` after it. In `x3d_edit` that may be a new node, by its
DEF (`Ball#translation`) or by the name the edit gives it (`$box#translation`). A DEF that the scene has before the
edit means the node that has it then.

| Member | Content |
|---|---|
| `watched[i]`, `fields[i]`, `effects[i]` | `at`, `changes` (how many), and `values` when they are at most 8, else `first`, `last`, `min`, `max` and `perSecond`. `watched` and `fields` also have `before`. A long list or text is cut to `{length, start}` |
| `effects` | What the click set off: changes of fields that ROUTEs start from, at the sensors that took the press and the nodes their ROUTEs lead on to. For editors and admins. At most 24 fields; `note` says when there are more |

### Failures

A tool result is JSON text, after the image in `x3d_render`. An error result has `isError: true` with
`{"error": {code, kind, message, data}}`. No request ends the adapter.

| Failure | Answer |
|---|---|
| An X3DRC error | Its own `code` and `kind`; the message names the tools, not the wire methods |
| No world: a wrong option, a scene or policy that does not load, a server that does not answer | The adapter starts all the same. `instructions` and each tool give the reason, kind `unavailable`, and each call tries again |
| A dropped connection | The next call opens it again, or starts the served scene anew, and a second text in the result says so. A call that names a handle is not run then: kind `reconnected` |
| A timeout, or a write or edit without an outcome in 30 s | Kind `unavailable`. The change stays queued |
| Arguments that do not match the tool's `inputSchema`: a wrong type, a missing or unknown member, `seconds` outside 0 to 30, an `op` outside the enum | Kind `invalid_arguments` before any X3DRC request, so the agent can read the message and correct the call |
| Arguments that only the server can check, such as a member that an edit does not take | Kind `invalid_arguments` with `code` -32602 |
| A file outside `--write-dir`, one that is there without `overwrite`, one that cannot be written, or a text that would not load in place of a file that is there | Kind `invalid_arguments` |
| `watch` names a field that a new node does not have, or the connection drops while watching | No error: the change is made, and its status tells the problem in `watched` or `note` |
| Any other failure inside a tool | Kind `internal` |
| An unknown tool | JSON-RPC error `-32602` |
| A line that is not UTF-8 or not JSON | JSON-RPC error `-32700` |

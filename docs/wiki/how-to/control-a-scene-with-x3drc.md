---
title: Control a scene with X3DRC
summary: Serve a scene over X3DRC, write a policy, and read, write and watch its fields from the browser console, Python, an MCP agent or your own host.
tags: [how-to, x3drc, control, mcp, websocket]
updated: 2026-12-04
related:
  - ../reference/x3drc.md
  - ../reference/subsystems/x3drc-server.md
  - build-and-install.md
---

# Control a scene with X3DRC

The wire contract is the [X3DRC 0.1 reference](../reference/x3drc.md); the server internals
are in [X3DRC server](../reference/subsystems/x3drc-server.md).

## Build the server

The `dev` and `ci` presets build it. With another configuration, turn it on:

```sh
cmake -B build -DX3D_CPP_BUILD_X3DRC=ON
cmake --build build --target x3drc_serve     # produces build/x3drc-serve
```

## Write a policy

Tokens give roles; `expose` decides what observers and operators see and write.

```json
{
  "tokens": {"op-secret": "operator", "view-secret": "observer"},
  "expose": [
    {"at": "Lamp", "fields": ["intensity", "on"], "ranges": {"intensity": [0, 1]}},
    {"type": "Transform", "fields": ["translation"]}
  ]
}
```

Editors and admins see the whole graph; the denylist (`url`, Script and shader fields, DIS
network endpoints) needs admin. The full rules are in
[Roles and policy](../reference/x3drc.md#roles-and-policy).

## Serve the scene

```sh
build/x3drc-serve scene.x3d --policy policy.json --listen 127.0.0.1:8765 \
  --console adapters/x3drc/console/index.html --audit -
```

| Option | Effect |
|---|---|
| `--listen HOST:PORT` | WebSocket at `ws://HOST:PORT/x3drc`; port 0 picks one and prints it |
| `--allow-remote` | Bind a non-loopback host; put a TLS-terminating proxy in front |
| `--stdio`, `--stdio-role ROLE` | One session on stdin and stdout with a fixed role |
| `--rate HZ`, `--paused` | Tick rate; start paused (`kill -USR1` toggles) |
| `--console FILE` | Serve the browser console at `http://HOST:PORT/` |
| `--audit FILE` or `-` | Hellos, submissions and outcomes, one line each |
| `--limit NAME=VALUE` | Override a [limit](../reference/x3drc.md#limits) |
| `--java`, `--java-classpath CP` | Run Java Scripts in a JVM ([Run Java Scripts](run-java-scripts.md)) |

## Use the browser console

Open `http://127.0.0.1:8765/`, enter a token and connect. Query nodes, select one to see its
fields (they update live while it is selected), and double-click a writable value to submit
a new one. A
browser on another origin needs that origin in the policy's `origins`.

## Use the Python client

The client is standard-library Python in `adapters/x3drc/python`
(`pip install adapters/x3drc/python`, or put it on `PYTHONPATH`).

```python
from x3drc.client import Client

with Client.websocket("ws://127.0.0.1:8765/x3drc", token="op-secret") as c:
    print(c.describe("Lamp")["fields"])
    status = c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.4}]).wait()
    print(status["state"], status.get("ops"))          # processed ['applied']
    sub = c.subscribe(["Lamp#intensity"], initial=True)
    print(sub.next(timeout=5))                         # the next events.frame
```

`Client.stdio(["build/x3drc-serve", "scene.x3d", "--stdio"])` runs the server as a child
process instead. `c.writer().write(at, value)` coalesces rapid writes (a slider) so at most
one submission is in flight. The client never retries a submission: if the connection drops
before a terminal status, the outcome is unknown.

## Connect an MCP agent

`x3drc.mcp` is an MCP stdio server with the tools `x3d_query`, `x3d_describe`, `x3d_read`,
`x3d_write`, `x3d_watch` and `x3d_status`. Point the agent's MCP configuration at one of:

```sh
python -m x3drc.mcp --connect ws://127.0.0.1:8765/x3drc --token op-secret
python -m x3drc.mcp --serve scene.x3d --policy policy.json --role operator
```

`--serve` starts `x3drc-serve` over stdio itself; it finds the binary through `X3DRC_SERVE`
or `PATH`. `x3d_write` waits for the terminal status, so the agent sees `applied`,
`superseded`, `filtered` or the error.

## Embed the server in your own host

Link the `x3drc` target, construct a `Server` over your `RuntimeSession`, open transports,
and call `server.tick(now)` where you called `session.tick(now)`:

```cpp
auto policy = x3d::x3drc::Policy::load("policy.json");
x3d::x3drc::Server server(session, {.policy = policy});
x3d::x3drc::WebSocketListener ws(server, policy, {.port = 8765});
while (running) {
  server.waitForWork(nextTick);
  if (Clock::now() >= nextTick) { server.tick(seconds()); nextTick += period; }
}
```

The server and the runtime stay on that thread; transports run their own.

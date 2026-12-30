---
title: Serve a scene over X3DRC
summary: Build x3drc-serve and run a scene file so other programs can control it over WebSocket or stdio.
tags: [how-to, x3drc, control, websocket]
updated: 2026-12-25
related:
  - ../reference/x3drc-serve.md
  - x3drc-write-a-policy.md
  - x3drc-embed-the-server.md
  - ../reference/x3drc.md
---

# Serve a scene over X3DRC

`x3drc-serve` loads a scene file, ticks it at a fixed rate and serves X3DRC. It has no window: a client
sees the scene through [pictures](../reference/x3drc.md#pictures-and-clicks). Use it when the scene has no host of its own; to serve a scene your program already runs, see
[Embed the X3DRC server](x3drc-embed-the-server.md). Every option is in the
[x3drc-serve reference](../reference/x3drc-serve.md).

## Get it

The [downloaded tools](get-the-tools.md) have it as `bin/x3drc-serve`. To build it instead:

The `dev`, `ci`, `san` and `install` presets build it, and an
[install](build-and-install.md#install-the-c-library-and-the-tools) holds it as `bin/x3drc-serve`. With another configuration, turn it on:

```sh
cmake -B build -DX3D_CPP_BUILD_X3DRC=ON
cmake --build build --target x3drc_serve     # writes build/x3drc-serve
```

The commands below use `build/x3drc-serve`; from a download or an
install, use its `bin/x3drc-serve`.

## Serve over WebSocket

Clients see only what a policy exposes. Save one as `policy.json`, with the DEF name and fields
of a node in your scene in place of `Lamp` ([Write an X3DRC policy](x3drc-write-a-policy.md)):

```json
{
  "tokens": {"op-secret": "operator"},
  "expose": [{"at": "Lamp", "fields": ["intensity", "color"]}]
}
```

```sh
build/x3drc-serve scene.x3d --policy policy.json --listen 127.0.0.1:8765
```

```text
x3drc-serve: listening on ws://127.0.0.1:8765/x3drc
```

Clients connect to `ws://127.0.0.1:8765/x3drc` with subprotocol `x3drc.0` and a token from
the policy. Without `--policy` no token is
valid, so only stdio sessions can connect. `--listen 127.0.0.1:0` picks a free port and prints
it.

## Serve one client over stdio

```sh
build/x3drc-serve scene.x3d --policy policy.json --stdio --stdio-role observer
```

Without `--policy` nothing is exposed, so an observer or operator sees no nodes (the server prints
a note); `--stdio-role editor` sees the whole scene.

The process reads one JSON-RPC message per line on stdin and writes replies on stdout. The
session needs no token: the role is fixed at launch (`--stdio-role`, else the policy's
`stdio`, else operator). The server exits when stdin closes. This is how
`Client.stdio(...)` and `python -m x3drc.mcp --serve` run it.

## Serve to other machines

The listener binds loopback unless you pass `--allow-remote`, and it speaks plain `ws://`.
Put a TLS-terminating proxy in front and list the names clients use in the policy's `hosts`
(and, for browsers, `origins`):

```sh
build/x3drc-serve scene.x3d --policy policy.json --listen 0.0.0.0:8765 --allow-remote
```

## Control the clock

| Want | Do |
|---|---|
| A different tick rate | `--rate 30` (0.001 to 1000 Hz) |
| Start stopped | `--paused` |
| Pause or resume a running server | `kill -USR1 <pid>`; scene time does not advance while paused |
| Stop | Ctrl-C or `kill <pid>` |

## Keep an audit log

`--audit -` writes one line per hello, submission state and session close to stderr;
`--audit FILE` appends them to a file.

```text
x3drc hello session=1 client="x3drc-python 0.2" peer="ws:127.0.0.1" role=operator
x3drc accepted submission=u-1 session=1 client="x3drc-python 0.2" peer="ws:127.0.0.1" role=operator ops=1
x3drc submitted submission=u-1 session=1 client="x3drc-python 0.2" peer="ws:127.0.0.1" role=operator tick=702
x3drc processed submission=u-1 session=1 client="x3drc-python 0.2" peer="ws:127.0.0.1" role=operator tick=702 ops=applied
```

## Check it works

Connect with the Python client from the checkout:

```sh
PYTHONPATH=adapters/x3drc/python python3 -c '
from x3drc.client import Client
with Client.websocket("ws://127.0.0.1:8765/x3drc", token="op-secret") as c:
    print(c.ping())'
```

`ticking` is `True` while the server runs, and turns `False` a second after it pauses.

## Related

- [x3drc-serve reference](../reference/x3drc-serve.md)
- [Write an X3DRC policy](x3drc-write-a-policy.md)
- [Edit and save a running scene](x3drc-edit-a-scene.md)
- [Embed the X3DRC server](x3drc-embed-the-server.md)
- [X3DRC 0.2 wire protocol](../reference/x3drc.md)

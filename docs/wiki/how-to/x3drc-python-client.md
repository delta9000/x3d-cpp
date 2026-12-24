---
title: Drive a scene from Python
summary: Use the x3drc Python client to connect, find nodes, read, write and wait for outcomes, watch fields, coalesce rapid writes and handle errors.
tags: [how-to, x3drc, python, client]
updated: 2026-12-24
related:
  - ../reference/x3drc-python.md
  - ../reference/x3drc.md
  - x3drc-serve-a-scene.md
---

# Drive a scene from Python

The client is standard-library Python 3.10+ in `adapters/x3drc/python`. Every class and method
is in the [Python client reference](../reference/x3drc-python.md). These steps assume a server
from [Serve a scene over X3DRC](x3drc-serve-a-scene.md) and a token from its policy.

## Install it

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install adapters/x3drc/python        # or: export PYTHONPATH=adapters/x3drc/python
```

## Connect

```python
from x3drc.client import Client, RpcError, ConnectionClosed

c = Client.websocket("ws://127.0.0.1:8765/x3drc", token="op-secret")
print(c.session["role"], c.session["limits"]["maxOps"])
```

To run the server as a child process instead, with a role fixed at launch:

```python
c = Client.stdio(["build/x3drc-serve", "scene.x3d", "--policy", "policy.json",
                  "--stdio", "--stdio-role", "operator"])
```

Use `with Client.websocket(...) as c:` to close the session on exit.

## Find nodes

```python
lamp = c.query(name="Lamp")["nodes"][0]           # {'h': 'n-1', 'path': 'Lamp', 'type': 'PointLight'}
lights = c.query_all(type="PointLight")            # follows every page
fields = c.describe(f"${lamp['h']}")["fields"]     # name, type, access, readable, writable, range, tokens
```

Address a node by DEF name (`Lamp`), by handle (`$n-1`), by root position (`/roots/0`) or
through an Inline (`Rig::Head`); add `#field` for a field. Handles belong to this session.

## Read

```python
r = c.read(["Lamp#intensity", "Lamp#color"])
for f in r["fields"]:
    print(f.get("value", f.get("error")))
```

All values in one call come from the same moment between ticks. Each field carries its own
`value` or `error`, so one bad address does not fail the rest.

## Write and wait for the outcome

```python
sub = c.submit([
    {"op": "set", "at": "Lamp#intensity", "value": 0.4},
    {"op": "set", "at": "Lamp#color", "value": [1, 0.5, 0.2]},
])
status = sub.wait()            # the terminal update.status
print(status["state"], status.get("ops"))         # processed ['applied', 'applied']
```

Every op in one submission enters the same tick. MF fields also take `setIndex`, `append`,
`removeIndex` and `clear`:

```python
c.submit([{"op": "append", "at": "Path#keyValue", "value": [0, 2, 0]}]).wait()
```

| `status["state"]` | Meaning |
|---|---|
| `processed` | Ran in a tick; `ops` holds `applied`, `superseded` or `filtered` per op |
| `failed` | Checked again at its tick and refused (`effects: "none"`), or failed mid-write (`partialOrUnknown`, the world faults) |
| `cancelled` | Still queued when the session ended or the world faulted |

To react without blocking, `sub.on_done(lambda s: print(s.final))`.

## Watch fields

```python
watch = c.subscribe(["Spinner#rotation", "Lamp#intensity"], initial=True)
print(watch.initial)                    # current values, with handles
change = watch.next(timeout=5)          # {'sub', 'h', 'field', 'value', 'tick', 'time'}
recent = watch.drain()                  # every change queued so far
watch.close()
```

`policy="latest"` (the default) gives a field's value at the end of each tick. `policy="every"`
gives each delivered write in order; if the client falls behind, frames are dropped and
`watch.overflows` records the gap. `watch.lost` records selections that ended because a node
was deleted or the world faulted.

## Add, move and remove nodes

With an editor token, and a policy that has
[`structure`](x3drc-write-a-policy.md#4-let-editors-change-the-structure):

```python
made = c.insert("""<Transform DEF='RedBox' translation='0 1 0'>
  <Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Box/></Shape>
  <TouchSensor DEF='Touch'/>
</Transform>""")
box = made["names"]["RedBox"]                    # its handle, such as 'n-7'
c.add_route("Touch#isActive", "Lamp#on")
c.move("RedBox", into="Room")                    # keeps its handle and ROUTEs
c.remove("RedBox")
c.insert(node="$" + box, into="Room")            # puts it back
```

Each of these is a request of its own. `edit` makes several edits, and writes with them, one change
of the scene that happens whole or not at all:

```python
c.edit([{"edit": "insert", "as": "seat", "text": "<Viewpoint description='New seat'/>"}],
       [{"op": "set", "at": "$seat#position", "value": [0, 1.6, 8]},
        {"op": "send", "at": "$seat#set_bind", "value": True}]).wait()
```

Scene text with a mistake raises `RpcError` with kind `invalid_scene_text`, and `e.data["problems"]`
lists the lines. `c.watch_structure()` tells when anybody changes the structure, and `c.tree()` reads
it. The rules are in [Editing the structure](../reference/x3drc.md#editing-the-structure).

## Send rapid writes from a slider

A slider produces more changes than one-submission-per-tick can carry. `Writer` keeps at most
one submission in flight and merges later writes to the same address:

```python
w = c.writer()
for v in slider_values:
    w.write("Lamp#intensity", v)
w.wait_idle()
print(len(w.results), w.errors)
```

Fifty writes in a loop arrive as two submissions, and the last value wins.

## Handle errors

```python
try:
    c.submit([{"op": "set", "at": "Lamp#intensity", "value": 1.5}])
except RpcError as e:
    print(e.code, e.kind, e.message, e.data)    # -32015 invalid_value intensity is outside [0,1] {'kind': 'invalid_value', 'pointer': '', 'range': [0, 1], 'op': 0}
```

`e.kind` is the stable name to branch on; the codes are in
[Errors](../reference/x3drc.md#errors). A submission rejected at admission changed nothing.

If the connection drops, `sub.wait()` raises `ConnectionClosed` for a submission that had no
terminal status: its outcome is unknown. The client never resubmits on its own; read the
fields to find out what happened before you write again.

## Related

- [Python client and MCP adapter reference](../reference/x3drc-python.md)
- [X3DRC 0.2 wire protocol](../reference/x3drc.md)
- [Watch and change a running scene](../tutorials/x3drc-first-session.md)

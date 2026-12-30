---
title: Watch and change a running scene
summary: Serve a small animated scene with x3drc-serve, then find, read, watch and write its fields from Python over X3DRC.
tags: [tutorial, x3drc, control, python]
updated: 2026-12-25
related:
  - ../reference/x3drc.md
  - ../reference/x3drc-serve.md
  - ../reference/x3drc-python.md
  - ../explanation/x3drc.md
---

# Watch and change a running scene

In this tutorial you run a scene in one process and drive it from another. You serve a
spinning box and a lamp with `x3drc-serve`, connect from Python, and read, watch and change
the scene while it runs. It takes about ten minutes, plus about five to build the server.

You need a checkout of x3d-cpp and Python 3.10 or newer, and to build the server also CMake and a
C++20 compiler.

## 1. Build the server

If you [downloaded the tools](../how-to/get-the-tools.md) or ran the [install](../how-to/build-and-install.md#install-the-c-library-and-the-tools), you
already have the server as `bin/x3drc-serve` in that folder: skip this step and use that path in
step 3. Otherwise, from the repository root:

```sh
cmake --preset dev
cmake --build build --target x3drc_serve
```

The build writes `build/x3drc-serve`.

## 2. Write a scene and a policy

Make a working directory next to the checkout and save this scene as `lamp.x3d`. A TimeSensor
turns the box once every four seconds.

```xml
<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Immersive" version="4.0">
  <Scene>
    <PointLight DEF="Lamp" intensity="0.8" color="1 0.9 0.7"/>
    <Transform DEF="Spinner">
      <Shape><Box/></Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <OrientationInterpolator DEF="Turn" key="0 0.5 1"
        keyValue="0 1 0 0  0 1 0 3.14159  0 1 0 6.28318"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Turn" toField="set_fraction"/>
    <ROUTE fromNode="Turn" fromField="value_changed" toNode="Spinner" toField="rotation"/>
  </Scene>
</X3D>
```

The server lets a client see only what a policy exposes. Save this as `policy.json`: one token
for an operator who may write, one for an observer who may only look, and three lamp fields
plus the box's rotation exposed.

```json
{
  "tokens": {"op-secret": "operator", "view-secret": "observer"},
  "expose": [
    {"at": "Lamp", "fields": ["intensity", "color", "on"], "ranges": {"intensity": [0, 1]}},
    {"at": "Spinner", "fields": ["rotation"]}
  ]
}
```

## 3. Serve the scene

```sh
../x3d-cpp/build/x3drc-serve lamp.x3d --policy policy.json --listen 127.0.0.1:8765 --audit -
```

The server prints its address and keeps ticking the scene at 60 Hz:

```text
x3drc-serve: listening on ws://127.0.0.1:8765/x3drc
```

Leave it running and open a second terminal in the same directory.

## 4. Connect and look around

The Python client is in the checkout and needs nothing outside the standard library. Put it
on the path and start Python:

```sh
export PYTHONPATH=../x3d-cpp/adapters/x3drc/python
python3
```

```python
from x3drc.client import Client, RpcError
c = Client.websocket("ws://127.0.0.1:8765/x3drc", token="op-secret")
c.session["role"], c.session["granted"]
```

```text
('operator', ['events.subscribe', 'scene.read', 'update.submit'])
```

The token decided the role; the client never chooses it. Ask for the nodes the policy exposes:

```python
c.query(exposed=True)
```

```text
{'nodes': [{'h': 'n-1', 'path': 'Lamp', 'type': 'PointLight'}, {'h': 'n-2', 'path': 'Spinner', 'type': 'Transform'}], 'next': None}
```

Each node has a handle (`n-1`) you can use as `$n-1`, and a path (`Lamp`). Describe the lamp:

```python
for f in c.describe("Lamp")["fields"]: print(f)
```

```text
{'name': 'color', 'type': 'SFColor', 'access': 'inputOutput', 'readable': True, 'writable': True}
{'name': 'intensity', 'type': 'SFFloat', 'access': 'inputOutput', 'readable': True, 'writable': True, 'range': [0, 1]}
{'name': 'on', 'type': 'SFBool', 'access': 'inputOutput', 'readable': True, 'writable': True}
```

Only the three exposed fields appear, and `intensity` carries the range from the policy.

## 5. Read and watch

Read two fields at once. Both values come from the same moment between ticks:

```python
c.read(["Lamp#intensity", "Spinner#rotation"])
```

```text
{'world': 'w-d3a845fa8e1647e5', 'tick': 700, 'time': 11.65, 'fields': [{'value': 0.8}, {'value': [0, 1, 0, 5.7336173]}]}
```

Your world, tick and time differ (times are shortened here): each start of the server has a new
`world`, and ticks count from there. Now subscribe to the rotation and take the next change:

```python
sub = c.subscribe(["Spinner#rotation"])
sub.next(timeout=2)
```

```text
{'sub': 'o-1', 'h': 'n-2', 'field': 'rotation', 'value': [0, 1, 0, 5.7598386], 'tick': 701, 'time': 11.67}
```

Call `sub.next()` a few more times and the angle keeps growing: the scene runs whether or not
you watch it. Stop watching with `sub.close()`.

## 6. Change the scene

Dim the lamp. A submission is accepted at once and applied in the next tick; `wait()` returns
its outcome:

```python
c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.3}]).wait()
```

```text
{'submission': 'u-1', 'state': 'processed', 'world': 'w-d3a845fa8e1647e5', 'tick': 702, 'time': 11.68, 'ops': ['applied']}
```

The server terminal logs the same submission in its audit lines. Now try two writes the
policy forbids:

```python
try: c.submit([{"op": "set", "at": "Lamp#intensity", "value": 1.5}])
except RpcError as e: print(e)

try: c.submit([{"op": "set", "at": "Clock#cycleInterval", "value": 2}])
except RpcError as e: print(e)
```

```text
-32015 invalid_value: intensity is outside [0,1]
-32013 not_found: no node at Clock; scene.query lists the nodes
```

Neither reached the scene: a submission is checked whole before anything is queued.

## 7. Connect as an observer

Close the session and reconnect with the observer token:

```python
c.close()
c = Client.websocket("ws://127.0.0.1:8765/x3drc", token="view-secret")
try: c.submit([{"op": "set", "at": "Lamp#intensity", "value": 0.2}])
except RpcError as e: print(e)

c.read(["Lamp#intensity"])["fields"]
```

```text
-32012 denied: update.submit needs the operator role
[{'value': 0.3}]
```

The observer sees the operator's change but cannot make one. Close the client and stop the
server with Ctrl-C.

## Where next

| To | Read |
|---|---|
| Run the server with other options, or over stdio | [Serve a scene over X3DRC](../how-to/x3drc-serve-a-scene.md) |
| Decide what each client may see and write | [Write an X3DRC policy](../how-to/x3drc-write-a-policy.md) |
| Write a Python controller | [Drive a scene from Python](../how-to/x3drc-python-client.md) |
| Add, move and remove nodes, and save the result | [Edit and save a running scene](../how-to/x3drc-edit-a-scene.md) |
| Write a client in another language | [Write your own X3DRC client](../how-to/x3drc-write-a-client.md) |
| Give an AI agent the scene | [Connect an MCP agent](../how-to/x3drc-mcp-agent.md) |
| Inspect a scene in a browser | [Use the browser console](../how-to/x3drc-browser-console.md) |
| Serve your own host's scene | [Embed the X3DRC server](../how-to/x3drc-embed-the-server.md) |
| Understand why the protocol works this way | [Why X3DRC](../explanation/x3drc.md) |

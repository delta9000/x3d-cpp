---
title: Edit and save a running scene
summary: Add, wire, move and remove nodes in a running scene over X3DRC, follow the changes other programs make, and save the result as X3D.
tags: [how-to, x3drc, python, editing]
updated: 2026-12-30
related:
  - ../reference/x3drc.md
  - ../reference/x3drc-python.md
  - x3drc-python-client.md
  - x3drc-write-a-policy.md
---

# Edit and save a running scene

An X3DRC client with the editor role can change which nodes a scene has while it runs, and save the
scene as it then is. These steps use the [Python client](x3drc-python-client.md). Every edit is
also a plain JSON message, shown in [Send edits without Python](#send-edits-without-python).

## 1. Serve a scene that allows edits

Edits are off until the policy names a role for them. Save this as `edit-policy.json`:

```json
{
  "tokens": {"author-secret": "editor"},
  "structure": "editor"
}
```

Save this scene as `room.x3d`:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Immersive" version="4.0">
  <Scene>
    <PointLight DEF="Lamp" on="false" location="0 3 0"/>
    <Transform DEF="Room">
      <Shape><Appearance><Material/></Appearance><Box size="10 0.1 10"/></Shape>
    </Transform>
    <Transform DEF="Table" translation="2 0 0"/>
  </Scene>
</X3D>
```

```sh
build/x3drc-serve room.x3d --policy edit-policy.json --listen 127.0.0.1:8765
```

Connect with the editor token. `granted` holds `update.structure` when the policy lets this role edit:

```python
from x3drc.client import Client, RpcError
c = Client.websocket("ws://127.0.0.1:8765/x3drc", token="author-secret")
print("update.structure" in c.session["granted"])        # True
```

## 2. See what is there

```python
for row in c.tree(depth=1):
    print("  " * row["depth"] + row["type"], row.get("def", ""), "$" + row["h"])
```

```text
PointLight Lamp $n-1
Transform Room $n-2
  Shape  $n-3
Transform Table $n-4
```

A node's address is its DEF name (`Room`) or `$` and its handle (`$n-3`). `c.describe("Room")`
adds where the node stands (`placements`) and the box around it (`bounds`, and `boundsEach`
when a reused node stands in several places).

## 3. Add nodes and connect them

New nodes are X3D text, in XML, ClassicVRML or JSON. `into` names the parent; without it they
become root nodes.

```python
made = c.insert("""<Transform DEF='RedBox' translation='0 1 0'>
  <Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Box/></Shape>
  <TouchSensor DEF='Touch'/>
</Transform>""", into="Room")
print(made["names"])                                     # {'RedBox': 'n-5', 'Touch': 'n-6'}
c.add_route("Touch#isActive", "Lamp#on")
```

A DEF name that is free becomes a name in the scene, so `Touch` works in the next line. A name that
the scene already uses is listed in `made["local"]`: address that node by its handle.

## 4. Make several edits as one change

Each call above is a change of its own. `edit` takes a list of edits, and writes to go with them. They
all happen in one tick, or none of them does. `as` names a new node for the rest of the call:

```python
status = c.edit(
    [{"edit": "insert", "as": "seat", "text": "<Viewpoint DEF='Seat' description='New seat'/>"},
     {"edit": "move", "node": "Table", "into": "Room"}],
    [{"op": "set", "at": "$seat#position", "value": [0, 1.6, 8]},
     {"op": "send", "at": "$seat#set_bind", "value": True}]).wait()
print(status["state"], status["ops"])                    # processed ['applied', 'applied']
```

`edit` returns once the server has queued the change. Unlike `insert`, `move` and `remove`, it does
not raise when the change is refused at its tick, so check `status["state"]`: `failed` comes with an `error`.

## 5. Move, share and remove

| Want | Call |
|---|---|
| Put a node under another parent. Its handle, values and ROUTEs stay | `c.move("RedBox", into="Table")` |
| Put it in front of a sibling | `c.move("RedBox", before="Table")` |
| Show the same node in a second place, like USE | `c.insert(node="RedBox", into="Table")` |
| Take it from one of its places | `c.remove("RedBox", from_={"into": "Table"})` |
| Take it from the scene | `c.remove("RedBox")`, or `c.remove("RedBox", all=True)` when it stands in several places |

`remove` returns the handle of a node that left the scene. The session keeps the last 32, so an undo is one call:

```python
gone = c.remove("RedBox")["removed"]["h"]
c.insert(node="$" + gone, into="Room")                   # back, with its names, values and ROUTEs
```

## 6. Follow changes by others

Other clients, Scripts and Inlines that load change the structure too. Subscribe first, then read:

```python
watch = c.watch_structure()
rows = c.tree(depth=1)
c.insert("<Group/>", into="Room")
print(watch.next(timeout=5))                             # {'sub': 'o-1', …, 'parents': ['n-2']}
```

A change names the parents whose children changed, not the children: read those parents again with
`c.tree("$n-2", depth=1)`. [`events.structure`](../reference/x3drc.md#structure) lists what else it can say.

## 7. Save the scene

```python
saved = c.export()
with open("room-edited.x3d", "w", encoding="utf-8") as f:
    f.write(saved["text"])
print(saved.get("omitted", []))                          # [] or a sentence for each thing left out
```

`c.export("RedBox")` saves one node, and `encoding="ClassicVRML"` or `"JSON"` picks another encoding.

| Before you rely on the file | |
|---|---|
| What it holds | The nodes, ROUTEs and field values at that moment, whoever changed them |
| What it does not hold | Comments and layout, and changes inside an Inline or the body of a PROTO instance. An Inline is saved as its url |
| Relative urls | Stay as they were written, so save next to the original scene |
| Animated values | Are saved as they stood |

`c.export(check=True)` has the server load the text again: `saved["loads"]` tells whether that works, and
`saved["problem"]` why not.

## 8. Look and click

```python
with open("room.png", "wb") as f:
    f.write(c.render(view={"frame": "RedBox"})["png"])
print(c.click("Switch").wait()["click"]["sensors"])      # the sensors that took the press
```

The server has to allow this to your role: an editor may, unless the [policy](x3drc-write-a-policy.md#5-give-pictures-and-clicks-to-other-roles)
says otherwise. [Pictures and clicks](../reference/x3drc.md#pictures-and-clicks) lists the views and what comes back.

## Send edits without Python

The change in step 4 is one [`update.structure`](../reference/x3drc.md#editing-the-structure) request:

```json
{"jsonrpc": "2.0", "id": 7, "method": "update.structure", "params": {
  "edits": [{"edit": "insert", "as": "seat", "text": "<Viewpoint DEF='Seat' description='New seat'/>"},
            {"edit": "move", "node": "Table", "into": "Room"}],
  "ops": [{"op": "set", "at": "$seat#position", "value": [0, 1.6, 8]},
          {"op": "send", "at": "$seat#set_bind", "value": true}]}}
```

The answer says `accepted`, and a later `update.status` has the outcome. Saving is `scene.export`,
which with `check` also says whether the text is valid. An
AI agent does the same with the [MCP tools](x3drc-mcp-agent.md) `x3d_edit` and `x3d_save`, and the
[browser console](x3drc-browser-console.md) has buttons to insert, remove and put back.

## If an edit is refused

A refused edit changes nothing. `RpcError` has the `kind`, a `message`, and in `data["op"]` which edit it was.

| Kind | Why | Do |
|---|---|---|
| `denied`, "does not take update.structure" | The policy does not allow edits | Add `"structure": "editor"` to the [policy](x3drc-write-a-policy.md#4-let-editors-change-the-structure) and start the server again |
| `denied`, "needs the admin role" | The text holds a Script, a shader, an Inline, a network node or a url, or a ROUTE leads to one | Leave it out, allow the url with the policy's `urls`, or use an admin token |
| `invalid_scene_text` | The text has a mistake. Nothing is repaired, not even an unknown field | Correct the lines in `data["problems"]` |
| `not_found`, "goes into a field … and … has none" | That parent does not take that type of node | Pick another `into`, such as the Appearance for a Material, or name the `field` |
| `occupied` | The field holds one node and has one | Remove that node first, in the same `edit` if you like |
| `placement_changed` | The node stands in several places, or has moved or left | Name the place with `from`, or read the tree again |
| `refused` | The node is inside a PROTO body or an Inline, or its type cannot go there | Edit the instance or the Inline as a whole |
| `resource_limit` | A [limit](../reference/x3drc.md#limits), named in `data["limit"]` | Split the request, or raise it with `x3drc-serve --limit` |

## Related

- [X3DRC 0.2 wire protocol: editing the structure](../reference/x3drc.md#editing-the-structure)
- [Python client reference](../reference/x3drc-python.md)
- [Drive a scene from Python](x3drc-python-client.md)
- [Write an X3DRC policy](x3drc-write-a-policy.md)

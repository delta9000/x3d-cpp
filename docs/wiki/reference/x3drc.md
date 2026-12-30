---
title: X3DRC 0.2 wire protocol
summary: "Look up X3DRC 0.2, the JSON-RPC protocol for controlling a running scene: transports, handshake, addresses, values, methods, errors and limits."
tags: [reference, x3drc, protocol, json-rpc, control]
updated: 2026-12-30
related:
  - subsystems/x3drc-server.md
  - x3drc-serve.md
  - x3drc-python.md
  - ../tutorials/x3drc-first-session.md
  - ../how-to/x3drc-edit-a-scene.md
  - ../explanation/x3drc.md
  - ../explanation/decisions/0094-x3drc-control-protocol.md
  - subsystems/execution-context.md
---

# X3DRC 0.2 wire protocol

X3DRC lets a second program read, write and watch a scene that another program runs, and edit its
structure.
This page is the contract. The machine-readable registry of every method and notification,
with JSON Schema for params and results, is [x3drc-registry.yaml](x3drc-registry.yaml). The
server is described in [X3DRC server](subsystems/x3drc-server.md), the standalone executable in
[x3drc-serve](x3drc-serve.md), the reference clients in
[Python client and MCP adapter](x3drc-python.md), and the design in
[Why X3DRC](../explanation/x3drc.md). To see whole messages, start with
[Write your own X3DRC client](../how-to/x3drc-write-a-client.md); to change and save a scene, with
[Edit and save a running scene](../how-to/x3drc-edit-a-scene.md).

## Messages and transports

| Item | Rule |
|---|---|
| Messages | JSON-RPC 2.0 requests, responses and notifications. Batches, and requests whose `id` is not a string, number or `null`, get `-32600` with `"id": null`. A message without an `id` gets no answer, and an `update.submit` or `update.structure` without one is dropped. Every message the server sends is valid UTF-8. |
| WebSocket | One message per WebSocket message (it may arrive in several frames); text only. Path `/x3drc`, subprotocol `x3drc.0` (required). The server answers a request it will not upgrade with an HTTP status and ends a connection with a [close code](#refused-upgrades-and-close-codes). At most 16 connections may be in the HTTP upgrade at once; accepting one past that drops the oldest. Once a connection starts closing (a refused upgrade, a protocol error or the server ending the session), the peer has 5 seconds to read what is queued before the socket is dropped. |
| stdio | One message per line, as MCP's stdio transport. The session's role is fixed at launch. A line over `maxMessageBytes` gets `resource_limit` with `"id": null`. |
| Host check | The `Host` header must name an allowed host: `hosts` in the policy, else `localhost`, `127.0.0.1`, `::1` and the bound address. Names compare in any letter case. Otherwise 403. |
| Origin check | An upgrade with an `Origin` header needs that origin in the policy's `origins`, or the server's own origin while it serves the console page. Otherwise 403. No `Origin` means a non-browser client. |
| Binding | Loopback by default; another interface needs an explicit opt-in and a TLS-terminating proxy, since the server speaks `ws://` only. |
| Unknown members | Ignored, except in `update.submit`, `update.structure`, their ops and edits, where they fail with `-32602`. |

### Refused upgrades and close codes

The body of a refused upgrade is one line of text that says why.

| HTTP status | When |
|---|---|
| 400 | Not a WebSocket upgrade, or no `x3drc.0` subprotocol |
| 401 | An `Authorization: Bearer` token the policy does not have |
| 403 | The Host or Origin check failed |
| 404 | A path other than `/x3drc` |
| 405 | A method other than GET |
| 431 | Request headers over 16 KiB |
| 503 | As many sessions as the server takes are logged in |

| Close code | When |
|---|---|
| 1000 | `session.close`. A close the client starts is answered with its own code |
| 1002 | A WebSocket protocol error, such as an unmasked frame or a frame length with the reserved top bit set |
| 1003 | A binary frame |
| 1007 | A message that is not valid UTF-8 |
| 1009 | A message over `maxMessageBytes` or 1024 frames |
| 4001 | No `session.hello` in time, too much data before it, or a newer connection needed the slot before it |
| 4003 | `session.hello` failed with `auth_failed` |
| 4008 | The peer read too slowly, so an answer did not fit under the hard outgoing cap; or it sent too fast, so its unserviced messages passed `maxInboundBytes` |
| 4010 | The world ended: the host closed the scene or loads it again. Handles from this connection mean nothing to the next server |

## Session

The first request must be `session.hello`; anything else gets `-32002 not_initialized`. A
connection that sends no `session.hello` within 5 seconds, or more than 64 KiB before it, is
closed with code 4001. While every session slot is taken, a new connection also takes the slot of
the oldest one that has not logged in. A second `session.hello` gets `-32600`. A session lives as long as its connection.

### `session.hello`

| Param | Rule |
|---|---|
| `protocol` | `{min, max}`, each `"major.minor"`. The server speaks `0.1` and `0.2`; outside the range gives `version_mismatch` with `data.supported`. |
| `auth.token` | Required unless the transport preauthorized the session (stdio, or a WebSocket `Authorization: Bearer` token). A missing or unknown token gives `auth_failed`, then close code 4003. |
| `client` | `{name, version}`, for the audit log. |
| `want` | Capabilities to grant; absent means every one the role allows. One the role does not allow, or that does not exist, is left out of `granted` without an error. |

| Result member | Content |
|---|---|
| `protocol` | The newest version both sides speak, such as `"0.2"`. Every method answers whatever the version |
| `server` | `{name, version}` |
| `role` | From the token, never from the client |
| `granted` | Capabilities: `scene.read`, `events.subscribe`, `update.submit` from operator up, `update.structure` where the policy allows it, `view.render` where the server draws pictures and `pointer.click` where the world takes a pointer, both from the [policy's](#roles-and-policy) role up |
| `x3d` | `{version, profile, components}` of the loaded document |
| `clock` | `{world, tick, time, ticking}`. `world` is new for each server. The same `world` after a reconnect means the same nodes; [handles](#addresses) end with their connection all the same |
| `limits` | `maxMessageBytes`, `maxQueuedSubmits`, `maxQueuedSubmitBytes`, `maxSelectedFields`, `maxOps`, `queryPageMax`, `maxEdits`, `maxEditTextBytes`, `maxEditNodes`, `maxPictureSide` |

`session.ping` returns `{world, tick, time, ticking, lastTickAgeMs}`. `ticking` is false when
the host has not ticked for a second; `lastTickAgeMs` is `null` before the first tick.
`session.close` returns `{}`, sends `cancelled` for each queued submission, then closes with
code 1000.

## Addresses

```
address  := [context '::'] node ['#' field]
node     := name | '$' handle | '/roots/' n ('/' field '/' n)*
context  := name ('::' name)*        an Inline, by DEF name
name     := a DEF or IMPORT AS name; ':' '$' '/' '%' '#' '[' ']' are written %XX
```

| Rule | Detail |
|---|---|
| Handles | Issued per session (`n-1`, `n-2`, …) by the `scene` methods, reads and subscriptions. The server never issues one twice, so an old handle cannot name another node: a handle to a deleted node, or one that another connection got, gives `stale_handle`. One that was never issued gives `not_found`. |
| Aliases | `set_x` and `x_changed` name field `x`. All spellings of one field are one target. |
| Visibility | Every use re-checks the role's view of the node: a hidden node gives `not_found`, as a name that does not exist does, so the answer does not give it away. A hidden field of a node that is seen gives `denied`. |
| Examples | `Lamp#intensity`, `Rig::Head#translation`, `$n-30#translation`, `/roots/3#translation`, `A%3A%3AB#on` (DEF name `A::B`) |

## Values

Values use the value forms of the X3D JSON encoding draft (ISO/IEC 19776-5). `scene.describe`
gives each field's type, so values carry no type tag.

| Type | Wire form |
|---|---|
| SFBool, SFInt32, SFFloat, SFDouble, SFTime, SFString | JSON scalar |
| SFVec*, SFColor*, SFRotation, SFQuaternion (`[x, y, z, w]`) | Flat array in X3D component order |
| SFMatrix* | Flat array in the order of the X3D encodings |
| MF numeric and tuple types | One flat array |
| SFImage | `[width, height, components, p…]`, one integer per pixel, components packed high to low |
| MFImage | Array of SFImage arrays |
| SFNode, MFNode (reads only) | `null` or `{"$ref": handle}`; an array of those |
| Enumerated fields | SFString or MFString on the wire; `scene.describe` lists the tokens |

| Codec rule | Detail |
|---|---|
| Integers | No fractional part, inside int32; `1.5` and `2147483648` fail. |
| Floats | Any finite number; single-precision fields round to nearest, and a finite number beyond float range fails. |
| Strings | Unicode scalar values only: a lone surrogate (`"\ud800"`) or bytes that are not UTF-8 fail. |
| Non-finite | Never accepted. A stored non-finite component reads as `"NaN"`, `"Infinity"` or `"-Infinity"`. |
| Output | The shortest form that round-trips the stored precision. |
| Errors | `invalid_value` with `data.pointer`, a JSON Pointer into the op's `value` (`/3` is the fourth number). A specification range violation points at the whole value (`""`). |

## Methods

| Method | Capability | Params | Result |
|---|---|---|---|
| `scene.query` | — | `name`, `type`, `exported`, `exposed`, `cursor`, `limit` (1 to `queryPageMax`, default 100) | `{nodes: [{h, path, type}], next}`; `next` is a cursor or `null` |
| `scene.describe` | — | `at` (a node, or a node and field) | `{h, path, type, fields: [{name, type, access, readable, writable, tokens?, range?, label?}]}`; the XML encoding attributes `DEF`, `USE`, `class`, `id`, `style` and `IS` are not fields. `writable` says whether this session may `set` the field, or `send` to it when it is inputOnly |
| `scene.tree` | —, editor role | `at`, `depth` (default 2), `cursor`, `limit` | `{rows, next}`, see [Structure](#structure) |
| `scene.routes` | —, editor role | `at`, `cursor`, `limit` | `{routes: [{from: {h, field}, to: {h, field}, inline?}], next}` |
| `scene.export` | `scene.read`, editor role | `at`, `encoding` (`XML`, `ClassicVRML` or `JSON`; default `XML`), `check` | `{world, tick, time, text, omitted?}`; with `check: true` also `loads`, whether the text loads again, `problem` when it does not, `valid`, whether `x3d validate` accepts it, and `findings`, what it reports (size limits do not make a text invalid). Files that the text names are not read, and with an EXTERNPROTO its ROUTEs are not checked |
| `scene.read` | `scene.read` | `fields`: addresses with fields | `{world, tick, time, fields: [{value} or {error}]}` |
| `update.submit` | `update.submit` | `ops` | `{submission, state: "accepted"}` |
| `update.structure` | `update.structure` | `edits`, `ops`, see [Editing the structure](#editing-the-structure) | `{submission, state: "accepted"}` |
| `events.subscribe` | `events.subscribe` | `select: [{at}]`, `policy` (`latest` or `every`), `initial` | `{subscription, world, tick, initial?: [{at, h, value or error}]}` |
| `events.subscribe` | `events.subscribe`, editor role | `structure: true` alone | `{subscription, world, tick}` |
| `events.unsubscribe` | — | `subscription` | `{}` |
| `view.render` | `view.render` | `view`, `width`, `height` | A PNG and what is in it, see [Pictures and clicks](#pictures-and-clicks) |
| `pointer.click` | `pointer.click` | `at`, or `x` and `y`; `to`, `view`, `width`, `height` | `{submission, state: "accepted"}` |

`scene.read` takes every value at one boundary between ticks. Each field has its own value or
error. An outputOnly field that was never sent reads as `null`. A value larger than
`maxMessageBytes` gives `resource_limit`; a value naming a hidden node gives `denied`.

### Structure

The structure of a scene is its tree of nodes and its ROUTEs, in the terms its author wrote. These
methods need the editor role, which sees the whole graph.

| Topic | Rule |
|---|---|
| Rows | `scene.tree` lists `{h, type, def?, proto?, field?, index, depth, more?, inline?}` in document order: the node `at` or the root nodes at depth 0, then `depth` levels below |
| `field`, `index` | The place in the parent, which is the nearest row above with a smaller `depth`. Without `field` the node is a root node of the scene, or of the Inline above it |
| `more` | The node has children below the depth asked for |
| `inline` | An Inline whose content is loaded. Its first rows are the root nodes of that content |
| PROTO instances | One row with `proto`, the name of the declaration. The rows below are the nodes in its interface fields. The body is not listed, and a body node as `at` gives `-32602` with the handle of its instance |
| A node in several places | One row, with everything below it, in each place, with the same handle |
| Left out | Node fields that only report nodes, and the children of a StaticGroup |
| Paging | `next` is a position. When the scene changes between two pages, a row can be missed or come twice; `events.structure` says which parents to read again |
| `scene.routes` | All ROUTEs but those inside PROTO bodies, with canonical field names. With `at`, those that start or end at that node. `inline` is the Inline that brought a ROUTE. A ROUTE that waits for an Inline to load is not listed |
| `scene.export` | A complete document that loads back into the same scene, or into the node `at`, with every change since the scene loaded but those inside an Inline, which is saved as its url, and inside a PROTO body. Relative urls stay as written. Its DEF names can carry a number where two nodes share one. An animated value is saved as it stands, and so is a state such as an open door. A 4.0 document that has got 4.1 content is saved as 4.1. `check` reads no file that the text names and compiles no Script. `omitted` has a sentence for each thing the text cannot say. Text that does not fit in a message gives `resource_limit` |

For editors `scene.describe` of a node adds:

| Member | Content |
|---|---|
| `placements` | `[{into?, field?, index}]`, each place the node stands in. Without `into` it is a root node; with `into` and no `field`, a root node of that Inline's content. At most 64, then `morePlacements: true` |
| `proto` | The declaration of a PROTO instance |
| `body` | For a node inside a PROTO body, the handle of the instance, instead of `placements` |
| `bounds` | `{min, max}`, the box in world coordinates around the node and what is below it, in every place where the world has it. Absent when nothing there has a size |
| `boundsEach` | For a node that the world has in several places, because it or a node above it is reused, `[{min, max}]` with the box of each, at most 64 |
| `moreBounds` | `true` when the node can stand in places that have no box here, because there are more than 64 or too many ways lead up from it. `bounds` can then be too small |

`events.structure` arrives at most once per tick for a structure subscription, whoever made the
change: a client, the host, a Script or an Inline that loaded.

| Member | Meaning |
|---|---|
| `parents` | Handles of nodes whose child nodes changed. Only nodes the session was given a handle for |
| `roots: true` | The root nodes changed |
| `routes: true` | A ROUTE came or went |
| `resync: true` | The server cannot name the changes, or more than 1,000 parents changed. Read everything again |

The message holds no lists: the client reads what it shows again, with `scene.tree` and
`{at, depth: 1}` or `{depth: 0}` for the roots. Subscribe first and read after, so that nothing
falls between. A client that reads slowly gets fewer messages, and each covers all changes since
the last one. A structure subscription counts as one selected field.

### `update.submit`

Ops write **inputOutput** fields that are not node-valued and that no Script declares, as input
events. `send` reaches **inputOnly** fields, by the same rules.

| Op | Members | Applies to |
|---|---|---|
| `set` | `at`, `value` | any type |
| `setIndex` | `at`, `index`, `value` (one element) | MF |
| `append` | `at`, `value` (one element) | MF |
| `removeIndex` | `at`, `index` | MF |
| `clear` | `at` | MF |
| `send` | `at`, `value` | any type; one event for a field such as `set_bind`, `resetTime` or `set_fraction`. Each `send` is an event of its own, after the values that the submission writes |

`index` counts X3D elements: index 3 of an MFVec3f is the fourth vector.

| Stage | When | Checks | On failure |
|---|---|---|---|
| Admission | On receipt | Members, capability, role, exposure, denylist, access, values, enum tokens, policy ranges, composition, bounds a whole write decides, specification ranges of a decided candidate, `maxOps` and queue budgets | Error response; nothing queued |
| Queue | `accepted` | FIFO across sessions, one submission per tick | `cancelled` when the session ends or the world faults |
| Preflight | Its tick, before any write | Each node still the one admitted; ROUTEs added since; remaining index bounds against the live value; an `append` to the live value that would make it too large for a `scene.read` reply (`resource_limit`, `data.limit` `maxMessageBytes`); specification ranges of the final candidate | `failed`, `effects: "none"`; the tick still runs |
| Execute | Same tick | Candidates enter the cascade together through retained ingress | `failed`, `effects: "partialOrUnknown"`; the world faults |

| Ops on one field | Result |
|---|---|
| `set` or `clear` | Resets the candidate; earlier ops on the field are `superseded` |
| Indexed ops after a whole write | Applied to the candidate at admission; a bad index fails admission (`clear` then `setIndex 0`) |
| Indexed ops with no whole write | Checked against the live value at preflight |
| `setIndex` twice at one index | The earlier one is `superseded` unless an `append` or `removeIndex` came between |

Statuses arrive as `update.status`: `submitted {tick}`, then `processed {world, tick, time,
ops}` with one of `applied`, `superseded` or `filtered` per op, or `failed {effects, error}`,
or `cancelled {error}`. `applied` means the op reached the candidate that entered the tick; a
ROUTE, Script or System may still change the field in the same cascade. The client never
learns the outcome of a submission whose connection dropped before a terminal status.

### Editing the structure

`update.structure` adds, moves and removes nodes and ROUTEs in the running scene. The server takes
it when its [policy](#roles-and-policy) has a `structure` member, from the role named there up.

```json
{"edits": [
   {"edit": "insert", "into": "Room", "as": "box",
    "text": "<Transform DEF='RedBox'><Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Box/></Shape><TouchSensor DEF='Touch'/></Transform>"},
   {"edit": "addRoute", "from": "$box::Touch#isActive", "to": "Lamp#on"}],
 "ops": [{"op": "set", "at": "$box#translation", "value": [0, 1, 0]}]}
```

A request is one change: all its edits and ops happen in one tick, or none do. It waits in the same
queue as `update.submit`, and answers in the same way with `accepted` and `update.status`.

| Edit | Members | Effect |
|---|---|---|
| `insert` | `text`, or `node`; `into`, `field`, `before`; `as` with `text` | Puts new nodes in the scene, or one that is there in a second place, like USE |
| `move` | `node`; `from`; `into`, `field`, `before` | Takes the node from one place to another. It never leaves the scene, so its handle, ROUTEs, clocks and bindings stay |
| `remove` | `node`; `from`, or `all: true` | Takes the node from one place, or from all. With its last place the node leaves the scene, and so does what is below it and stands nowhere else |
| `addRoute`, `removeRoute` | `from`, `to`: `node#field` | Adds or removes a ROUTE. Adding one that is there does nothing |

| Member | Meaning |
|---|---|
| `into` | The new parent. Absent: the parent of `before`, else the root nodes of the scene |
| `field` | The node field of `into`. Absent: the one the node's type goes into, such as `appearance` |
| `before` | The sibling to stand in front of. Absent: the end of the list |
| `from` | `{into?, field?, index?}`, the place to leave. Needed when the node stands in several. With `index` the node must stand exactly there |
| `as` | A name for the new node, for the rest of the request: `$box` is the node, `$box::Touch` the node with that DEF in its text. The text then has one root node |

| Topic | Rule |
|---|---|
| Text | XML, ClassicVRML or JSON, a whole document or only its nodes and statements. It stands alone: its ROUTEs, USEs and PROTO instances reach only what it declares itself. What a loader would repair or skip, such as an unknown field, refuses the request with `invalid_scene_text` and the lines |
| Relative urls | Resolve against the scene's own address |
| DEF names | A name that is free in the scene becomes a name of the scene, for every client. A name in use, or one that the policy's `expose` rules name, keeps working inside the text only |
| New Viewpoints and other bindable nodes | Do not bind by themselves. [`send`](#updatesubmit) `set_bind` binds one, in the same request if you like |
| PROTO instances | Change through the node fields of their interface. Nodes of the body give `refused` |
| Inlines | An Inline can be moved and removed. The nodes of its content belong to its file and give `refused` |
| Removed nodes | The last 32 nodes that a session removed can come back with `insert` and `node`, with their handle, their values, the DEF names that are still free and their ROUTEs |

The final `update.status` holds one object per edit in `edits`, and `ops` as for `update.submit`:

| Member of `edits[i]` | Content |
|---|---|
| `into`, `field` | Where the nodes went, for `insert` and `move`. Absent for the root nodes |
| `nodes` | `[{h, type}]`, the root nodes of the text |
| `names` | The text's DEF names with their handles, at most 1,024 in a status, then `more: true` |
| `local` | Those of the names that the scene did not take |
| `removed` | `{h, type}` when `remove` took the node out of the scene. Without it the node still stands somewhere |

| When | What is checked |
|---|---|
| On receipt | The text, the members, the addresses, the role's rights and the limits. When no other request waits, also whether the edits fit the scene |
| At the tick | Rights and addresses again, then the ops, then the edits. Any failure gives `failed` with `effects: "none"` |

In the tick the edits come first, then stored values, then `send` events. The error's `list` says
whether `op` counts in `edits` or in `ops`.

## Pictures and clicks

`view.render` draws the scene as it stands between two ticks, and `pointer.click` presses and releases
the pointer in it. Looking changes nothing. A press that no sensor takes reaches the host's navigation,
when it has any, as the user's would. Both take the same view and size, so
a position read off a picture is the position to click.

| Param | Rule |
|---|---|
| `view` | Where to look from, as one of: `viewpoint`, a DEF name, description, number from 1 or handle; `frame`, a node to back away from until it fills the view; `whole: true`, the same for the whole scene; `from` and `to`, two points in world coordinates (`to` is `[0, 0, 0]` when absent). Without `view`, the viewer's own view |
| `width`, `height` | Pixels, 1 to `maxPictureSide`; 640 by 480 when absent |

| Member of the `view.render` result | Content |
|---|---|
| `world`, `tick`, `time` | When it was drawn |
| `width`, `height`, `png` | The picture, a PNG in base64. One that does not fit in a message gives `resource_limit` |
| `viewpoint` | The handle of the Viewpoint whose view it is |
| `shapes`, `inView`, `coverage` | Shapes the scene draws, those in view, and the share of pixels that show one, 0 to 1 |
| `empty` | Only when nothing shows: sentences that say why, those of [`x3d render`](subsystems/cli-suite.md#pictures) |
| `warnings` | Such as a texture that did not load. Below the editor role only how many there are |

| Param of `pointer.click` | Rule |
|---|---|
| `at` | A node to press where it shows, by the rules of [`click`](subsystems/cli-suite.md#clicks) in a scenario |
| `x`, `y` | Instead of `at`, a position in the picture: `0, 0` is its top left corner and `1, 1` the bottom right |
| `to` | `[x, y]`: drags to this position over ten ticks before the release |

A click waits in the queue of `update.submit` and answers like it. The tick after the wait presses, the
next one releases (after the drag, with `to`), and no other request runs in between. Until the release the
scene sees the click's pointer and not the host's, and then the host's again. The `processed` status has `pressTick`, the tick of the press, `tick`, that of the release, and `click`:

| Member of `click` | Content |
|---|---|
| `at` | The position `[x, y]` that was pressed |
| `hit`, `point`, `node` | Whether the press met a shape, where in world coordinates, and the Shape |
| `sensors` | `[{h, type, def?}]`, the sensors that took the press, those that the role sees. Empty when there are none |
| `anchor` | The Anchor that took it |

A click by name that cannot reach its node gives `failed` with `not_clickable`, and nothing is pressed.
The message says why, and `data.blocker` is the handle of the node in the way. Any click gives it while the
host's own pointer is pressed.

## Notifications

| Notification | Params | Sent |
|---|---|---|
| `update.status` | above | per state change |
| `events.frame` | `{world, tick, time, changes: [{sub, h, field, value or error}]}` | once per tick with changes, after the tick settles (Script `eventsProcessed` output included) |
| `events.structure` | `{sub, world, tick, parents?, roots?, routes?, resync?}` | once per tick with a [change of the structure](#structure) |
| `events.overflow` | `{sub, fromTick, toTick}` | before the next frame, after `every` frames were dropped |
| `events.lost` | `{sub, at, h, reason}` | when a selection ends: `deleted` or `faulted`. For a structure subscription only `faulted`, without `at` and `h` |

| Rule | Detail |
|---|---|
| Selectable fields | inputOutput and outputOnly |
| `latest` | The field's value at the end of the tick; several writes collapse to the last |
| `every` | Each delivered write, in delivery order |
| Ordering | The subscribe response precedes the first frame with the subscription; the `accepted` response precedes every status; no frame after the unsubscribe response carries the subscription; in one tick `events.structure` comes first, then the frame, then the `processed` status |
| Frame size | A frame never exceeds the soft cap by itself. Past it, `every` changes drop with `events.overflow` and a `latest` change carries `error` `resource_limit` (`data.limit` `softOutgoingBytes`) in place of its value; read the field instead. |
| Back-pressure | Over the soft cap, `latest` selections coalesce and `every` frames drop with `events.overflow`. Responses and other notifications are never dropped: one that cannot be queued under the hard cap closes the connection with code 4008. A peer whose unserviced messages exceed `maxInboundBytes` is also closed with 4008. |
| Faults | A faulted tick sends no frame; every selection ends with `events.lost {reason: "faulted"}`, queued submissions are cancelled, and later `update.submit`, `pointer.click` and `events.subscribe` get `faulted`. |

## Roles and policy

| Role | Sees | Writes |
|---|---|---|
| `observer` | The policy's exposed surface | Nothing |
| `operator` | The exposed surface | Exposed inputOutput and inputOnly fields |
| `editor` | The whole graph | Any such field but the denylist and what leads to it. The structure, with `structure: "editor"` in the policy |
| `admin` | The whole graph | Also the denylist. The structure, with any `structure` in the policy |

`view.render` needs the role that the policy's `picture` names, and `pointer.click` the one that
`pointer` names; both are `editor` when absent. A picture shows the whole scene, also what the policy
does not expose. A click does what the author made a visitor's press do, which may change fields that
the role cannot write. In both, a node that the role does not see is left out of the answer.

The **denylist** keeps these below `admin`: every `url` field and every field whose name ends
in `Url` (the Background `frontUrl` … `bottomUrl`); `load` on a node that has such a field
(Inline); every field of MicrophoneSource; `streamIdentifier` of the stream nodes; every field of Script, ShaderProgram, ShaderPart, PackagedShader, ComposedShader and
ProgramShader; `address`, `port`,
`multicastRelayHost`, `multicastRelayPort` and `networkMode` of EspduTransform, ReceiverPdu,
SignalPdu, TransmitterPdu and DISEntityManager.

An editor may also not write a field from which ROUTEs lead to a url, `load`, microphone,
stream or DIS field of that list. The check follows ROUTEs through the nodes on the way, from
the input of a sequencer or filter to its outputs, and ends at Scripts and shaders. What a Script does
with an input is its author's choice. It runs at admission and again at preflight.

For an editor the structure has these bounds:

| An editor may not | Detail |
|---|---|
| Bring in code or a connection | Text with a Script or shader node, Inline, InlineGeometry, a DIS node, MicrophoneSource, StreamAudioSource, StreamAudioDestination or an EXTERNPROTO, also inside a PROTO or in a value it does not use |
| Bring in a url | Text with a url that is not empty, unless the policy's `urls` allow it |
| Wire one up | A new or removed ROUTE that ends at a field of the denylist or leads on to one. A ROUTE to a Script's input is allowed |
| Change what code holds | The node fields of Script and shader nodes and of the audio stream nodes |

An editor may move, remove and put back all nodes, those with code too. An editor may also add
sensors, KeySensor among them, whose output it can then watch.

The policy's `urls` let an editor give ImageTexture, ImageCubeMapTexture, ImageTexture3D,
MovieTexture, AudioClip, BufferAudioSource and Background a url that starts with one of the entries,
in text and with `update.submit`. An entry is `"data:"` or a url that ends in `/`. A relative url
counts as what it resolves to. A url with `..`, or with a `.`, `/` or `\` written as `%XX`, is
refused. ROUTEs into a url field stay with `admin`.

A field that an `expose` rule lists is not checked: exposing a field grants its authored
behaviour, and a write may run ROUTEs, Scripts and Systems that change other state.

The policy file is JSON; unknown members are errors.

```json
{
  "tokens": {"s3cret-op": "operator", "s3cret-view": "observer"},
  "stdio": "operator",
  "origins": ["https://console.example"],
  "hosts": ["localhost", "127.0.0.1"],
  "structure": "editor",
  "picture": "observer",
  "pointer": "operator",
  "urls": ["data:", "https://assets.example/scene/"],
  "expose": [
    {"at": "Lamp", "fields": ["intensity", "on"], "ranges": {"intensity": [0, 1]},
     "labels": {"intensity": "Key light"}},
    {"type": "Transform", "fields": ["translation"]}
  ]
}
```

`structure` is `"editor"` or `"admin"`, the lowest role that may use `update.structure`. Without it
nobody may. `picture` is any role, and `pointer` any role from `operator` up.

An `expose` rule selects nodes and lists their fields.

| Key | Meaning |
|---|---|
| `at` | One node, by DEF name or root path |
| `type` | Every node of a type |
| fields | Canonical names (`intensity`, not `set_intensity`), or `"*"` for all |
| `ranges` | Bounds each numeric component of writes. When several matching rules bound one field, a write must lie in every range; `scene.describe` reports their intersection |

The server refuses to start when a rule names a node type that does not exist, a node the
scene does not hold, or a field the selected nodes do not have. It does not check a node inside
an Inline, which may load later.

An `at` rule stays with the node it named when the server started, also when nodes are added
before it or its name goes to another node. Once that node has left the scene, a root path
exposes nothing, and a DEF name exposes the next node to have it.

## Errors

| Code | `data.kind` | When |
|---|---|---|
| -32700, -32600, -32601, -32602, -32603 | — | Parse error; bad request or batch; unknown method; bad params, address or cursor, or an unknown member in a submission; internal |
| -32002 | `not_initialized` | A request before `session.hello` |
| -32010 | `auth_failed` | Missing or unknown token |
| -32011 | `version_mismatch` | No common protocol version |
| -32012 | `denied` | Role, exposure, capability or denylist; a hidden field, or a hidden node in a value |
| -32013 | `not_found` | No such node, field, handle or subscription, or a node that this role does not see. When a name is close to one that is there, the message gives that one |
| -32014 | `stale_handle` | The node was deleted, or the handle came from another connection |
| -32015 | `invalid_value` | Type, shape, integer, float range, enum token or range violation (`pointer`, `range`, `tokens`) |
| -32016 | `type_mismatch` | An MF op on an SF field |
| -32017 | `access` | A write to anything but a non-node inputOutput field, a `send` to anything but a non-node inputOnly field, or either to a field a Script declares; a read or subscription of an inputOnly field |
| -32018 | `index_out_of_range` | An MF index at admission or preflight |
| -32019 | `containment_cycle` | An edit would put a node inside itself |
| -32020 | `invalid_route` | Fields that no ROUTE can join, or no such ROUTE to remove |
| -32021 | `cancelled` | A queued submission cancelled |
| -32022 | `resource_limit` | A budget; `data.limit` names it |
| -32023 | `invalid_scene_text` | The text of an insert; `data.problems` lists at most 50 as `{line?, message}`, then `more: true` |
| -32024 | `faulted` | The world faulted after a partial failure |
| -32025 | `placement_changed` | The node does not stand where the edit says; `data.reason` is `node_left`, `not_there` or `several_places` |
| -32026 | `occupied` | A field for one node that holds one: remove that first |
| -32027 | `refused` | The scene's rules do not allow the edit, such as a node type that the field does not take, a PROTO body or the content of an Inline |
| -32028 | `not_clickable` | A click by name that cannot reach its node (`data.blocker`), or a click while the user holds the button |

The `kind` is stable; the `message` is for people and may change. Submission errors carry `data.op`,
the index of the failing op or edit, and for `update.structure`
also `data.list` and, when an edit named the field of a place that refused it, `data.field`. Subscription errors carry `data.select`.

## Limits

| Limit | Scope | Default |
|---|---|---|
| `maxMessageBytes` | any message | 1 MiB |
| `maxQueuedSubmits` | per session | 16 |
| `maxQueuedSubmitBytes` | per session | 4 MiB |
| `maxOps` | per submission | 1024 |
| `maxSelectedFields` | per session, and per read | 512 |
| `scene.read` reply, `initial` values | per reply: a field whose value would carry it past `maxMessageBytes` gets `resource_limit`. Ask for large fields a few at a time: after several that did not fit, only values up to 4 KiB are tried | `maxMessageBytes` |
| field growth | per field: `append` cannot grow a value past what a `scene.read` reply carries | `maxMessageBytes` |
| sessions | per server | 16 |
| requests handled | per session and turn: sessions take turns, one request each, so a client that sends many waits for its own answers and does not delay the others or the tick | in order |
| outgoing queue | per session | 4 MiB soft, 16 MiB hard |
| before hello | per connection | 64 KiB, 5 s |
| `maxEdits` | per `update.structure` | 64 |
| `maxEditTextBytes` | per `update.structure`, all texts together | 256 KiB |
| `maxEditNodes` | per `update.structure`, new nodes with PROTO instances expanded | 2,000 |
| `maxEditPlacements` | per `update.structure`: a node counts once for each way down to it | 20,000 |
| `nesting` | nodes inside nodes | 1,000 |
| `maxClientNodes`, `maxClientBytes`, `maxClientRoutes`, `maxClientPlacements` | per server: what all clients have added and is still there | 50,000; 64 MiB of field data; 4,096; 100,000 |
| `maxPictureSide` | width and height of a picture | 1024 |
| `queryPageMax` | per page of `scene.query`, `scene.tree` and `scene.routes` | 500 |

## Not in 0.2

Subscriptions to inputOnly fields, values of PROTO interface fields, edits inside PROTO bodies and
Inline content, world loads, reconnect and outcome recovery, clock control and log
streaming. Each waits on a runtime primitive or a design decision
([ADR-0094](../explanation/decisions/0094-x3drc-control-protocol.md)).

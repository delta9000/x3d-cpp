---
title: Write an X3DRC policy
summary: Give clients tokens and roles, expose the nodes and fields they may see and write, bound values, let editors change the structure, and allow browser origins.
tags: [how-to, x3drc, policy, security]
updated: 2026-12-25
related:
  - ../reference/x3drc.md
  - x3drc-serve-a-scene.md
  - ../explanation/x3drc.md
---

# Write an X3DRC policy

The policy file decides who may connect, with which role, and what observers and operators
see and write. The server reads it at start (`x3drc-serve --policy FILE`, or
`Policy::load` in your own host). The full rules are in
[Roles and policy](../reference/x3drc.md#roles-and-policy).

## 1. Hand out tokens

Map each secret to one role. A client sends its token in `session.hello` (or in a WebSocket
`Authorization: Bearer` header); the role comes from the server, never from the client.

```json
{
  "tokens": {
    "kiosk-7f3a": "observer",
    "console-91c2": "operator",
    "author-0b5e": "editor"
  }
}
```

| Role | Sees | Writes |
|---|---|---|
| `observer` | Exposed fields | Nothing |
| `operator` | Exposed fields | Exposed inputOutput and inputOnly fields |
| `editor` | Every node | Any such field except the denylist and fields whose ROUTEs lead to it. The structure, [if you allow it](#4-let-editors-change-the-structure) |
| `admin` | Every node | Also the denylist (`url` fields, Script and shader fields, microphones, audio streams, DIS endpoints), and any ROUTE or new node |

Give out the lowest role that does the job. An editor or admin token reaches the whole graph.

## 2. Expose what observers and operators need

Each `expose` rule names one node (`at`: a DEF name or a root path such as `/roots/2`) or every
node of a `type`, and lists field names, or `"*"` for all of them.

```json
{
  "expose": [
    {"at": "Lamp", "fields": ["intensity", "color", "on"]},
    {"type": "Transform", "fields": ["translation"]},
    {"at": "Dashboard", "fields": ["*"]}
  ]
}
```

A rule with `at` stays with the node it named when the server started. A `type` rule matches that node type exactly, not types derived from it. Name fields by their
canonical name (`translation`, not `set_translation`). A node that no
rule names does not exist for an observer or operator: queries skip it and addresses to it
get `not_found`, the same as a name that does not exist.

Exposing a field also grants what the scene does with it. A write to an exposed field runs
the ROUTEs, Scripts and Systems behind it, which may change fields you did not expose.

## 3. Bound and label values

`ranges` bounds every numeric component of a write to that field; `labels` gives the field a
display name. Both show in `scene.describe`, and the browser console uses the label. This is one
rule of the `expose` list:

```json
{"at": "Lamp", "fields": ["intensity", "color"],
 "ranges": {"intensity": [0, 1], "color": [0, 1]},
 "labels": {"intensity": "Key light"}}
```

A write outside a range fails at admission with `invalid_value` and changes nothing. When a
`type` rule and an `at` rule both bound the same field, a write must satisfy both.

## 4. Let editors change the structure

By default nobody can add or remove nodes. `structure` names the lowest role that can:

```json
{
  "tokens": {"author-0b5e": "editor"},
  "structure": "editor",
  "urls": ["data:", "https://assets.example.com/scene/"]
}
```

An editor can then [insert, move and remove nodes and ROUTEs](x3drc-edit-a-scene.md), and delete anything in the scene. Text
with a Script, a shader, an Inline, a network node or a url is refused, so an editor cannot bring in
code or make the host fetch something. `urls` opens this for images, movies and sounds that start
with one of the entries; leave it out when the scene needs none. Name a folder that holds only what
an editor may show, since the host fetches with its own access. The exact rules are in
[Roles and policy](../reference/x3drc.md#roles-and-policy).

## 5. Give pictures and clicks to other roles

Only editors and admins may ask for a [picture or click in the scene](../reference/x3drc.md#pictures-and-clicks).
`picture` and `pointer` name a lower role:

```json
{"picture": "observer", "pointer": "operator"}
```

A picture shows the whole scene, also nodes that no `expose` rule names. A click does whatever the
author's sensors do, also to fields that the role may not write. Leave both out when the policy is
there to hide or protect something in view.

## 6. Allow browsers and host names

A WebSocket upgrade with an `Origin` header is refused unless the origin is listed. The
console page that `x3drc-serve --console` serves is always allowed for its own origin.

```json
{
  "origins": ["https://console.example.com"],
  "hosts": ["scene.example.com", "localhost", "127.0.0.1"]
}
```

`hosts` lists the `Host` names the server answers to, in any letter case. Without it, only `localhost`,
`127.0.0.1`, `::1` and the bound address are accepted, which keeps DNS-rebinding pages out.
Set it when a proxy or another name sits in front.

## 7. Set the stdio role

A stdio session has no token. `"stdio": "observer"` sets its role; `--stdio-role` on the
command line overrides it. The default is `operator`.

## Check the policy

Start the server; a policy error stops it with the file and the reason, for example
`policy.json: policy: expose[1] needs exactly one of at and type`. Unknown members are errors, and so are
an unknown node type, an `at` the scene does not hold, and a field name the node does not have
(`policy expose.at 'Lamp': PointLight has no field intensty`), so typos fail loudly. Then connect with each token and describe a node:

```python
from x3drc.client import Client
with Client.websocket("ws://127.0.0.1:8765/x3drc", token="kiosk-7f3a") as c:
    print(c.session["role"], [f["name"] for f in c.describe("Lamp")["fields"]])
```

## Related

- [Roles and policy](../reference/x3drc.md#roles-and-policy)
- [Serve a scene over X3DRC](x3drc-serve-a-scene.md)
- [Why X3DRC: security model](../explanation/x3drc.md#security-model)

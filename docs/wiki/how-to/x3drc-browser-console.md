---
title: Use the browser console
summary: Serve the X3DRC browser console with x3drc-serve, browse nodes, watch field values live, edit writable fields, and add and remove nodes.
tags: [how-to, x3drc, console, browser]
updated: 2026-12-25
related:
  - x3drc-serve-a-scene.md
  - x3drc-write-a-policy.md
  - ../reference/x3drc-serve.md
---

# Use the browser console

The console is one HTML page, `adapters/x3drc/console/index.html`, that speaks X3DRC from the
browser. It lists nodes, shows a node's fields with live values, and submits edits.

## 1. Serve it with the scene

```sh
build/x3drc-serve scene.x3d --policy policy.json --listen 127.0.0.1:8765 \
  --console adapters/x3drc/console/index.html
```

```text
x3drc-serve: listening on ws://127.0.0.1:8765/x3drc
x3drc-serve: console at http://127.0.0.1:8765/
```

An install holds both: run `bin/x3drc-serve` with
`--console <prefix>/share/x3d_cpp/x3drc-console.html`.

The page is served with a restrictive content security policy, and its own origin may open a
WebSocket without being listed in the policy.

## 2. Connect

Open `http://127.0.0.1:8765/`. The server URL is filled in; enter a token from the policy and
press **Connect**. The log shows the role the token gave.

## 3. Browse and watch

| Action | Result |
|---|---|
| Connect as an editor or admin | Shows the scene as a tree. ▸ opens a node. The tree follows changes by anyone |
| Connect as an observer or operator, or press **Refresh** | Lists every node the role can see |
| Type a node type in the filter, then Enter | Lists only that type, for example `Transform` |
| Click a node | Shows its fields with current values and subscribes to them; values update every tick while it stays selected. An editor also sees the ROUTEs at the node. Another click lets go of it |
| Hover a field name | Shows its type, access, range and enum tokens |

Fields show `write`, `read` or their access type in the last column. A field with a policy
label shows the label and the field name.

## 4. Edit a value

Double-click a writable value, type a new one as JSON (`0.4`, `[1, 0.5, 0.2]`, `"EXPONENTIAL"`,
`true`), and press Enter; Escape cancels. For an inputOnly field such as `set_bind`, double-click its `—` to send it an event. The log shows the submission's outcome, and an
admission error such as a range violation appears there instead of a change.

## 5. Add and remove nodes

With a policy that has [`structure`](x3drc-write-a-policy.md#4-let-editors-change-the-structure), an
editor sees these controls:

| Action | Result |
|---|---|
| **Insert…** | Opens a box for X3D text. **Insert** puts the nodes into the selected node, or among the root nodes when none is selected |
| **Remove** | Takes the selected node out of the scene. In a scene that shows it in several places, out of the place you clicked |
| **Put back** | Puts the node you removed last where it stood |

The log shows the outcome, with line numbers when the text has a problem. The console does not save the
scene or add ROUTEs: use the [Python client](x3drc-edit-a-scene.md) for those.

## Use the console from another origin

To host the page elsewhere, add that origin to the policy's `origins` and, if the server is
reached by another name, that name to `hosts`
([Write an X3DRC policy](x3drc-write-a-policy.md#5-allow-browsers-and-host-names)).

## Related

- [Serve a scene over X3DRC](x3drc-serve-a-scene.md)
- [Write an X3DRC policy](x3drc-write-a-policy.md)
- [x3drc-serve reference](../reference/x3drc-serve.md)

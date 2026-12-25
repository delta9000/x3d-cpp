---
title: "ADR-0126: A running session is walked and edited through the C ABI"
summary: The C ABI can add, move and remove nodes and ROUTEs in a running scene through existing runtime calls.
tags: [adr, c-api, sdk, authoring]
updated: 2026-12-24
related:
  - 0074-sai-adopt-session.md
  - 0098-retire-sai-sdk.md
  - 0122-api-roles.md
  - ../../reference/c-api/index.md
---

# ADR-0126: A running session is walked and edited through the C ABI

## Status

Accepted (C ABI 6.6)

## Context

The C header describes a scene twice. An `x3d_doc` can be walked, edited
structurally and read as text. An `x3d_session` reads and writes typed
values, and has no child enumeration, no node creation, no slot edits and no
ROUTE edits. SFNode, MFNode and SFImage values return `X3D_ERR_UNSUPPORTED`.

The runtime does all of this for C++ callers and for Scripts:
`X3DExecutionContext::writeField` with node values, `addRoute`, `removeRoute`,
`addRootNode`, `removeRootNode`, and node creation from text through the
session's scene factory. [ADR-0122](0122-api-roles.md) rule 1 requires a C
entry point or a listing as C++ only, and live edits have neither.

Hosts need it.

| Host | Use |
|---|---|
| CAVE host | Authors and edits content in a running world from the host application. The retired SAI SDK served this ([ADR-0074](0074-sai-adopt-session.md), [ADR-0098](0098-retire-sai-sdk.md)). |
| Browser editor | Applies an edit by writing the document, parsing it again and making a new session, which resets every animation and the view. |
| Any renderer | Updates a `PixelTexture` image from host pixels. |

Two narrower answers were considered.

| Alternative | Why not |
|---|---|
| List live edits as C++ only | Out-of-tree hosts use the C ABI alone, so the capability would exist only for in-tree tools. |
| Route hosts through X3DRC or an injected Script | An in-process host would serialize JSON to itself, and Script edits depend on a linked engine and `directOutput`. |

## Decision

The C ABI reaches live scene edits. Each entry point marshals one
`RuntimeSession` edit (`childNodes`, `createNodes`, `insertNode`,
`removeNode`, `editScene`, `addRoute`, `removeRoute`), built on existing runtime
operations, and adds no scene rule to the adapter.

| Capability | C entry | Runtime call |
|---|---|---|
| Walk | `x3d_session_child_count`, `x3d_session_child_at` over a node field or the roots | Reflected, author and PROTO interface node fields |
| Create | `x3d_session_create_nodes` parses X3D text (any encoding) into detached nodes; the text's PROTO interfaces, ROUTEs and author fields join the session, and its DEF names stay local to it | `codec::parseSceneText`, the parser behind `createX3DFromString` |
| Place and remove | `x3d_session_insert`, `x3d_session_remove` on a node slot or the roots | `writeField` with node values, `addRootNode`, `removeRootNode` |
| Several edits at once | `x3d_session_edit` takes all of a list of edits or none, and moves nodes without taking them out of the scene | `SceneStage`: list writes checked by the rules of a single edit, committed together |
| Save | `x3d_session_write` gives the running scene, or a node of it, as text | `writeScene`, which X3DRC `scene.export` uses too |
| ROUTEs | `x3d_session_add_route`, `x3d_session_remove_route` | `routeEndpoint` (the SAI `addRoute` rules), `addRoute`, `removeRoute` |
| Images | `X3D_SFIMAGE` and `X3D_MFIMAGE` cross `x3d_session_get_field`, `set_field` and `post_event` as `x3d_image` elements | `writeField` |

Further rules:

1. Nodes are created from text and not field by field. One call builds a
   subtree, and the parser's limits, validation and the scene's declared
   profile apply to host content as they do to files and Scripts.
2. A created node gets an ordinary `x3d_node` handle. Until it is placed, its
   handle reports `X3D_ERR_DETACHED` to every call but `x3d_session_insert` and
   `x3d_session_edit`.
3. An edit changes the scene when it is made, so a refusal is reported by the
   call that asked. Derived state settles at the next tick, and the delta that
   follows it carries the added and removed placements.
4. The document edit calls stay. `x3d_doc_child_at` and `x3d_session_child_at` share
   argument order and index rules, and `x3d_doc_insert` and
   `x3d_session_insert` likewise.
5. Session edits are not written back to a document. `x3d_session_write` gives
   the running scene as text, which a host saves or loads as an `x3d_doc`.
6. A list of edits is staged between ticks. The node lists are written and
   checked in turn, and put back when one is refused; nodes attach, detach and
   send events only once the whole list has passed. A move made of a removal and
   an insertion would restart clocks and unbind viewpoints, and an insertion
   followed by a removal passes through a scene in which the node stands twice.

## Consequences

**Positive:**

- A host adds, moves and removes content in a running world without a reload.
- Every host-facing runtime capability is C-reachable or listed as C++ only.
- Host content passes the same parser limits as scene files.

**Trade-offs / costs:**

- About eight functions join the header, the export map and the bindings.
- Text is the only way to make a node, so a host formats a string to add one.
- An editor that both previews and saves keeps a document and a session and
  applies each edit to both.

## Related

- [ADR-0122: The C++ runtime is canonical and the C ABI is the host boundary](0122-api-roles.md)
- [ADR-0098: Retire the sai/ SDK](0098-retire-sai-sdk.md)
- [C API](../../reference/c-api/index.md#c-sdk-features-without-a-c-entry-point)

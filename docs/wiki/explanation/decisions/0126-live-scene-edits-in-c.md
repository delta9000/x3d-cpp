---
title: "ADR-0126: A running session is walked and edited through the C ABI"
summary: "Sessions gain child enumeration, node creation from text, slot insert and remove, ROUTE edits and image values, each marshalling a runtime call that already exists."
tags: [adr, c-api, sdk, authoring]
updated: 2026-12-16
related:
  - 0074-sai-adopt-session.md
  - 0098-retire-sai-sdk.md
  - 0122-api-roles.md
  - ../../reference/c-api/index.md
---

# ADR-0126: A running session is walked and edited through the C ABI

## Status

Accepted. The entry points below are not in the header yet.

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

The C ABI reaches live scene edits. Each entry point marshals one existing
runtime operation, queued for the next tick like `x3d_session_set_field`, and
adds no scene rule to the adapter.

| Capability | C entry | Runtime call |
|---|---|---|
| Walk | `x3d_session_child_count`, `x3d_session_child` over a node field or the roots | Reflected node fields |
| Create | `x3d_session_create_nodes` parses X3D text (any encoding) into detached nodes, resolving PROTO and DEF names against the session's scene | The Script scene factory (`createX3DFromString`) |
| Place and remove | `x3d_session_insert`, `x3d_session_remove` on a node slot or the roots | `writeField` with node values, `addRootNode`, `removeRootNode` |
| ROUTEs | `x3d_session_add_route`, `x3d_session_remove_route` | `addRoute`, `removeRoute` |
| Images | `X3D_SFIMAGE` and `X3D_MFIMAGE` cross `x3d_session_get_field`, `set_field` and `post_event` | `writeField` |

Further rules:

1. Nodes are created from text and not field by field. One call builds a
   subtree, and the parser's limits and validation apply to host content as
   they do to files.
2. A created node gets an ordinary `x3d_node` handle. Until it is placed, its
   handle reports `X3D_ERR_DETACHED` to calls that need a scene position.
3. Edits take effect in the next tick and arrive in the delta that follows it
   as added and removed placements.
4. The document edit calls stay. `x3d_doc_child` and `x3d_session_child` share
   argument order and index rules, and `x3d_doc_insert` and
   `x3d_session_insert` likewise.
5. Session edits are not written back to a document. A host that saves its
   edits makes them on an `x3d_doc`.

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

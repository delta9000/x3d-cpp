---
title: "ADR-0017: OBJ/glTF Ingestion via Parse-Time Inline Expansion"
summary: Foreign assets become X3D scenes and join the parent through Inline, which keeps its own DEF namespace.
tags: [adr, inline-expansion, ingestion, obj, gltf, parse-time]
updated: 2026-12-23
related:
  - 0051-runtime-inline-expansion.md
  - 0078-mesh-import-in-the-sdk.md
  - 0001-ext-firewall.md
  - ../architecture.md
  - ../../reference/subsystems/inline-expand.md
  - ../../reference/subsystems/asset-import.md
---

# ADR-0017: OBJ/glTF Ingestion via Parse-Time Inline Expansion

## Status

Accepted (2026-06-19) for parse-time expansion.
[ADR-0051](0051-runtime-inline-expansion.md) governs loading at run time, and
[ADR-0078](0078-mesh-import-in-the-sdk.md) defines the importer.

## Context

Scenes combine X3D files with models in other formats. Three designs were
considered.

| Design | Result |
|---|---|
| Teach the Inline loader every format | Puts format parsers inside `parseDocument` |
| Merge imported nodes into the parent | Loses namespace isolation, so DEF names collide |
| Convert to an X3D scene, then compose with `Inline` | Keeps converters separate, and also makes ordinary `Inline` work |

## Decision

- After PROTO expansion, `parseDocument` calls `expandInlines` with the host's
  `InlineResolver`. The loaded scene hangs off the authored Inline node in
  `Scene::expandedInlineScenes`, and writers still emit the Inline and its url.
- Child ROUTEs resolve among the child's DEF names. A parent reaches a child
  node only through IMPORT and EXPORT.
- An importer produces an ordinary X3D scene and knows nothing about Inline.
- A format with a hierarchy or materials enters as a scene. A single binary mesh
  can enter as an `ExternalGeometry` leaf
  ([ADR-0001](0001-ext-firewall.md)).

## Consequences

**Positive:**

- Two assets that both define `RedMaterial` do not collide.
- Animation inside an inlined asset runs.
- A new format is a new importer and leaves expansion alone.

**Trade-offs / costs:**

- The host chooses the resolver, so loading a model by url needs one that
  imports it. `meshInlineResolver` does this for mesh files.

## Related

- [Architecture](../architecture.md)
- [Inline expansion](../../reference/subsystems/inline-expand.md)
- [Mesh import](../../reference/subsystems/asset-import.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-19-inline-expansion-design.md)

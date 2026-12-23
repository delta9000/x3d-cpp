---
title: "ADR-0045: Shared Mesh Storage — Make GeomId's Instancing Contract Structural"
summary: Placements of the same geometry share one immutable mesh, built once.
tags: [adr, extract, performance, instancing, memory, render-feed]
updated: 2026-12-23
related:
  - ../../reference/subsystems/extract-deltas.md
  - ../../reference/subsystems/extract.md
  - 0018-cave-cross-process-delta-contract.md
  - 0037-graph-walk-traversal-budget.md
---

# ADR-0045: Shared Mesh Storage — Make GeomId's Instancing Contract Structural

## Status

Accepted

## Context

A geometry node used in many places has one identity, `GeomId`, so a renderer
uploads it once. Extraction did not benefit: each `RenderItem` held its own
`MeshData`, built again for every placement. One 19,602-triangle face set used 200
times cost 200 builds, 494 MiB and about 1.1 s.

## Decision

`RenderItem::mesh` is a `MeshRef`, a `std::shared_ptr<const MeshData>`.

- **Shared.** Every placement of one geometry points at one mesh.
- **Immutable.** A change builds a new mesh and raises `GeomId::contentVersion`,
  which renderers already use to replace a buffer.
- **Never null.** Items without a mesh point at a shared empty one.

**Cache key.** Extraction applies the Appearance's `TextureTransform` to the
texture coordinates, so one geometry under two transforms has two meshes.
`MeshCache` therefore keeps the plain mesh per geometry node and a second map per
geometry node and transform. Transform values are compared field by field, because
struct padding is indeterminate.

**Lifetime.** `fullSnapshot()` clears the cache. `delta()` drops a geometry's
meshes when its content changes, before anything can read them.

Separate nodes with equal content, such as PROTO instances, also share a mesh
([geometry content identity](../../reference/subsystems/extract-deltas.md#geometry-content-identity)).

## Consequences

The same scene, before and after:

| | Before | After |
|---|---|---|
| Mesh builds | 200 | 1 |
| Mesh memory | 494 MiB | 2.5 MiB |
| `fullSnapshot()` | 1,085 ms | 8.7 ms |

- Consumers write `item.mesh->positions` instead of `item.mesh.positions`.
- `MaterialDesc` is still copied per placement. It is small, and decoded textures
  are shared.

## Alternatives rejected

- **Mesh handles and separate resource tables in the delta.** A larger change to
  the contract, and not needed to remove the copies.

## Related

- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0018: Cross-process deltas](0018-cave-cross-process-delta-contract.md)
- [ADR-0037: Traversal budget](0037-graph-walk-traversal-budget.md)

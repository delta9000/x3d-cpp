---
title: "ADR-0015: Extraction as Pull over an Incremental Dirty Set"
summary: A renderer pulls one delta after each tick. Each placement is identified by its full path from the root, and geometry is identified by node.
tags: [adr, extraction, pull, dirty-set, per-path, render-item]
updated: 2026-12-23
related:
  - ../../reference/subsystems/extract-deltas.md
  - ../architecture.md
  - ../../reference/subsystems/extract.md
  - ../../reference/subsystems/dirty-bounds-transform.md
---

# ADR-0015: Extraction as Pull over an Incremental Dirty Set

## Status

Accepted (2026-06-20). Amended 2026-12-06: a skipped tick produces a
replacement delta, and a node listed twice under one parent is one placement.

## Context

The extraction layer turns the scene into data a renderer can draw. Two
questions shape its API.

**Who starts the transfer?** If the runtime pushed changes to a renderer it
would have to know that renderer. A host that pulls keeps its own schedule, and
several consumers can read one runtime.

**What is one drawable?** `USE` puts one Shape under several Transforms. An
identity taken from the node gives all of them a single world transform.

## Decision

1. The host calls `SceneExtractor::fullSnapshot()` once and `delta()` after each
   tick. The runtime never calls the renderer.
2. A `RenderItem` is identified by the path of nodes from the root to the
   Shape. Its world transform is accumulated along that path.
   `X3DExecutionContext::worldTransform()` answers for the first path only and
   is not used for items.
3. Geometry is identified by `GeomId`, the geometry node and a content version,
   so a renderer uploads a shared mesh once. The version changes only when mesh
   content changes. Moving or scaling a parent does not count.
4. Separate indexes record which items depend on a transform, a geometry node
   and a material node, so a change reaches only its own items.

## Consequences

**Positive:**

- The core has no renderer dependency, and the same feed serves every host.
- A transform change costs work in proportion to the items below it.
- The first frame and later additions use the same code in a renderer.

**Trade-offs / costs:**

- A host must take a delta after every tick. If it misses one, the next delta
  replaces the whole published set
  ([replacement deltas](../../reference/subsystems/extract-deltas.md#replacement-deltas)).
- Each path costs memory in proportion to its depth.
- The view matrix still uses the first path to a shared Viewpoint.

## Related

- [Architecture](../architecture.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [Deltas and identity](../../reference/subsystems/extract-deltas.md#placement-identity)
- [Dirty tracking, transforms and bounds](../../reference/subsystems/dirty-bounds-transform.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-14-m25-extraction-poc-renderer-design.md)

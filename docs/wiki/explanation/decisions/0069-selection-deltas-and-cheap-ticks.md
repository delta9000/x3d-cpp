---
title: "ADR-0069: Selection deltas and cheap ticks"
summary: A Switch or LOD change updates only the placements it affects, and moving a parent no longer recomputes unchanged children.
tags: [adr, runtime, extraction, performance]
updated: 2026-12-23
related:
  - ../../reference/native-host-contract.md
  - ../../reference/subsystems/extract.md
  - ../../reference/subsystems/dirty-bounds-transform.md
---

# ADR-0069: Selection deltas and cheap ticks

## Status

Accepted

## Context

Changing `Switch.whichChoice` or crossing an LOD distance removed and re-added
every placement in the scene. Separately, one animated ancestor of 8,032 Transforms
cost about 32 ms per tick, because each descendant rebuilt its unchanged local
matrix and its bounds.

## Decision

**Selection changes are differences.** `delta()` reports only the placements that
appeared or disappeared, and the others keep their ids and meshes. Apply removals
before additions, and read the delta after every tick.

**Only the changed branches are walked.** The whole active scene is walked instead
when an effect can cross branches:

- a LocalFog in a changed branch;
- a RenderedTexture, ClipPlane, layout node, H-Anim node or DIS PDU visual anywhere
  in the scene;
- an exhausted walk budget, or geometry dropped for its size.

`MeshBuildOptions::scopedSelectionRefresh = false` always walks everything, and
tests compare the two.

**Meshes of hidden branches are kept.** A branch that returns unedited has the same
`GeomId` and mesh. An edit to a hidden geometry drops its mesh.

**Light changes are compared by value**, so `lightsChanged` is set only when a light
really changed.

**Motion costs less.** Local matrices are stored and recomputed only when their
fields change. Moving a node updates its parents' bounds, not its own local bounds.
Environmental sensor checks are skipped in scenes without such sensors.

## Consequences

- An LOD boundary costs as much as the branches that changed.
- Edits to node fields still take the more general path, and win when both happen in
  one tick.
- `x3d_runtime_tick_profile` reports the time of each part of a tick.

## Related

- [Native host contract](../../reference/native-host-contract.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [Dirty tracking, transforms and bounds](../../reference/subsystems/dirty-bounds-transform.md)

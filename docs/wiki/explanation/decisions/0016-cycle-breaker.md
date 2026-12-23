---
title: "ADR-0016: Containment Cycles Severed Once at Scene Build"
summary: Building the scene graph cuts containment cycles once, so later walks see an acyclic graph; public walkers also guard themselves.
tags: [adr, cycle-breaker, containment-cycle, dag, stack-overflow, bounds, scene-graph]
updated: 2026-12-23
related:
  - 0037-graph-walk-traversal-budget.md
  - ../architecture.md
  - ../../reference/subsystems/scene-graph.md
  - ../../reference/subsystems/dirty-bounds-transform.md
---

# ADR-0016: Containment Cycles Severed Once at Scene Build

## Status

Accepted (2026-06-17). Extended 2026-06-26: walkers that a host can call on a
raw scene have their own guards.

## Context

A malformed file can make a node its own ancestor, as in
`<TouchSensor DEF='a' USE='a'/>`. Every recursive walk then overflows the
stack. A walk cannot simply skip nodes it has seen, because `USE` legitimately
reaches one node by several paths.

## Decision

- `X3DExecutionContext::buildSceneGraph()` first calls
  `breakContainmentCycles()` (`runtime/scene/CycleBreaker.hpp`). It walks depth
  first and removes any edge to a node on the current path. Shared nodes on
  separate paths stay.
- `PickSystem`, `SceneExtractor` and `LightSystem` can run on a scene that never
  passed that step. They stop at `x3d::kMaxNestingDepth`, and the walks that
  hold the current path also stop at a repeated ancestor.

## Consequences

**Positive:**

- A walk reached through the execution context needs no cycle handling.
- Valid scenes are unchanged and pay for one linear pass at build time.

**Trade-offs / costs:**

- The pass edits the scene. A tool that wants to write a malformed file back
  unchanged must do so before the scene graph is built.
- It follows generated fields only. A cycle through an author-declared SFNode
  field is not cut.
- Fan-out without a cycle needs a different limit
  ([ADR-0037](0037-graph-walk-traversal-budget.md)).

## Related

- [Architecture](../architecture.md)
- [Scene graph](../../reference/subsystems/scene-graph.md)
- [Dirty tracking, transforms and bounds](../../reference/subsystems/dirty-bounds-transform.md)

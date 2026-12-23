---
title: "ADR-0037: Graph-Walk Traversal Budget for Acyclic Fan-Out"
summary: Graph walks stop after a set number of visits and report it, because an acyclic scene can still have billions of paths.
tags: [adr, traversal-budget, doubling-dag, dos, scene-graph, extractor, pick, instancing]
updated: 2026-12-23
related:
  - 0099-parse-budgets-and-cancellation.md
  - 0016-cycle-breaker.md
  - ../../reference/subsystems/extract.md
  - ../../reference/subsystems/scene-graph.md
---

# ADR-0037: Graph-Walk Traversal Budget for Acyclic Fan-Out

## Status

Accepted (2026-06-26). Amended by
[ADR-0099](0099-parse-budgets-and-cancellation.md), which gives light, fog and
geometry collection separate budgets.

## Context

[ADR-0016](0016-cycle-breaker.md) removes cycles, and a depth limit stops deep
nesting. A small file can still be ruinous without either. Thirty Groups, each
containing the next one twice, reach a single Shape by 2³⁰ paths.

A visited set is no answer. A node used in N places must be drawn N times.

## Decision

- **Walks that report every placement** (geometry, lights, picking) spend from a
  `WalkBudget`. The default limit is 1,000,000 visits (`kMaxGraphWalkVisits`),
  which hosts change through `MeshBuildOptions::maxWalkVisits`. At the limit the
  walk stops, returns what it has and sets `budgetExceeded`. It does not throw,
  because that would interrupt a host in the middle of a frame.
- **A search for the first match** uses a visited set, since skipping an explored
  subtree cannot change its answer.

## Consequences

- Every public walk ends in bounded time and memory, and the caller can tell.
- A scene with more than a million placements has to raise the limit.
- A truncated walk can still return up to the limit's number of items.

## Related

- [Extraction](../../reference/subsystems/extract.md)
- [Scene graph](../../reference/subsystems/scene-graph.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-26-graph-walk-traversal-budget-design.md)

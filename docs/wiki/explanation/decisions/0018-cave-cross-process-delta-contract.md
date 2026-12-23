---
title: "ADR-0018: CAVE Cross-Process RenderDelta Wire Contract"
summary: In a multi-process CAVE one master ticks the scene and sends each delta to the walls; the SDK defines the data, and the host the transport.
tags: [adr, cave, cross-process, render-delta, wire-format, vr]
updated: 2026-12-23
related:
  - 0118-multiview.md
  - ../architecture.md
  - 0015-extraction-pull-per-path.md
  - ../../reference/subsystems/extract.md
  - ../../reference/native-host-contract.md
---

# ADR-0018: CAVE Cross-Process RenderDelta Wire Contract

## Status

Accepted (2026-06-20). [ADR-0118](0118-multiview.md) covers the case where one
process draws several walls.

## Context

A CAVE can run one render process per wall. If each ticked its own copy of the
scene, the copies would drift apart. The installation already has display
synchronization and a channel between processes.

## Decision

1. One master process owns the session and ticks it. Wall processes never tick.
2. The master sends a frame number, the scene time and the contents of its
   `RenderDelta`. Walls apply them to their own copy of the render state.
3. The host chooses the encoding and the transport. Master and walls are built
   from the same version, because the delta's layout is not versioned.
4. A wall derives its off-axis projection from the tracked head and its own
   geometry. The scene's Viewpoint does not change.

## Consequences

**Positive:**

- All walls show the same tick and need no clock synchronization of their own.
- The core stays free of networking.

**Trade-offs / costs:**

- The SDK ships no delta serializer; the host writes it.
- An animated mesh is sent whole whenever its content version changes.

## Related

- [Architecture](../architecture.md)
- [ADR-0015: Extraction as Pull over an Incremental Dirty Set](0015-extraction-pull-per-path.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)
- [Native host integration](../../reference/native-host-contract.md)

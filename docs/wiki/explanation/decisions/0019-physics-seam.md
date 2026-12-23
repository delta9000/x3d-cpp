---
title: "ADR-0019: Physics via a Flag-Gated Engine Backend Behind a Core Seam"
summary: Rigid-body physics runs behind an engine-neutral backend interface; Jolt is the optional implementation and never reaches core headers.
tags: [adr, physics, seam]
updated: 2026-12-23
related:
  - 0100-physics-in-the-session.md
  - 0104-collision-shapes-and-sleep.md
  - 0109-constraint-force-mixing-on-jolt.md
  - ../architecture.md
  - ../../reference/subsystems/physics.md
  - 0001-ext-firewall.md
---

# ADR-0019: Physics via a Flag-Gated Engine Backend Behind a Core Seam

## Status

Accepted. [ADR-0100](0100-physics-in-the-session.md),
[ADR-0104](0104-collision-shapes-and-sleep.md) and
[ADR-0109](0109-constraint-force-mixing-on-jolt.md) build on this interface.

## Context

The §37 RigidBodyPhysics nodes need collision detection, constraint solving and
integration, which existing engines do well. A host that wants no physics should
not build an engine, and a host that has one should be able to use its own.

## Decision

| Part | Role |
|---|---|
| `runtime/physics/PhysicsBackend.hpp` | Abstract interface with opaque handles and runtime `SF*` types only |
| `PhysicsSystem` (core) | Reads the §37 nodes, drives the backend, writes body poses back |
| `runtime/physics/jolt/` | The Jolt backend, built only with `X3D_CPP_BUILD_PHYSICS` (OFF by default) and linked privately. A pImpl keeps Jolt out of its header |

A body moves the visible scene through X3D itself: `PhysicsSystem` writes
`RigidBody.position` and `orientation`, and their `_changed` events follow the
author's ROUTEs.

Optional backends set their build defaults as normal CMake variables inside this
subtree, so the parent project keeps its own `BUILD_SHARED_LIBS` and similar
choices.

## Consequences

**Positive:**

- The default build contains no engine code.
- Another engine needs a new backend and no change to the core.
- Physics uses the same ticks, events and traces as every other System.

**Trade-offs / costs:**

- Turning the option on adds the Jolt fetch and compile.
- Jolt's results depend on the processor and the thread count. Recorded traces
  compare only on the same host; portable tests assert numeric ranges.

## Related

- [Architecture](../architecture.md)
- [Physics subsystem](../../reference/subsystems/physics.md): fields covered and ignored
- [ADR-0001: Ext firewall](0001-ext-firewall.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-20-physics-jolt-seam-design.md)

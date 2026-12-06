---
title: "ADR-0104: Collision shapes come from rendered geometry; the system decides sleep"
summary: A RigidBody collides through every enabled collidable, built from the renderer's tessellation where no primitive fits; moving meshes collide as convex hulls; auto-disable is tracked per body by PhysicsSystem and the backend only sleeps a body on request.
tags: [adr, physics, seam, jolt]
updated: 2026-12-06
related:
  - ../../reference/subsystems/physics.md
  - 0019-physics-seam.md
  - 0100-physics-in-the-session.md
---

# ADR-0104: Collision shapes come from rendered geometry; the system decides sleep

## Status

Accepted

## Context

§37.4.10 lets any X3DNBodyCollidableNode stand for a body's collision geometry:
several CollidableShapes, nested CollidableOffsets, and any geometry node. The
seam carried one Box, Sphere or Cylinder per body, so a mesh dropped the body
and a second collidable was ignored.

§37.4.10 and §37.4.11 give each body its own auto-disable speeds and time,
angular as well as linear. Jolt sleeps bodies by a world-wide point-velocity
threshold and time, with no per-body or angular setting.

## Decision

| Piece | Behaviour |
|---|---|
| Shape source | `buildBodyShape` turns every enabled collidable into a part, placed by the composed CollidableShape and CollidableOffset offsets. Box, Sphere and Cylinder stay exact; any other geometry is the renderer's tessellation (`extract::buildLocalMesh`), so collision and drawing agree |
| Seam shapes | `ShapeDesc` adds `ConvexHull`, `TriangleMesh` and `Compound`. A backend collides a fixed body's mesh exactly and a moving body's through the convex hull of its points |
| Contacts | `ContactPoint` carries the part index on each side; the system reports that part's CollidableShape as the Contact geometry |
| Bounds | 262144 triangles per body, 64 levels of CollidableOffset; a part past them is left out and counted |
| Sleep | `PhysicsSystem` tracks each body's speeds and still time against its own or its collection's thresholds and calls `PhysicsBackend::setBodyActive(false)`. The backend never sleeps a body by itself, and wakes it on contact, joint or force as before |

## Consequences

- No body is dropped for its geometry type; only geometry without a surface
  (lines, points, nothing) is left out.
- A concave moving body collides as its hull. Jolt, like most engines, has no
  moving-mesh against mesh collision; an author who needs a concave moving
  body composes it from several collidables.
- Sleep behaves the same on any backend that can put a body to sleep, and the
  backend's own sleep heuristics no longer apply.
- `setBodyAllowSleeping` and `setSleepSettings` left the seam.

## Related

- [Rigid-body physics](../../reference/subsystems/physics.md)
- [ADR-0019: Physics seam](0019-physics-seam.md)
- [ADR-0100: Physics in the session](0100-physics-in-the-session.md)

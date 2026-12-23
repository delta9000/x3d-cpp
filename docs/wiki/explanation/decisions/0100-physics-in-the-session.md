---
title: "ADR-0100: Physics in the session"
summary: A session runs rigid-body physics on a fixed step when the host supplies a backend, and host-moved fixed bodies push others.
tags: [adr, physics, session, extract]
updated: 2026-12-23
related:
  - ../../reference/subsystems/physics.md
  - ../../reference/runtime-session.md
  - 0019-physics-seam.md
---

# ADR-0100: Physics in the session

## Status

Accepted

## Context

Physics ran only where the `x3d sim` CLI copied an attach routine; a
`RuntimeSession` host had no option for it, so consumers copied the CLI's
private code and walked the scene themselves. The Jolt backend was never
installed. The step length, substep cap and frame clamp were private
constants. A CollisionSensor's collision space was walked as visual content,
so every collidable mesh rendered twice. There was no supported way to move a
body from the host so that it pushes other bodies: a write to a fixed body's
position teleported it and carried nothing resting on it. Jolt worlds were
capped at 1,024 bodies, and a body over the cap was refused with a stderr line
but not counted.

## Decision

- `SessionOptions::physics` (`PhysicsOptions`: backend, `fixedStep`,
  `maxSubsteps`, `maxFrame`) attaches one `PhysicsSystem` through the public
  `attachPhysics`, after the standard runtime. The CLI calls the same
  function; its private copy is gone. `SessionOptions::systems` attaches host
  Systems last, in order, each offered every scene node.
- `PhysicsSystem::bodyState(const RigidBody&)` reads pose, velocities and
  sleeping from the engine, keyed by the node, replacing `isBodyActive(index)`.
- X3D has no kinematic flag. A host or ROUTE write to the pose of a
  `fixed TRUE` body makes it kinematic: `PhysicsBackend::setKinematicTarget`
  moves it to the pose over the next tick's steps, then it stops. Fixed bodies
  that are never written stay static, so existing scenes simulate as before.
- `JoltOptions::maxBodiesPerWorld` sets the world capacity, and refused bodies
  count in `droppedBodyCount()`.
- `x3d_cpp::physics_jolt` installs with the static Jolt archive in the same
  export set; the seam headers in `runtime/physics/` install with the SDK, and
  `physics/jolt/` only with the backend.
- §37.4.11 extends to a CollisionSensor's collider: collision geometry reached
  through a RigidBodyCollection or CollisionCollection is not rendered.
  `MeshBuildOptions::emitCollisionProxies` emits it as
  `RenderItem::Role::CollisionProxy`. A CollidableShape placed in the
  transformation hierarchy still draws (§37.4.3).

## Consequences

- A session host enables physics with one option and reads body state without
  scene walks; installed consumers link one target.
- Fixed bodies are created able to become kinematic, which Jolt allows at no
  cost to static simulation.
- Time past `maxSubsteps` steps is dropped instead of carried to the next tick.
- Installing the Jolt archive puts `libJolt.a` in the prefix's library
  directory.

## Related

- [Rigid-body physics](../../reference/subsystems/physics.md)
- [RuntimeSession and SessionOptions](../../reference/runtime-session.md)
- [ADR-0019: Physics via a Flag-Gated Engine Backend Behind a Core Seam](0019-physics-seam.md)

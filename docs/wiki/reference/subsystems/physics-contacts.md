---
title: Physics contacts
summary: How rigid bodies touch, for CollisionSensor, the contact list for hosts, set_contacts, friction, moving surfaces and constraint softness.
tags: [subsystem, physics, contacts]
updated: 2026-12-29
related:
  - physics.md
  - physics-jolt.md
  - ../c-api/services.md
  - ../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md
---

# Physics contacts

[Rigid bodies](physics.md) collide in the engine. This page covers how the scene and the host
learn of contacts, and which fields change what a contact does.

| To | Use |
|---|---|
| React to contacts in the scene | [CollisionSensor](#collisionsensor) |
| Play a sound or count damage in the host | [Contacts for the host](#contacts-for-the-host) |
| Add contacts of your own | [`set_contacts`](#contacts-from-the-scene) |
| Set friction, bounce and conveyor belts | CollisionCollection fields, [moving and slipping surfaces](#moving-and-slipping-surfaces) |
| Make contacts and joints give | [Constraint force mixing](#constraint-force-mixing) |

## CollisionSensor

`PhysicsSystem` drains the engine's contacts after each tick that steps and looks up both bodies.
With a sensor attached it resolves the scene nodes, and `ContactReporter` emits the sensor's
`contacts`, `intersections` and `isActive`. The reports are read-only: the solver receives no
feedback from them (§37.4.5).

| | Rule |
|---|---|
| Geometry of a Contact | The CollidableShape of the part that was touched |
| A CollidableOffset in a CollisionCollection | Watches the CollidableShapes inside it |
| A contact with an unknown body handle | Increments `unmappedContactCount()`, also without a sensor |

## Contacts for the host

With `PhysicsOptions::reportContacts`, `PhysicsSystem::contacts()` lists what touched in the
last tick, whether or not a CollisionSensor watches it. A CollisionSensor's Contact nodes have
no field for the strength of a contact; these entries do. The C ABI has the same list
([Services](../c-api/services.md#contacts)).

A `BodyContact` is one pair of CollidableShapes in one tick, however many physics steps the tick
took and however many places they touched in.

| Member | Meaning |
|---|---|
| `phase` | `Began`, `Touching`, or `Ended` in the one tick after the pair parted |
| `body1`, `body2` | The RigidBodies; null for a [collidable without a body](physics.md#collidables-without-a-body) |
| `geometry1`, `geometry2` | The CollidableShapes |
| `ids` | The nodes' identities from when the pair met, which stay valid names for a node that has left the scene |
| `position`, `normal`, `depth` | Those of the tick's strongest contact, in world coordinates; the normal points from body1 to body2 |
| `impulse` | The impulse along the normal that kept them apart, in N s, summed over the tick's steps, without friction. A rebound is part of it |
| `approachSpeed` | The highest speed at which the touching points closed along the normal, before a step stopped them |

`approachSpeed` tells an impact from a resting contact: a body at rest closes at no more than the
speed gravity adds in a step, while its `impulse` is its weight times the time stepped. An impact
can spread its impulse over a few steps, and so over two ticks.

How a pair is counted:

- Jolt reports pairs that are only close, up to 0.02 m apart. A pair begins to touch when the
  solver first pushes it apart or finds it overlapping, and parts when Jolt stops reporting it.
- Bodies asleep on each other keep touching, with impulse 0.
- In a tick that takes no step, what touches is `Touching` with impulse 0, so a host that ticks
  faster than `fixedStep` sees each impact once.
- Two bodies a joint holds do not collide and have no entry.
- The impulse is that of the engine's contacts, without
  [contacts from the scene](#contacts-from-the-scene).

## Contacts from the scene

Contact nodes sent to `RigidBodyCollection.set_contacts` (§37.4.11) act on the next tick that
steps, before each of its steps, and are then dropped. The latest event of a tick replaces
earlier ones.

`ContactSolver` solves them as sequential impulses over `iterations` passes and applies the
result with `applyImpulse`. It reads each body's centre of mass, velocities, inverse mass and
inertia, and the accelerations the step adds (gravity and accumulated force), through
`PhysicsBackend::getBodyDynamics`.

| Contact field | Effect |
|---|---|
| `body1`, `body2` | Bodies of this collection; any other node, or NULL, is the immovable world |
| `contactNormal` | Points from body1 to body2, as CollisionSensor reports it; the contact pushes body2 along it and body1 against it |
| `position`, `depth` | Impulse point; `depth` is corrected by the error-correction fraction over the tick, capped by the collection's `maxCorrectionSpeed` |
| `bounce`, `minBounceSpeed` | With `BOUNCE`: the approach speed above minBounceSpeed reverses at bounce times itself; without it, no rebound |
| `frictionCoefficients` | With `FRICTION_COEFFICIENT-2`: Coulomb coefficients along friction directions 1 and 2; without it, frictionless |
| `frictionDirection` | With `USER_FRICTION`: direction 1, projected onto the contact plane; otherwise the sliding direction |
| `surfaceSpeed` | With `SPEED-1` / `SPEED-2`: body2's target speed over body1 along direction 1 / 2 |
| `slipCoefficients` | With `SLIP-1` / `SLIP-2`: sliding speed per newton of friction force along direction 1 / 2 |
| `softnessConstantForceMix` | With `CONSTANT_FORCE`; otherwise the collection's `constantForceMix` |
| `softnessErrorCorrection` | With `ERROR_REDUCTION`; otherwise the collection's `errorCorrection` |
| `geometry1`, `geometry2` | Not read |

| Counter | Counts |
|---|---|
| `lastAppliedContactCount()` | The Contacts the last stepping tick applied |
| `ignoredContactCount()` | Those left out: no body of the collection, a zero normal, or no movable body |

These contacts add to the engine's own collisions. Routing a CollisionSensor's contacts back in
applies them twice (§37.4.5 leaves that undefined).

## Moving and slipping surfaces

A CollisionCollection's `appliedParameters` selects these for the engine's own
contacts (§37.4.4). [Contacts from the scene](#contacts-from-the-scene) carry
their own.

| Field | Selected by | Effect |
|---|---|---|
| `surfaceSpeed` | `SPEED-1`, `SPEED-2` | The surface of the carrying body moves at this speed (m/s) along friction direction 1, 2, and friction takes the other body along: a conveyor belt |
| `slipFactors` | `SLIP-1`, `SLIP-2` | The bodies slide at this speed per newton of friction force along direction 1, 2, at each contact point |
| `frictionCoefficients` | `FRICTION_COEFFICIENT-2` | The Coulomb coefficients along directions 1 and 2 |

§37.4.4 names no directions, and leaves open which of the two bodies has the
moving surface. The runtime reads them as follows.

| Term | Meaning |
|---|---|
| Carrying body | The `fixed` one; of two free bodies, the one that joined the collection first |
| Direction 1 | The world X axis projected onto the contact plane; Y where the contact faces along X |
| Direction 2 | Direction 1 × the normal pointing away from the carrying body: on a floor, +Z |

Speed and slip act through friction, so without friction they do nothing.

## Constraint force mixing

`constantForceMix` (CFM) and `errorCorrection` (ERP) soften constraints as
ODE's do (§37.4.11). Over a step h a constraint is a spring of stiffness
ERP / (h CFM) and damping (1 - ERP) / CFM, so a load F makes it give by
h CFM F / ERP. A CFM of 0 is rigid. Every change applies from the next step,
without rebuilding a constraint.

| Constraint | CFM and ERP |
|---|---|
| Engine contact | The collection's, or the collider's `softnessConstantForceMix` / `softnessErrorCorrection` when its `appliedParameters` selects `CONSTANT_FORCE` / `ERROR_REDUCTION` (§37.4.4) |
| Contact sent to `set_contacts` | See [Contacts from the scene](#contacts-from-the-scene) |
| Axis a joint locks | The collection's |
| SingleAxisHingeJoint and SliderJoint stop | The collection's CFM; `stopErrorCorrection` |
| DoubleAxisHingeJoint axis1 stop | `stop1ConstantForceMix` and `stop1ErrorCorrection` |

Each contact point is its own constraint, so a body resting on n points gives
1/n as far as on one.

### Stiff springs

A contact or joint whose spring is stiffer than m / h², m the reduced mass of its two bodies, is
solved rigid. The step cannot follow so fast a spring: in one step it would turn the penetration
found on impact into a rebound, or a joint's error into speed. The spring would have let the
bodies sink under their own weight by less than g h² (2.7 mm at 60 Hz).

With the defaults (`constantForceMix` 0.0001, `errorCorrection` 0.8, 60 Hz steps) contacts and
joints are rigid for a reduced mass below 133 kg.

### Slop

A soft contact's spring acts on the penetration beyond the slop, which is
`contactSurfaceThickness`, or Jolt's 0.02 m while that is 0. Within the slop a loaded point sinks
at CFM F metres per second until the penetration reaches it. When `maxCorrectionSpeed` is not -1,
the spring separates bodies at most that fast, so one point holds at most
`maxCorrectionSpeed` / CFM newtons.

The patches that give Jolt these contacts are listed under
[Changes to Jolt](physics-jolt.md#changes-to-jolt).

## Related

- [Rigid-body physics](physics.md)
- [Jolt backend](physics-jolt.md)
- [Contacts in the C API](../c-api/services.md#contacts)
- [ADR-0109: Constraint force mixing on Jolt](../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md)

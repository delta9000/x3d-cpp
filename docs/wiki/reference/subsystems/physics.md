---
title: Rigid-body physics
summary: How the rigid-body nodes (§37) are simulated in a session, which fields take part, and what happens when they change.
tags: [subsystem, physics, seam, jolt]
updated: 2026-12-29
related:
  - physics-contacts.md
  - physics-jolt.md
  - ../c-api/services.md
  - ../../explanation/architecture.md
  - ../../explanation/decisions/0019-physics-seam.md
  - ../../explanation/decisions/0100-physics-in-the-session.md
  - ../../explanation/decisions/0001-ext-firewall.md
  - cli-suite.md
---

# Rigid-body physics

`PhysicsSystem` maps the X3D §37 nodes to a `PhysicsBackend`, steps it on host ticks, and
posts the new poses through the event cascade. The interface holds runtime values and
opaque handles, without types of an engine library
([ADR-0019](../../explanation/decisions/0019-physics-seam.md)). The backend in the
repository is [Jolt](physics-jolt.md).

| Page | Covers |
|---|---|
| This page | Sessions, stepping, bodies, collidables, joints and run-time changes |
| [Contacts](physics-contacts.md) | CollisionSensor, contacts for the host, contacts from the scene, friction, moving surfaces and softness |
| [Jolt backend](physics-jolt.md) | Building it, its options and shapes, native queries, how joints are solved, value limits |

## Key files

| Source | Role |
|---|---|
| `runtime/physics/PhysicsBackend.hpp` | World, body, shape, constraint, and solver contracts |
| `runtime/physics/PhysicsBackend.cpp` | Shape factories and default backend operations |
| `runtime/physics/PhysicsSystem.hpp`, `runtime/physics/PhysicsSystem.cpp` | Node enrollment, parameter mapping, stepping, pose events, body state, auto-disable, `attachPhysics` |
| `runtime/physics/BodyShape.cpp` | Collision shape of a RigidBody from its collidables; massDensityModel shape and inertia |
| `runtime/physics/JointDriver.hpp`, `runtime/physics/JointDriver.cpp` | Joint constraints, run-time joint changes, joint forces, and joint outputs |
| `runtime/physics/ContactReporter.hpp`, `runtime/physics/ContactReporter.cpp` | CollisionSensor output from resolved contacts |
| `runtime/physics/ContactTracker.hpp`, `runtime/physics/ContactTracker.cpp` | [Contacts for the host](physics-contacts.md#contacts-for-the-host): which pairs began to touch, touch or parted |
| `runtime/physics/ContactSolver.cpp` | `set_contacts` Contacts applied as impulses (§37.4.11) |

[Jolt backend](physics-jolt.md#key-files) lists the files of the engine.

## In a session

Set `SessionOptions::physics` and `RuntimeSession::create` attaches the system;
`RuntimeSession::physics()` returns it, or null without a backend. The system is
attached to a scene without a RigidBodyCollection too, so one inserted later
is simulated.

```cpp
#include "x3d/physics.hpp" // link x3d_cpp::physics_jolt
sdk::SessionOptions options;
options.physics.backend = sdk::makeJoltBackend();
auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3d"), std::move(options));
```

| `PhysicsOptions` field | Default | Meaning |
|---|---|---|
| `backend` | null | The engine; null attaches nothing |
| `fixedStep` | 1/60 s | Length of every integrator step |
| `maxSubsteps` | 16 | Most steps one tick takes; time past them is dropped |
| `maxFrame` | 0.25 s | Longest elapsed time one tick integrates |
| `reportContacts` | false | Keep each tick's [contacts for the host](physics-contacts.md#contacts-for-the-host) |

`attachPhysics(scene, ctx, options)` is the attach step the session runs, for
hosts that build their own context (the `x3d sim` CLI uses it). It offers the
system every CollisionSensor, then every RigidBodyCollection, and adds it after
the standard runtime. `SessionOptions::systems` attaches host Systems after
physics and interaction.

## Stepping and time

| Case | What a tick does |
|---|---|
| The first tick | Records the time |
| Time since the last tick reaches `fixedStep` | Integrates it in steps of exactly `fixedStep`; the remainder carries over |
| It does not reach a full step | Takes no step and posts nothing |
| More than `maxFrame` passed | Clamps the time to `maxFrame`, so a paused host does not queue a burst |
| More than `maxSubsteps` steps are due | Drops the steps past the limit |
| The timestamp is the same or earlier | Takes no step |

A step is due once the carried time is within the clock's rounding of `fixedStep` (four units
in the last place of the tick time), so a tick a whole number of steps long takes that many
steps whatever the clock's origin. `lastSubstepCount()` reports the steps of the last tick.

The system steps in a post-cascade hook, once the timestamp's ROUTEs have settled
(§37.2.2.1), and drains its events in the same timestamp. A write to a RigidBody's position,
orientation, linearVelocity or angularVelocity that differs from the last reported value moves
or re-launches the body before the step (§37.4.10).

After a step the system posts:

- `position` and `orientation` of each RigidBody, and `linearVelocity` and `angularVelocity`
  when they changed;
- `translation` and `rotation` of each collidable of the body: the body's pose composed with
  the collidable's recorded offset. TransformSystem treats CollidableShape and CollidableOffset
  as translation and rotation frames, so a collidable placed in the scene draws where its body
  is;
- the [outputs of joints](#joints) and of [CollisionSensors](physics-contacts.md#collisionsensor).

## Body state and kinematic bodies

`PhysicsSystem::bodyState(body)` returns the engine's current position, orientation, linear and
angular velocity, and `awake`, which is false while the body [sleeps](#sleeping). It returns
`std::nullopt` for a body that is not simulated. The same values reach the node as output
events after each step.

State reads and field writes use the same index. If collections share a body, both use its
first remaining enrollment. With Jolt, reading every body's state takes linear time on average.

| Write | Effect |
|---|---|
| `position` or `orientation` of a dynamic body | Places it for the next step (§37.4.10) |
| `position` or `orientation` of a `fixed TRUE` body | Makes it kinematic: over the next tick's steps the engine moves it to the written pose with the velocity that gets it there, so dynamic bodies it touches respond. A raised platform lifts what rests on it. It then stays until the next write |
| `linearVelocity` or `angularVelocity` of a `fixed TRUE` body | Moves nothing. The next step reports its velocities as zero |

`PhysicsBackend::setKinematicTarget` is the call behind the second row. A backend without
kinematic bodies places the body there.

## Node mapping

`PhysicsSystem::attach` creates a backend world per RigidBodyCollection and
builds each body's collision shape with `buildBodyShape`:

| Collidable | Becomes |
|---|---|
| CollidableShape with Box, Sphere or Cylinder | That exact primitive |
| CollidableShape with any other surface geometry (Cone, IndexedFaceSet, Extrusion, NURBS, Text, ...) | The renderer's tessellation (`extract::buildLocalMesh`), welded into a triangle mesh |
| CollidableOffset | Its collidable, placed by the offset's translation and rotation; nesting composes, up to 64 levels |
| CollidableShape whose nearest enclosing CollisionSpace in the collection's `collider` has `useGeometry FALSE` (the default) | The box bounding its geometry, centred on the geometry's bounds |
| `enabled FALSE` | Left out |
| CollidableShape under a CollisionSpace with `enabled FALSE`, at any depth in the `collider` (§37.3.2) | Left out |
| Every CollidableShape of the collection, when its `collider` has `enabled FALSE` (§37.4.4) | Left out |

CollidableShapes outside any CollisionSpace, and those under a space with
`useGeometry TRUE`, keep their geometry (§37.4.6).

### Shape of a body

Each part sits at its collidables' composed translation and rotation from the body's centre
(§37.3.1). One part at no offset is a plain shape; anything else is a compound.

| Case | Result |
|---|---|
| A CollidableShape whose geometry has no surface (lines, points, nothing), or that would take the body past 262144 triangles | Left out and counted by `skippedCollidableCount()` |
| A body left with no part | Excluded and counted by `droppedBodyCount()` |
| An empty `geometry` field, or every collidable disabled | The body moves under the collection's forces but collides with nothing (`GHOST`). Its mass shape is its Box, Sphere or Cylinder `massDensityModel`, else a unit sphere |

A run-time change to `useGeometry`, or to the `enabled` of a collidable, a CollisionSpace or the
`collider`, rebuilds the shapes of the collection's bodies before the next step through
`PhysicsBackend::setBodyShape`. Each body keeps its mass, inertia, centre of mass and pose. A
`GHOST` body collides again when a collidable is enabled.

### Mass and rotation

Without an authored `inertia`, a Box, Sphere, Cone or Cylinder `massDensityModel` gives the
inertia of the body's mass spread through that solid, about its centre of mass (Cone and
Cylinder about Y). Otherwise the engine derives it from the collision shape. Jolt integrates
every rotation exactly, which is what `useFiniteRotation` and `finiteRotationAxis` ask for, so
they need no setting.

### Collections

A RigidBodyCollection's `enabled` is read each frame (§37.4.11).

| Change | Effect |
|---|---|
| `enabled` set to FALSE | Destroys the collection's world before that frame's step. Its bodies hold their last pose and report nothing |
| `enabled` set to TRUE, also for the first time | Builds the world from the bodies' current field values and steps it from that frame |
| The collection is removed | Destroys its world (`destroyWorld`). Its CollisionSensors report no contact from the next tick |

The solver fields go to the backend only when they differ from their X3D defaults, and again
whenever one changes. The defaults leave the backend's own settings in place.

| RigidBodyCollection field | Jolt setting |
|---|---|
| `iterations` | Velocity-solver steps |
| `errorCorrection` | Baumgarte factor; with `constantForceMix`, see [Constraint force mixing](physics-contacts.md#constraint-force-mixing) |
| `contactSurfaceThickness` | Penetration slop |
| `maxCorrectionSpeed` | Maximum penetration each position step works on: the distance this speed covers in the step, shared among the position steps; on a soft contact, the most speed its spring separates bodies at |
| `preferAccuracy` | Twice the velocity- and position-solver steps |
| `constantForceMix` | See [Constraint force mixing](physics-contacts.md#constraint-force-mixing) |

## Collidables without a body

A CollisionCollection may list a CollidableShape or CollidableOffset that no
RigidBody of the scene holds, typically the ground. The clause does not say what
it does; the runtime makes it an obstacle that never moves by itself. A
collection's bodies collide with the obstacles its `collider` lists, and with
those a CollisionSensor lists beside a collidable of one of the bodies.

An obstacle stands where its `translation` and `rotation` put it; a Transform above it
moves its picture, not the obstacle. A write to either moves it as a write to
a fixed body's pose does, so a rising floor lifts what rests on it. In a
Contact its `body1` or `body2` is NULL and its `geometry1` or `geometry2` is
the CollidableShape. `bodyCount()` leaves it out. It takes one of the world's
`maxBodiesPerWorld`, and `skippedCollidableCount()` counts one with no surface
or no room.

## Run-time membership changes

`bodies` and `joints` are read before each step, so a scene edit takes part in
the simulation from the next one.

| Change | Effect |
|---|---|
| RigidBody added to `bodies` | It joins the world at its position, orientation and velocity fields. A body listed twice is one body |
| RigidBody taken out of `bodies` | It leaves the engine (`removeBody`), even while a joint still names it. It holds its last pose |
| Joint added to `joints` | It holds its bodies from their current poses |
| Joint taken out, or `joints` cleared | Its constraint goes (`removeConstraint`) and its bodies wake |
| A joint's body1 or body2 is not simulated | The joint holds nothing until that body is; only a NULL body stands for the world |
| CollidableShape or CollidableOffset moved between CollisionSpaces | The body's shape follows the space it is in now |
| The geometry below a collidable is edited (a Box `size`, a Coordinate `point`) or replaced | The shapes of the bodies using it are rebuilt |
| A body's geometry loses its last surface, or gets one back | The body is dropped and counted by `droppedBodyCount()`, or returns |

A sleeping body wakes when something that could hold it changes: a body or
joint of its collection added, removed, enabled, disabled, moved or reshaped, or
the collection's gravity. Setting `autoDisable` FALSE wakes it too.

## Run-time field changes

Before each step the system compares every body's and collection's fields with
what the engine was built from, and sends what changed (§37.4.10, §37.4.11). A
change made in a tick that takes no step applies at the next step.

| Field changed | Engine call | Effect |
|---|---|---|
| RigidBody `useGlobalGravity` | `setGravityFactor` | Gravity factor 1 or 0 |
| RigidBody `fixed`, `mass`, `inertia`, `centerOfMass`, `massDensityModel`, `geometry` | `rebuildBody` | Shape, mass properties and motion type replaced in place; handle, pose and joints stay; the body's origin stays put when its centre of mass moves. A body made fixed stops; a body made free starts from its velocity fields |
| RigidBody `enabled` | `setBodyEnabled` | FALSE: the body leaves the simulation, holds its pose, posts nothing, and every joint on it holds nothing. TRUE: it returns at its position, orientation and velocity fields |
| RigidBodyCollection `gravity` | `setGravity` | The world's gravity |
| RigidBodyCollection `iterations`, `errorCorrection`, `contactSurfaceThickness`, `maxCorrectionSpeed`, `preferAccuracy` | `setSolverSettings` | The whole solver setting again; a field back at its default restores the engine's value |
| CollisionCollection `appliedParameters`, `bounce`, `frictionCoefficients` | `setContactResponse` | The world's contact friction and restitution |
| CollisionCollection `appliedParameters`, `surfaceSpeed`, `slipFactors`, `frictionCoefficients` with two different values | `setContactSurface` | [Moving and slipping surfaces](physics-contacts.md#moving-and-slipping-surfaces); bodies at rest wake |
| CollisionCollection `minBounceSpeed`, with `BOUNCE` selected and `bounce` above 0 | `setSolverSettings` | The approach speed below which a contact does not bounce |

A body authored with `enabled FALSE` is added to the engine and taken out of
the simulation at once, so a joint on it holds nothing until it is enabled.
`bodyCount()` counts the bodies in the simulation now, and `bodyState()` is
empty for a disabled body. A rebuilt shape places each of the body's
collidables at its authored offset, not at the world placement the step writes
back to it (§37.3.1).

Fields with extreme values are [clamped](physics-jolt.md#value-limits).

## Sleeping

Auto-disable is decided by the system, per body, after each tick's steps. A
body sleeps when its own and its collection's `autoDisable` are both TRUE and
its linear and angular speeds have stayed at or below `disableLinearSpeed` and
`disableAngularSpeed` for `disableTime` seconds. Each threshold is the body's
own when non-zero, else the collection's. A zero speed threshold means at rest
(0.03 m/s or rad/s) and a zero time means 0.5 s, so a body passing through zero
speed at the top of a throw keeps moving. `PhysicsBackend::setBodyActive`
puts it to sleep; a contact, joint, force or author write wakes it, and its
still time starts again.

A sleeping body keeps its contacts: a CollisionSensor stays active while the
bodies rest on each other. autoDamp takes at most the whole velocity away in a
step, whatever the damping factor.

## Joints

Two bodies a joint holds do not collide with each other while it exists: bodies
overlap where they meet, and a contact there would fight the joint. No sensor
reports them touching. MotorJoint holds nothing, so its bodies still collide.

`JointDriver` builds one record per joint in a collection. A joint with one
NULL body binds the other to the world.

| Joint | Backend constraint | Applied by the system | Outputs |
|---|---|---|---|
| BallJoint | `Ball` at anchorPoint | none | body1/body2AnchorPoint |
| SingleAxisHingeJoint | `Hinge`: axis (0 0 0 does not turn), min/maxAngle, stopBounce, stopErrorCorrection | none | angle, angleRate, body1/body2AnchorPoint |
| SliderJoint | `Slider` held at the centre of the one body that moves, or halfway between two that do: axis, min/maxSeparation (min > max frees it), stopBounce, stopErrorCorrection | sliderForce: +F on body2 and -F on body1 along the axis | separation, separationRate |
| UniversalJoint | `Universal`: free about axis1 and axis2, locked about their cross product | none | body1/body2AnchorPoint, body1/body2Axis |
| DoubleAxisHingeJoint | `DoubleAxisHinge`: axis1 limited by min/maxAngle1, axis2 free, velocity motors from desiredAngularVelocity1/2 and maxTorque1/2, suspensionForce and suspensionErrorCorrection as a spring along axis1 | none | hinge1/hinge2Angle and rates, body1/body2AnchorPoint, body1/body2Axis |
| MotorJoint | none | axis1/2/3Torque about motor1/2/3Axis for the first enabledAxes axes: +torque on body1, -torque on body2 | motor1/2/3Angle (computed when autoCalc is TRUE, else axis1/2/3Angle) and motor1/2/3AngleRate |

### Frames and signs

| Value | Measured or carried |
|---|---|
| Angles, rates and limits | body1's rotation relative to body2, from the bodies' poses when the joint was built |
| Separations | body2's displacement relative to body1 along the axis |
| `anchorPoint`, `axis`, `axis1` | Ride body1 for body1's outputs and body2 for body2's |
| `axis2`, `motor3Axis` | Ride body2 |
| `motor2Axis` | Rides body1 |
| `motor1Axis` | Stays put in the world (§37.4.9) |
| `body1AnchorPoint`, `body2AnchorPoint` | The anchor as it rides each body, in that body's frame when the joint was built (§37.2.5.1) |
| `body1Axis`, `body2Axis` | axis1 as body1 carries it and axis2 as body2 carries it, in the same frames |

A UniversalJoint or DoubleAxisHingeJoint with both axes non-zero is a Hooke's joint: axis1,
carried by body1, and axis2, carried by body2, stay perpendicular. A zero axis locks the
rotation about it. The DoubleAxisHinge motors turn about each axis as its body carries it now,
so motor1 steers about axis1 while body2 spins about axis2.

When body1 is the world (only body2 resolves), axis1 rides the world. A DoubleAxisHinge
suspension then moves along that fixed axis, as it would with a fixed chassis as body1. The
steering stop measures the swing about axis1 in the same frame, so spinning the wheel about
axis2 changes neither the suspension direction nor the steering limits.

### Outputs and changes

| `forceOutput` | Posts |
|---|---|
| Contains `ALL` | Every output |
| Contains `NONE` and no `ALL`, or is empty | None. `NONE` is the default |
| Otherwise | The named fields |

An output is posted after a step in which its value changed.

Before each frame's first substep the driver compares every joint's fields
with its constraint. Limit, stop, motor, suspension and softness changes go to
`PhysicsBackend::updateConstraint`. Anchor, axis and body changes rebuild the
constraint through `replaceConstraint`, and angles are then measured from the
bodies' current pose.

[Joints on Jolt](physics-jolt.md#joints) describes how stops, chains and loops are solved.

## Drawing a body

| Way | When |
|---|---|
| Place the body's CollidableShape in the scene with USE | The picture is the collision shape. It draws where the body is, with nothing to route |
| ROUTE the body's `position` to a Transform's `translation`, and `orientation` to its `rotation` | The picture is another model |

A ROUTE carries world coordinates, so the Transform belongs where its parent's coordinates are the
world's: at the root, or below grouping nodes without a transform. A host adds the two ROUTEs to
a running scene with `x3d_session_add_route` or, in Rust, `Session::follow_body`. Neither way needs the host to
read body states and write Transforms each frame.

The extractor does not walk a RigidBodyCollection, whose children are not renderable
(§37.4.11), or a CollisionSensor's collider. With `MeshBuildOptions::emitCollisionProxies` it
emits that geometry as `RenderItem::Role::CollisionProxy` items (see [Extract](extract.md)).

## Related

- [CLI suite](cli-suite.md): `x3d sim` traces the simulation
- [Services of the C API](../c-api/services.md)
- [Architecture](../../explanation/architecture.md)
- [ADR-0100: Physics in the session](../../explanation/decisions/0100-physics-in-the-session.md)
- [ADR-0001: External-code firewall](../../explanation/decisions/0001-ext-firewall.md)

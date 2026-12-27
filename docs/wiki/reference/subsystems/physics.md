---
title: Rigid-body physics
summary: "X3D §37 rigid-body dynamics via a engine-agnostic seam + a flag-gated Jolt example backend; sim traces it."
tags: [subsystem, physics, seam, jolt]
updated: 2026-12-23
related:
  - ../../explanation/architecture.md
  - ../../explanation/decisions/0019-physics-seam.md
  - ../../explanation/decisions/0100-physics-in-the-session.md
  - ../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md
  - ../../explanation/decisions/0001-ext-firewall.md
  - cli-suite.md
---

# Rigid-body physics

`PhysicsSystem` maps X3D §37 nodes to `PhysicsBackend`, steps the backend on
host ticks, and posts pose changes through the event cascade. The interface
contains runtime values and opaque handles, without engine-library types.

## Key files

The implementation is split at the engine boundary.

| Source | Role |
|---|---|
| `runtime/physics/PhysicsBackend.hpp` | World, body, shape, constraint, and solver contracts |
| `runtime/physics/PhysicsBackend.cpp` | Shape factories and default backend operations |
| `runtime/physics/PhysicsSystem.hpp`, `runtime/physics/PhysicsSystem.cpp` | Node enrollment, parameter mapping, stepping, pose events, body state, auto-disable, `attachPhysics` |
| `runtime/physics/BodyShape.cpp` | Collision shape of a RigidBody from its collidables; massDensityModel shape and inertia |
| `runtime/physics/JointDriver.hpp`, `runtime/physics/JointDriver.cpp` | Joint constraints, run-time joint changes, joint forces, and joint outputs |
| `runtime/physics/ContactReporter.hpp`, `runtime/physics/ContactReporter.cpp` | CollisionSensor output from resolved contacts |
| `runtime/physics/ContactTracker.hpp`, `runtime/physics/ContactTracker.cpp` | [Contacts for the host](#contacts-for-the-host): which pairs began to touch, touch or parted |
| `runtime/physics/ContactSolver.cpp` | `set_contacts` Contacts applied as impulses (§37.4.11) |
| `runtime/physics/jolt/JoltBackendDetail.hpp` | Private backend and per-world state |
| `runtime/physics/jolt/JoltWorld.cpp` | Jolt lifetime, collision layers, solver settings and stepping |
| `runtime/physics/jolt/JoltBodies.cpp` | Bodies, shapes, mass properties and motion |
| `runtime/physics/jolt/JoltJoints.cpp` | Joint constraints, motors, springs and stops |
| `runtime/physics/jolt/JoltContacts.cpp` | Contact response, collection and reporting |
| `runtime/physics/jolt/JointConstraint.cpp` | A joint: its locked rows, suspension and motors (Jolt constraint) |
| `runtime/physics/jolt/JointGroup.cpp` | Grouping and coupled solves for joints that share dynamic bodies |
| `runtime/physics/jolt/jolt-soft-contacts.patch` | Soft contacts for the fetched Jolt source |
| `runtime/physics/jolt/jolt-finite-bodies.patch` | Bodies of the fetched Jolt source that stay finite when the solver overflows |
| `runtime/physics/jolt/jolt-contact-friction.patch` | Friction direction, second coefficient and slip for the same source |
| `runtime/physics/jolt/jolt-sphere-contact.patch` | Penetration correction along a sphere's contact normal |
| `runtime/physics/jolt/jolt-contact-impulses.patch` | A listener call with the impulse of each solved contact; applied last, on top of the others |
| `include/x3d/physics.hpp` | Facade for `x3d_cpp::physics_jolt`: `JoltBackend`, `JoltOptions`, `makeJoltBackend` |
| `cmake/x3d/backends.cmake` | Optional backend build and install |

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
| `reportContacts` | false | Keep each tick's [contacts for the host](#contacts-for-the-host) |

`attachPhysics(scene, ctx, options)` is the attach step the session runs, for
hosts that build their own context (the `x3d sim` CLI uses it). It offers the
system every CollisionSensor, then every RigidBodyCollection, and adds it after
the standard runtime. `SessionOptions::systems` attaches host Systems after
physics and interaction.

## Stepping and time

Each tick integrates the time since the previous tick in steps of exactly
`fixedStep`; the remainder carries to the next tick. A step is due once the
carried time is within the clock's rounding of `fixedStep` (four units in the
last place of the tick time), so a tick a whole number of steps long takes
that many steps whatever the clock's origin. The first tick only
records the time. A tick whose time does not reach a full step takes none and
posts nothing. Elapsed time above `maxFrame` is clamped, so a paused host does
not queue a burst, and steps past `maxSubsteps` are dropped.
`lastSubstepCount()` reports the steps the last tick took. A tick at the same
timestamp, or an earlier one, does not step.

Jolt is built cross-platform deterministic (no fused multiply-add or float
contraction). With the single-threaded Jolt job system, the same scene, options
and tick timestamps give bit-identical body states on every run, compiler and
host. A worker pool is deterministic only for a fixed worker count.

## Body state and kinematic bodies

`PhysicsSystem::bodyState(body)` returns the engine's current position,
orientation, linear and angular velocity, and `awake` (false while §37
autoDisable sleeping holds the body), or `std::nullopt` for a body that is not
simulated. The same values reach the node as output events after each step.

State reads and field writes use the same index. If collections share a body,
both use its first remaining enrollment. With Jolt, reading every body's state
takes linear time on average.

A host or ROUTE write to the `position` or `orientation` of a `fixed TRUE`
RigidBody makes it kinematic: over the next tick's steps the engine moves it to
the written pose with the velocity that gets it there, so dynamic bodies it
touches get a contact response (a raised platform lifts what rests on it). It
stops at that pose until the next write. `PhysicsBackend::setKinematicTarget`
is the seam call; a backend without kinematic bodies places the body there. A
write to a dynamic body's pose still places it for the next step (§37.4.10).
A write to a fixed body's `linearVelocity` or `angularVelocity` moves nothing,
and the next step reports its velocities as zero.

Jolt bounds body speeds at 1e5 m/s and 1e4 rad/s, far above its own defaults
(500 m/s and 47 rad/s), only to keep a hostile scene's motion finite. See
[Value limits](#value-limits) for the others.

## Jolt backend

Enable `X3D_CPP_BUILD_PHYSICS` to fetch and build Jolt. A C++ host links
`x3d_cpp::physics_jolt` and includes `x3d/physics.hpp`; Jolt's headers stay
private to the backend. The C library links the backend when it is built. The default SDK
build does not fetch Jolt.

| `JoltOptions` field | Default | Meaning |
|---|---|---|
| `workerThreads` | 0 | 0: single-threaded, host-independent job system; N: a pool of N workers |
| `maxBodiesPerWorld` | 1024 | Bodies, body pairs and contact constraints per RigidBodyCollection |
| `tempAllocatorBytes` | 0 | Per-step scratch memory; 0 sizes it at 10 KiB per body, at least 10 MiB |

A body past `maxBodiesPerWorld` is not added; `droppedBodyCount()` counts it
with the bodies whose collidables have no surface. One collision step is used
per integrator step, so fast bodies can tunnel. Jolt's own per-body damping is
zeroed; the only damping is the autoDamp force. Jolt never puts a body to sleep
by itself; the system decides (see [Sleeping](#sleeping)).

| Shape | Jolt shape |
|---|---|
| Box, Sphere, Cylinder | `BoxShape`, `SphereShape`, `CylinderShape` |
| Triangle mesh, fixed body | `MeshShape` with the exact triangles; it stays exact when the body turns kinematic |
| Triangle mesh, moving body | `ConvexHullShape` of its points (Jolt collides a triangle mesh only against convex shapes) |
| Several parts | `StaticCompoundShape`; each leaf carries its part index, which a contact reports |

A zero `centerOfMass` keeps the shape's own centre of mass (the volume centroid
of a hull or compound); a non-zero one places it at that body-local point.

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
`useGeometry TRUE`, keep their geometry (§37.4.6). A run-time change to
`useGeometry`, or to the `enabled` of a collidable, a CollisionSpace or the
`collider`, rebuilds the shapes of the collection's bodies before the next step
through `PhysicsBackend::setBodyShape`, which keeps each body's mass, inertia,
centre of mass and pose. A body left with no enabled collidable becomes a
`GHOST`, and returns to colliding when one is enabled again.

Each part sits at its collidables' composed translation and rotation from the
body's centre (§37.3.1). One part at no offset is a plain shape; anything else
is a compound. A CollidableShape whose geometry has no surface (lines, points,
nothing) or would take the body past 262144 triangles is left out and counted
by `skippedCollidableCount()`; a body left with no part is excluded and counted
by `droppedBodyCount()`. A body whose `geometry` field is empty, or whose
collidables are all disabled, still moves under the collection's forces but
collides with nothing (a Jolt `GHOST` object layer); its mass shape is its
`massDensityModel` Box, Sphere or Cylinder, else a unit sphere.

Collection and body fields configure mass, pose, velocities, gravity, forces
and damping through backend parameters. Without an authored `inertia`, a Box,
Sphere, Cone or Cylinder `massDensityModel` gives the inertia of the body's mass
spread through that solid, about its centre of mass (Cone and Cylinder about Y); otherwise the engine derives it
from the collision shape. Jolt integrates every rotation exactly, which is what
`useFiniteRotation` and `finiteRotationAxis` ask for, so they need no setting.

A RigidBodyCollection's `enabled` is read each frame (§37.4.11). Setting it
FALSE destroys the collection's world before that frame's step, so its bodies
hold their last pose and report nothing; setting it TRUE builds the world again
from the bodies' current field values and steps it from that frame. A
collection authored with `enabled FALSE` starts the first time it is enabled.

Removing a RigidBodyCollection destroys its backend world (`destroyWorld`), and
its CollisionSensors report no contact from the next tick.

Joints are described under [Joints](#joints).

Solver fields cross the seam only when different from their X3D defaults,
leaving backend defaults intact otherwise, and again whenever one changes.

| RigidBodyCollection field | Jolt setting |
|---|---|
| `iterations` | Velocity-solver steps |
| `errorCorrection` | Baumgarte factor; with `constantForceMix`, see [Constraint force mixing](#constraint-force-mixing) |
| `contactSurfaceThickness` | Penetration slop |
| `maxCorrectionSpeed` | Maximum penetration each position step works on: the distance this speed covers in the step, shared among the position steps; on a soft contact, the most speed its spring separates bodies at |
| `preferAccuracy` | Twice the velocity- and position-solver steps |
| `constantForceMix` | See [Constraint force mixing](#constraint-force-mixing) |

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
| CollisionCollection `appliedParameters`, `surfaceSpeed`, `slipFactors`, `frictionCoefficients` with two different values | `setContactSurface` | [Moving and slipping surfaces](#moving-and-slipping-surfaces); bodies at rest wake |
| CollisionCollection `minBounceSpeed`, with `BOUNCE` selected and `bounce` above 0 | `setSolverSettings` | The approach speed below which a contact does not bounce |

A body authored with `enabled FALSE` is added to the engine and taken out of
the simulation at once, so a joint on it holds nothing until it is enabled.
`bodyCount()` counts the bodies in the simulation now, and `bodyState()` is
empty for a disabled body. A rebuilt shape places each of the body's
collidables at its authored offset, not at the world placement the step writes
back to it (§37.3.1).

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

A contact or joint whose spring is stiffer than m / h², m the reduced mass of
its two bodies, is solved rigid. The step cannot follow so fast a spring: in
one step it would turn the penetration found on impact into a rebound, or a
joint's error into speed. Such a spring
would sink the bodies under their own weight by less than g h² (2.7 mm at
60 Hz). With the defaults (constantForceMix 0.0001, errorCorrection 0.8, 60 Hz
steps) contacts and joints are rigid for a reduced mass below 133 kg.

A soft contact's spring acts on the penetration beyond the slop
(`contactSurfaceThickness`, or Jolt's 0.02 m while that is 0). Within the slop
a loaded point sinks at CFM F metres per second until the penetration reaches
it. When `maxCorrectionSpeed` is not -1, the spring separates bodies at most
that fast, so one point holds at most `maxCorrectionSpeed` / CFM newtons.

Jolt v5.5.0 has no soft contacts. `runtime/physics/jolt/jolt-soft-contacts.patch`
adds `ContactSettings::mNormalSpringSettings` and `mNormalSpringMaxPenetration`,
which the non-penetration constraint uses in the velocity solver, and leaves a
soft contact out of the position solver; the build applies the patch to the
fetched source ([ADR-0109](../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md)).
Jolt also has one friction coefficient per contact, no slip, and friction axes
of its own choice. `runtime/physics/jolt/jolt-contact-friction.patch` adds
`mFrictionDirection`, `mCombinedFriction2`, `mFrictionSlip1` and
`mFrictionSlip2` to `ContactSettings`, on top of the first patch.

For a sphere centred on its centre of mass, the normal force acts through the
centre. During position correction, `jolt-sphere-contact.patch` locates the
surface along the normal using the radius. Spinning the sphere leaves that
point unchanged. Using a cached point on the rotating surface could hide
penetration or turn a sliding sphere as it was lifted out of a floor. Friction
can still turn the sphere. Compound shapes and shapes with an offset centre
of mass retain their contact levers.

## Fast spheres

When a sphere travels more than its diameter in one step, it can cross a
thin floor between collision checks. For a single sphere centred on its
centre of mass, Jolt can sweep the sphere along its path and report the
first hit during that step. Jolt tests the displacement after applying
forces and solving for velocity. Other bodies still take one full step.

The sweep supports rigid contacts with restitution and ordinary friction.
If the sphere could have a soft contact against a fixed surface, or the
collection specifies slip, a moving surface or a second friction coefficient,
the backend keeps the discrete solver for those settings. A soft joint
does not by itself make a contact soft. The backend rechecks eligibility
when the step length, body or contact settings change.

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
NULL body binds the other to the world. Angles, rates and limits are
body1's rotation relative to body2, and separations are body2's displacement
relative to body1 along the axis.

| Joint | Backend constraint | Applied by the system | Outputs |
|---|---|---|---|
| BallJoint | `Ball` at anchorPoint | none | body1/body2AnchorPoint |
| SingleAxisHingeJoint | `Hinge`: axis (0 0 0 does not turn), min/maxAngle, stopBounce, stopErrorCorrection | none | angle, angleRate, body1/body2AnchorPoint |
| SliderJoint | `Slider` held at the centre of the one body that moves, or halfway between two that do: axis, min/maxSeparation (min > max frees it), stopBounce, stopErrorCorrection | sliderForce: +F on body2 and -F on body1 along the axis | separation, separationRate |
| UniversalJoint | `Universal`: free about axis1 and axis2, locked about their cross product | none | body1/body2AnchorPoint, body1/body2Axis |
| DoubleAxisHingeJoint | `DoubleAxisHinge`: axis1 limited by min/maxAngle1, axis2 free, velocity motors from desiredAngularVelocity1/2 and maxTorque1/2, suspensionForce and suspensionErrorCorrection as a spring along axis1 | none | hinge1/hinge2Angle and rates, body1/body2AnchorPoint, body1/body2Axis |
| MotorJoint | none | axis1/2/3Torque about motor1/2/3Axis for the first enabledAxes axes: +torque on body1, -torque on body2 | motor1/2/3Angle (computed when autoCalc is TRUE, else axis1/2/3Angle) and motor1/2/3AngleRate |

Each axis but motor1Axis rides a body after creation. anchorPoint and axis/axis1 ride body1
for body1's outputs and body2 for body2's. axis2 and motor3Axis ride body2 and
motor2Axis rides body1; motor1Axis stays put in the world (§37.4.9). Angles are measured from the bodies'
poses when the joint was built. body1AnchorPoint and body2AnchorPoint are
the anchor as it rides each body, and body1Axis and body2Axis are axis1 as
body1 carries it and axis2 as body2 carries it, each expressed in that body's
frame when the joint was built (§37.2.5.1).

`forceOutput` selects the outputs: `ALL` anywhere in the list posts all;
otherwise `NONE` (the default) or an empty list posts none, ignoring any other
names; otherwise the named fields are posted. An output is posted after a step
in which its value changed.

Before each frame's first substep the driver compares every joint's fields
with its constraint. Limit, stop, motor, suspension and softness changes go to
`PhysicsBackend::updateConstraint`. Anchor, axis and body changes rebuild the
constraint through `replaceConstraint`, and angles are then measured from the
bodies' current pose.

On Jolt every joint is one `JointConstraint`: a row for each translation and
rotation the joint locks, and one for a DoubleAxisHinge suspension. Rows are
hard, or soft as in [Constraint force mixing](#constraint-force-mixing). The
rows of one joint are solved together as one linear system, as ODE solves
them. On a lever long against the body's radius of gyration (a small ball far
from its anchor) the rows oppose each other so strongly that solving them one
after another does not converge in the solver's iterations, and the remainder
throws the body.

When a hinge or ball joint holds both anchors together, JoltBackend compares
each anchor's velocity at its own position. Measuring at a point across the
gap between them would add a torque whenever an earlier step left them
slightly apart. On four horizontal 4 m hinges carrying a load across their
axes, that torque could add thousands of joules in seconds.

Joints that share a dynamic body can oppose one another just as strongly.
For example, four 4 m links on vertical hinges should stay horizontal under
gravity. Solving one hinge at a time let the tip fall almost 10 m in six
seconds, even though the chain gained no energy.

`JointGroup` solves the locked rows and suspensions of a connected group
together. On an open chain only adjacent joints share a body. Ordering the
joints along the chain makes the matrix block tridiagonal, so the time and
memory for each solve grow linearly with chain length. A fixed or kinematic
support supplies motion without coupling separate chains. The backend
rebuilds the groups when connections, body participation or fixed status
change. Waking one member wakes the connected dynamic bodies.

Branches and loops use the same solve when the band spans at most eight
joints in breadth-first order, counting the current joint. A longer open
chain still spans only two. Wider groups use the per-joint solver and can
drift under load.

In a closed loop, including a chain pinned at both ends, multiple joints
can constrain the same direction. The solver starts each step without
replaying the loop's impulses and adds a small term to the matrix diagonal
to keep nearly redundant constraints stable. For the velocity solve of a
rigid loop with stationary supports, that term decreases with the square of
the joint count. This reduces drift under load as the loop grows. Moving
supports, springs and position corrections keep the stronger safeguard.

When a rigid chain runs between two stationary supports, it can run out of
slack. A nearly straight chain allows transverse velocities that would pull
it longer over a finite step. For chains of three or more bodies joined at
points, the second velocity iteration uses the first iteration's angular
rates to predict each arm at mid-step. The remaining iterations reuse those
arms. During position correction the solver limits how far a rotation can
move a distant anchor relative to a translation. This keeps small errors
from adding up to a large separation. It leaves the bodies' physical
inertias unchanged. Very long, taut chains can still sag as small errors
accumulate along the span.

Only errors in rigid constraints drive position correction. A soft joint
in the same group participates with its usual compliance and zero target
displacement. This limits how far a neighbouring pair of hinges can stretch
a spring while correcting their own positions. The spring still corrects
its own error through the velocity solve.

The velocity of a rotating anchor changes direction during a step. For a
soft point constraint the solver estimates the arm at the middle
of the step, using the angular velocity before replaying impulses. It uses
that arm both to predict spring displacement and to apply the reaction
torque. Using the initial tangent for the full step could add energy to a
swinging loop as its springs stretched. The prediction assumes a small turn
and a small spring displacement. If a soft joint would turn by more than
0.2 radians, its angular error exceeds 0.2 radians, or the gap exceeds 20%
of the root sum of squares of the moving arms’ lengths, the group uses the
current tangent instead.
Fast spins can still add energy when a body travels several link lengths
in a step.

Motors, stops and contacts remain separate from the group matrix. Jolt
corrects contact penetration after the joints in each position iteration.
A fast collision can therefore leave a temporary gap between anchors,
especially when a body moves a large distance in one step.

A UniversalJoint or DoubleAxisHingeJoint with both axes non-zero is a Hooke's
joint: one angular row about the cross product of axis1, carried by body1, and
axis2, carried by body2, keeps them perpendicular. The DoubleAxisHinge motors
turn about each axis as its body carries it now, so motor1 steers about axis1
while body2 spins about axis2. A zero axis locks the rotation about it. When
body1 is the world (only body2 resolves), axis1 rides the world. A
DoubleAxisHinge suspension then moves along that fixed axis, just as it
would with a fixed chassis as body1. The steering stop measures the swing
about axis1 in the same frame. Spinning the wheel about axis2 leaves both
the suspension direction and the steering limits unchanged.

The SingleAxisHinge, Slider and DoubleAxisHinge axis1 stops are ODE's
joint-limit rows. The backend applies each as an impulse before every step,
solved together with the joint's locked axes and made speculative: the rate
along the free axis may close at most the gap to a limit in one step, so the
body stops at it; past a limit the stop error correction pulls the overshoot
back per second; the stop bounce reverses that fraction of the incoming rate;
and the stop's constraint force mixing softens it. The impulse only ever
pushes back inside the range.

## Events and contacts

The system steps in a post-cascade hook, once the timestamp's ROUTEs have
settled (§37.2.2.1), and drains its events in the same timestamp. A write to a
RigidBody's position, orientation, linearVelocity or angularVelocity that
differs from the last reported value moves or re-launches the body before the
step (§37.4.10).

After stepping, the system posts RigidBody position and orientation, and
linearVelocity and angularVelocity when they changed. Each collidable of the
body receives translation and rotation equal to the body pose composed with its
recorded offset; TransformSystem treats CollidableShape and CollidableOffset as
translation and rotation frames, so a collidable placed in the scene draws
where its body is. The extractor does not walk a RigidBodyCollection, whose
children are not renderable (§37.4.11), or a CollisionSensor's collider; with
`MeshBuildOptions::emitCollisionProxies` it emits that geometry as
`RenderItem::Role::CollisionProxy` items (see [Extract](extract.md)). Authored
ROUTEs can still drive other transforms from the body's outputs.

`PhysicsSystem` drains contacts after each stepping tick and looks up both
body handles in that world's index. A contact with an unknown handle
increments `unmappedContactCount()` even when no sensor is attached. With a
sensor attached, the system resolves the scene nodes and `ContactReporter`
emits CollisionSensor contacts, intersections, and isActive.

A contact's geometry is the CollidableShape of the part it touched. A
CollidableOffset in a CollisionCollection watches the CollidableShapes inside
it. Reports are read-only. The solver receives no feedback from them (§37.4.5).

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
| `body1`, `body2` | The RigidBodies; null for a [collidable without a body](#collidables-without-a-body) |
| `geometry1`, `geometry2` | The CollidableShapes |
| `ids` | The nodes' identities from when the pair met, which stay valid names for a node that has left the scene |
| `position`, `normal`, `depth` | Those of the tick's strongest contact, in world coordinates; the normal points from body1 to body2 |
| `impulse` | The impulse along the normal that kept them apart, in N s, summed over the tick's steps, without friction. A rebound is part of it |
| `approachSpeed` | The highest speed at which the touching points closed along the normal, before a step stopped them |

`approachSpeed` tells an impact from a resting contact: a body at rest closes at no more than the
speed gravity adds in a step, while its `impulse` is its weight times the time stepped. An impact
can spread its impulse over a few steps, and so over two ticks.

Jolt reports pairs that are only close, up to 0.02 m apart. A pair begins to touch when the solver
first pushes it apart or finds it overlapping, and parts when Jolt stops reporting it. Bodies asleep
on each other keep touching, with impulse 0. In a tick that takes no step, what touches is
`Touching` with impulse 0, so a host that ticks faster than `fixedStep` sees each impact once.
Two bodies a joint holds do not collide and have no entry. The impulse is that of the engine's
contacts; [Contacts from the scene](#contacts-from-the-scene) are not part of it.

Jolt has no callback after its solver. `runtime/physics/jolt/jolt-contact-impulses.patch` adds
`ContactListener::OnContactSolved`, called for each contact whose
`ContactSettings::mImpulseUserData` the listener set.

## Drawing a body

| Way | When |
|---|---|
| Place the body's CollidableShape in the scene with USE | The picture is the collision shape. It draws where the body is, with nothing to route |
| ROUTE the body's `position` to a Transform's `translation`, and `orientation` to its `rotation` | The picture is another model |

A ROUTE carries world coordinates, so the Transform belongs where its parent's coordinates are the
world's: at the root, or below grouping nodes without a transform. A host adds the two ROUTEs to
a running scene with `x3d_session_add_route` or, in Rust, `Session::follow_body`. Neither way needs the host to
read body states and write Transforms each frame.

## Contacts from the scene

Contact nodes sent to `RigidBodyCollection.set_contacts` (§37.4.11) act on the
next tick that steps, before each of its steps, and are then dropped; the
latest event of a tick replaces earlier ones. `ContactSolver` reads each
body's centre of mass, velocities, inverse mass and inertia, and the
accelerations the step adds (gravity and accumulated force), through
`PhysicsBackend::getBodyDynamics`, solves the contacts as sequential impulses
over `iterations` passes, and applies the result with `applyImpulse`.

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

`lastAppliedContactCount()` reports the Contacts the last stepping tick
applied; `ignoredContactCount()` counts those left out (no body of the
collection, a zero normal, or no movable body). These contacts add to the
engine's own collisions; routing a CollisionSensor's contacts back in applies
them twice (§37.4.5 leaves that undefined).

The engine boundary is recorded in
[ADR-0019](../../explanation/decisions/0019-physics-seam.md).

## Value limits

Values outside these limits are clamped, and a value that is not a number reads
as 0, so that one body or joint cannot stop the others. `JoltBackend` applies
all but the first.

| Value | Limit |
|---|---|
| `iterations` | 1000 (`kMaxSolverIterations`) |
| Positions and anchors | 1e9 m per axis; an anchor stays within 1e5 m of each body's centre of mass |
| Shape dimensions | 1e-4 m up to 1e6 m from the shape's origin on a moving body, 1e7 m on a fixed one |
| `mass` | 1e-12 to 1e12 kg; 0 or less takes the shape's mass at 1000 kg/m³, or that of the solid box around a surface without a volume |
| `inertia` | Used while finite and positive definite in single precision, with its symmetric part; otherwise derived from the shape |
| `centerOfMass` | 32 times the shape's extent |
| Forces and torques | An acceleration of 1e9 m/s² or rad/s² |
| Constraint force mixing | 1e-12 to 1e9 when above 0 |
| Friction coefficients, `slipFactors` | 0 to 1e9 |

Values within these limits can still overflow the solver when they are combined.
A body whose solved velocity is not finite is stopped for that step, and a
position correction that is not finite is dropped, so poses stay finite. The
smallest principal moment of inertia is kept positive when rounding loses it.
Jolt itself asserts in these cases; `runtime/physics/jolt/jolt-finite-bodies.patch`
changes that in the fetched source.

## Related

- [Architecture](../../explanation/architecture.md)
- [ADR-0001: External-Code Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [CLI suite](cli-suite.md)

---
title: Rigid-body physics
summary: "X3D §37 rigid-body dynamics via a engine-agnostic seam + a flag-gated Jolt example backend; sim traces it."
tags: [subsystem, physics, seam, jolt]
updated: 2026-12-03
related:
  - ../../explanation/architecture.md
  - ../../explanation/decisions/0019-physics-seam.md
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
| `runtime/physics/PhysicsSystem.hpp` | Node enrollment, parameter mapping, stepping, and pose events |
| `runtime/physics/JointDriver.hpp` | Joint constraints, run-time joint changes, joint forces, and joint outputs |
| `runtime/physics/ContactReporter.hpp` | CollisionSensor output from resolved contacts |
| `runtime/physics/jolt/JoltBackend.cpp` | Jolt implementation |
| `cmake/x3d/backends.cmake` | Optional backend build |

## Backend configuration

Enable `X3D_CPP_BUILD_PHYSICS` to fetch and build Jolt. Jolt dependencies stay
private to `x3d_physics_jolt`; the default SDK build does not fetch it.
`tools/x3d-cli/sim_runtime.hpp` attaches the Jolt-backed system when linked.

Jolt defaults to a single-threaded job system. Passing a nonzero worker count
selects a thread pool; deterministic comparisons require a fixed count.
World capacity is 1024 bodies with bounded contact storage, and one collision
substep is used per frame. Fast bodies can tunnel. Jolt's own per-body damping
is zeroed; the only damping is the autoDamp force.

## Node mapping

`PhysicsSystem::attach` creates a backend world per RigidBodyCollection and
maps supported CollidableShape geometry to shape descriptors. Bodies with
unsupported geometry are excluded and counted by `droppedBodyCount()`. A body
whose `geometry` field is empty still moves under the collection's forces but
collides with nothing (a Jolt `GHOST` object layer); its mass shape is its
`massDensityModel` Box, Sphere or Cylinder, else a unit sphere.
Collection and body fields configure mass, pose, velocities, gravity, forces,
damping, and sleeping through backend parameters. Each body's collidables are
recorded with their authored translation and rotation, which are their offset
from the body's centre (§37.3.1).

Joints are described under [Joints](#joints).

Solver fields cross the seam only when different from their X3D defaults,
leaving backend defaults intact otherwise. See `PhysicsSystem::attach` for
the field-to-parameter mapping and the
[findings register](https://github.com/delta9000/x3d-cpp/blob/main/docs/conformance/findings.yaml) for remaining §37 gaps.

## Joints

`JointDriver` builds one record per joint in a collection. A joint with only
one resolvable body binds that body to the world. Angles, rates and limits are
body1's rotation relative to body2, and separations are body2's displacement
relative to body1 along the axis.

| Joint | Backend constraint | Applied by the system | Outputs |
|---|---|---|---|
| BallJoint | `Ball` at anchorPoint | none | body1/body2AnchorPoint |
| SingleAxisHingeJoint | `Hinge`: axis, min/maxAngle, stopBounce, stopErrorCorrection | none | angle, angleRate, body1/body2AnchorPoint |
| SliderJoint | `Slider` through body1's centre: axis, min/maxSeparation (min > max frees it), stopBounce, stopErrorCorrection | sliderForce: +F on body2 and -F on body1 along the axis | separation, separationRate |
| UniversalJoint | `Universal`: free about axis1 and axis2, locked about their cross product | none | body1/body2AnchorPoint, body1/body2Axis |
| DoubleAxisHingeJoint | `DoubleAxisHinge`: axis1 limited by min/maxAngle1, axis2 free, velocity motors from desiredAngularVelocity1/2 and maxTorque1/2, suspensionForce and suspensionErrorCorrection as a spring along axis1 | none | hinge1/hinge2Angle and rates, body1/body2AnchorPoint, body1/body2Axis |
| MotorJoint | none | axis1/2/3Torque about motor1/2/3Axis for the first enabledAxes axes: +torque on body1, -torque on body2 | motor1/2/3Angle (computed when autoCalc is TRUE, else axis1/2/3Angle) and motor1/2/3AngleRate |

Each axis rides a body after creation. anchorPoint and axis/axis1 ride body1
for body1's outputs and body2 for body2's. axis2 and motor3Axis ride body2;
motor1Axis and motor2Axis ride body1. Angles are measured from the bodies'
poses when the joint was built. body1AnchorPoint and body2AnchorPoint are
the anchor as it rides each body, expressed in that body's frame when the
joint was built.

`forceOutput` selects the outputs: `ALL` anywhere in the list posts all;
otherwise `NONE` (the default) or an empty list posts none, ignoring any other
names; otherwise the named fields are posted. An output is posted after a step
in which its value changed.

Before each frame's first substep the driver compares every joint's fields
with its constraint. Limit, stop, motor and suspension changes go to
`PhysicsBackend::updateConstraint`. Anchor, axis and body changes rebuild the
constraint through `replaceConstraint`, and angles are then measured from the
bodies' current pose.

On Jolt, a nonzero stopBounce turns a hinge or slider stop into a soft limit
(damping 1 - stopBounce, frequency 30 Hz x stopErrorCorrection); a zero
stopBounce keeps a hard stop. Universal and DoubleAxisHinge use a six-DOF
constraint with pyramid swing limits. Hinge limits reverse sign to match
Jolt's angle convention.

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
children are not renderable (§37.4.11). Authored ROUTEs can still drive other
transforms from the body's outputs.
`ContactReporter` resolves engine contacts to native nodes and emits
CollisionSensor contacts, intersections, and isActive. Reports are read-only;
contacts are not fed back to the solver (§37.4.5).

The engine boundary is recorded in
[ADR-0019](../../explanation/decisions/0019-physics-seam.md).

## Related

- [Architecture](../../explanation/architecture.md)
- [ADR-0001: External-Code Firewall](../../explanation/decisions/0001-ext-firewall.md)
- [CLI suite](cli-suite.md)

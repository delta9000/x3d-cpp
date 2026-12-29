---
title: Jolt physics backend
summary: "The Jolt backend of the rigid-body simulation: building it, options, shapes, native queries, joint solving, value limits and patches."
tags: [subsystem, physics, jolt]
updated: 2026-12-29
related:
  - physics.md
  - physics-contacts.md
  - ../../explanation/decisions/0019-physics-seam.md
  - ../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md
---

# Jolt physics backend

`JoltBackend` implements the `PhysicsBackend` interface of [rigid-body physics](physics.md) on
[Jolt Physics](https://github.com/jrouwe/JoltPhysics).

## Key files

| Source | Role |
|---|---|
| `runtime/physics/jolt/JoltBackendDetail.hpp` | Private backend and per-world state |
| `runtime/physics/jolt/JoltWorld.cpp` | Jolt lifetime, collision layers, solver settings and stepping |
| `runtime/physics/jolt/JoltBodies.cpp` | Bodies, shapes, mass properties and motion |
| `runtime/physics/jolt/JoltJoints.cpp` | Joint constraints, motors, springs and stops |
| `runtime/physics/jolt/JoltContacts.cpp` | Contact response, collection and reporting |
| `runtime/physics/jolt/JointConstraint.cpp` | A joint: its locked rows, suspension and motors (Jolt constraint) |
| `runtime/physics/jolt/JointGroup.cpp` | Grouping and coupled solves for joints that share dynamic bodies |
| `include/x3d/physics.hpp` | Facade for `x3d_cpp::physics_jolt`: `JoltBackend`, `JoltOptions`, `makeJoltBackend` |
| `cmake/x3d/backends.cmake` | Optional backend build and install |
| `runtime/physics/jolt/*.patch` | [Changes to Jolt](#changes-to-jolt) |

## Build and options

Enable `X3D_CPP_BUILD_PHYSICS` to fetch and build Jolt. A C++ host links
`x3d_cpp::physics_jolt` and includes `x3d/physics.hpp`; Jolt's headers stay
private to the backend. The C library links the backend when it is built. The default SDK
build does not fetch Jolt.

| `JoltOptions` field | Default | Meaning |
|---|---|---|
| `workerThreads` | 0 | 0: single-threaded, host-independent job system; N: a pool of N workers |
| `maxBodiesPerWorld` | 1024 | Bodies, body pairs and contact constraints per RigidBodyCollection |
| `tempAllocatorBytes` | 0 | Per-step scratch memory; 0 sizes it at 10 KiB per body, at least 10 MiB |

A body past `maxBodiesPerWorld` is not added; `droppedBodyCount()` counts it with the bodies
whose collidables have no surface.

| Behavior | On Jolt |
|---|---|
| Fast bodies | One collision step runs for each integrator step, so they can tunnel |
| Damping | Jolt's own damping of each body is zero. The only damping is the autoDamp force |
| Sleep | Jolt never puts a body to sleep by itself; [the system decides](physics.md#sleeping) |
| Determinism | Jolt is built cross-platform deterministic, without fused multiply-add or float contraction. With the single-threaded job system the same scene, options and tick timestamps give bit-identical body states on every run, compiler and host. A worker pool is deterministic only for a fixed worker count |
| Speeds | At most 1e5 m/s and 1e4 rad/s, far above Jolt's defaults (500 m/s and 47 rad/s), only to keep a hostile scene's motion finite |

## Shapes

| Shape | Jolt shape |
|---|---|
| Box, Sphere, Cylinder | `BoxShape`, `SphereShape`, `CylinderShape` |
| Triangle mesh, fixed body | `MeshShape` with the exact triangles; it stays exact when the body turns kinematic |
| Triangle mesh, moving body | `ConvexHullShape` of its points (Jolt collides a triangle mesh only against convex shapes) |
| Several parts | `StaticCompoundShape`; each leaf carries its part index, which a contact reports |

A zero `centerOfMass` keeps the shape's own centre of mass (the volume centroid
of a hull or compound); a non-zero one places it at that body-local point.

## Native world queries

For worlds the host steps directly, keep the optional `NativePhysics`
interface alongside `PhysicsBackend`. Both belong to the same engine. For
example, with `x3d/physics.hpp` and a world created by `backend`:

```cpp
x3d::sdk::JoltBackend backend;
x3d::runtime::NativePhysics &native = backend.nativePhysics();
auto world = backend.createWorld({0, -9.81f, 0});
// Add bodies, then query between steps.
x3d::runtime::SegmentHit hit;
if (native.castSegment(world, {0, 2, 0}, {0, -3, 0}, hit)) {
  // hit.fraction * 3 is the distance in metres along this segment.
}
```

The cast tests physical shapes in world space. Pass a body handle after
`hit` to ignore it. A start inside a solid returns fraction zero with a
zero normal. On a miss the previous output remains intact.

Call `native.setConstraintContacts(world, joint, true)` on **each** joint
joining a pair to allow normal collision response. A slider can then carry
a transverse load while contact stops motion along the free axis.
`native.getConstraintImpulse(world, joint, impulse)` reports the last
velocity solve's reaction on body A in N s, including stops. Divide by
that step's duration to obtain the mean force. A sleeping step has no
sample. Contact impulses are reported separately.

Use `native.drainContactsWithLinearSpeeds(world, contacts, speeds)` in
place of the regular drain when comparing impact speeds. A rotating box
can have positive `contacts[i].approachSpeed` while its centre of mass
is stationary and `speeds[i]` is zero. Both drains consume the same
records, so leave draining to `PhysicsSystem` for session-managed worlds.
These operations add no X3D fields.

## Joints

Every joint is one `JointConstraint`: a row for each translation and rotation the joint locks, and
one for a DoubleAxisHinge suspension. A Hooke's joint has one angular row, about the cross product
of its axes. Rows are hard, or soft as in
[constraint force mixing](physics-contacts.md#constraint-force-mixing).

### One joint

The rows of a joint are solved together as one linear system, as ODE solves them. On a lever long
against the body's radius of gyration, such as a small ball far from its anchor, the rows oppose
each other strongly. Solving them one after another does not converge in the solver's iterations,
and the remainder throws the body.

When a hinge or ball joint holds both anchors together, the backend compares each anchor's velocity
at its own position. Measuring at a point across the gap between them would add a torque whenever an
earlier step left them slightly apart. On four horizontal 4 m hinges carrying a load across their
axes, that torque could add thousands of joules in seconds.

### Chains and loops

Joints that share a dynamic body oppose one another just as strongly. Four 4 m links on vertical
hinges should stay horizontal under gravity; solving one hinge at a time let the tip fall almost
10 m in six seconds. `JointGroup` therefore solves the locked rows and suspensions of a connected
group together.

| Group | Solved |
|---|---|
| Open chain | Together. Only adjacent joints share a body, so the matrix is block tridiagonal, and the time and memory of a solve grow linearly with the chain's length |
| Branches and loops that span at most eight joints in breadth-first order, counting the current one | Together, with the same solve |
| Wider groups | Joint by joint. They can drift under load |

- A fixed or kinematic support supplies motion without coupling separate chains.
- The groups are rebuilt when connections, body participation or fixed status change.
- Waking one member wakes the connected dynamic bodies.

In a closed loop, including a chain pinned at both ends, several joints can constrain the same
direction. The solver starts each step without replaying the loop's impulses and adds a small term
to the matrix diagonal to keep nearly redundant constraints stable. For the velocity solve of a rigid
loop with stationary supports, that term decreases with the square of the joint count, which reduces
drift under load as the loop grows. Moving supports, springs and position corrections keep the
stronger safeguard.

Only errors in rigid constraints drive position correction. A soft joint in the group takes part with
its usual compliance and zero target displacement, which limits how far neighbouring hinges stretch a
spring while they correct their own positions. The spring corrects its own error in the velocity
solve.

### Stops and motors

Motors, stops and contacts stay out of the group matrix. Jolt corrects contact penetration after the
joints in each position iteration, so a fast collision can leave a temporary gap between anchors,
above all when a body moves far in one step.

The stops of SingleAxisHingeJoint, SliderJoint and DoubleAxisHingeJoint axis1 are ODE's joint-limit
rows. The backend applies each as an impulse before every step, solved together with the joint's
locked axes. The impulse only pushes back inside the range.

| Part | Effect |
|---|---|
| The limit | The rate along the free axis may close at most the gap to it in one step, so the body stops at it |
| Stop error correction | Pulls an overshoot back per second |
| Stop bounce | Reverses that fraction of the incoming rate |
| Stop constraint force mixing | Softens the stop |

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

Values within these limits can still overflow the solver when they are combined. A body whose
solved velocity is not finite is stopped for that step, and a position correction that is not
finite is dropped, so poses stay finite. The smallest principal moment of inertia is kept positive
when rounding loses it.

## Changes to Jolt

The build applies these patches from `runtime/physics/jolt/` to the fetched Jolt v5.5.0 source. The
friction patch needs the soft-contact one before it, and the impulse patch goes on last.

| Patch | Adds or changes | Why |
|---|---|---|
| `jolt-soft-contacts.patch` | `ContactSettings::mNormalSpringSettings` and `mNormalSpringMaxPenetration`, which the non-penetration constraint uses in the velocity solver. A soft contact stays out of the position solver | Jolt has no soft contacts ([ADR-0109](../../explanation/decisions/0109-constraint-force-mixing-on-jolt.md)) |
| `jolt-contact-friction.patch` | `mFrictionDirection`, `mCombinedFriction2`, `mFrictionSlip1` and `mFrictionSlip2` in `ContactSettings` | Jolt has one friction coefficient per contact, no slip, and friction axes of its own choice |
| `jolt-sphere-contact.patch` | Position correction finds the surface of a sphere along the contact normal from its radius | A cached point on the rotating surface could hide penetration, or turn a sliding sphere as it was lifted out of a floor. Friction still turns the sphere. Compound shapes and an offset centre of mass keep their contact levers |
| `jolt-finite-bodies.patch` | Bodies stay finite when the solver overflows | Jolt asserts in these cases |
| `jolt-contact-impulses.patch` | `ContactListener::OnContactSolved`, called for each contact whose `ContactSettings::mImpulseUserData` the listener set | Jolt has no callback after its solver, which [contacts for the host](physics-contacts.md#contacts-for-the-host) need |

## Related

- [Rigid-body physics](physics.md)
- [Physics contacts](physics-contacts.md)
- [ADR-0019: Physics seam](../../explanation/decisions/0019-physics-seam.md)

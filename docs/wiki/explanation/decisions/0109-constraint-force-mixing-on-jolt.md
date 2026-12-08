---
title: "ADR-0109: Constraint force mixing on Jolt through a contact-spring patch and six-DOF joints"
summary: RigidBodyCollection constantForceMix and errorCorrection soften engine contacts and joints as ODE's do. Jolt gets a small vendored patch for soft contacts; every joint becomes a six-DOF constraint whose locked axes take Jolt's own springs; stops are ODE limit rows.
tags: [adr, physics, jolt]
updated: 2026-12-08
related:
  - ../../reference/subsystems/physics.md
  - 0019-physics-seam.md
  - 0104-collision-shapes-and-sleep.md
---

# ADR-0109: Constraint force mixing on Jolt through a contact-spring patch and six-DOF joints

## Status

Accepted; amended 2026-12-08: a UniversalJoint or DoubleAxisHingeJoint with both
axes adds a second constraint, `HookeConstraint`, for its rotation (see the
Joints row).

## Context

§37.4.11 takes constantForceMix and errorCorrection from ODE: together they
make "joints and bodies a fraction springy", up to spring-driven or spongy
connections. Over a step h, ODE's row with constraint force mixing CFM and
error reduction ERP is a spring of stiffness ERP / (h CFM) and damping
(1 - ERP) / CFM. §37.4.4 lets a CollisionCollection replace both for contacts.

Jolt v5.5.0 has springs on six-DOF limits and position motors, but its contact
constraints have no softness term, and its hinge, slider and point constraints
take springs only on their limits.

## Decision

| Piece | Behaviour |
|---|---|
| Contacts | `runtime/physics/jolt/jolt-soft-contacts.patch` gives `ContactSettings` a normal spring and a cap on the penetration it acts on. A contact with a spring solves its non-penetration row as Jolt's soft constraint, and the position solver leaves it alone. The build applies the patch to the fetched source, like `tinyusdz.patch` |
| Contact softness | `PhysicsBackend::setContactSoftness` carries CFM, ERP and maxCorrectionSpeed per world; the contact listener sets the spring on each contact |
| Stiff contacts | A contact spring stiffer than m / h² (m the pair's reduced mass) stays rigid |
| Joints | Every joint is one six-DOF constraint. A locked translation is a spring limit and a locked rotation a position motor, both with the ODE spring. A UniversalJoint or DoubleAxisHingeJoint with both axes leaves its rotation to `HookeConstraint`, one angular row that keeps axis1 perpendicular to axis2, hard or with the same spring, because a six-DOF twist lock or position motor lets the axes drift once both turn |
| Stops | SingleAxisHinge, Slider and DoubleAxisHinge stops are ODE limit rows: an impulse before each step, solved with the joint's locked axes, softened by the stop's CFM |
| Changes | A run-time change to CFM or ERP updates the spring in place from the next step |

The patch touches four Jolt files and leaves every existing contact unchanged
while its spring has no stiffness.

## Consequences

- A load F makes a contact or joint give by h CFM F / ERP, as in ODE, and
  spongy or spring-driven contacts and joints work as §37.4.11 describes.
- A Jolt upgrade must carry the patch forward; the configure step fails when it
  no longer applies.
- Contacts that the step cannot resolve as a spring stay rigid. With the
  defaults this covers bodies under 133 kg, whose own weight would sink them
  less than g h², and it keeps the implicit step from turning impact
  penetration into a rebound.
- Jolt's hinge, slider and point constraints are no longer used; a backend
  other than Jolt maps the same `ConstraintDesc` fields.

## Related

- [Rigid-body physics](../../reference/subsystems/physics.md)
- [ADR-0019: Physics seam](0019-physics-seam.md)
- [ADR-0104: Collision shapes come from rendered geometry; the system decides sleep](0104-collision-shapes-and-sleep.md)

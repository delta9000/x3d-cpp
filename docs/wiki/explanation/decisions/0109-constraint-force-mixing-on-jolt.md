---
title: "ADR-0109: Constraint force mixing on Jolt through a contact-spring patch and a joint constraint"
summary: constantForceMix and errorCorrection soften contacts and joints as in ODE, through a small vendored Jolt patch.
tags: [adr, physics, jolt]
updated: 2026-12-25
related:
  - ../../reference/subsystems/physics-contacts.md
  - ../../reference/subsystems/physics-jolt.md
  - 0019-physics-seam.md
  - 0104-collision-shapes-and-sleep.md
---

# ADR-0109: Constraint force mixing on Jolt through a contact-spring patch and a joint constraint

## Status

Accepted; amended 2026-12-25: a joint is one `JointConstraint`, which solves its
locked rows together, in place of Jolt's six-DOF constraint, and a stiff joint
stays rigid as a stiff contact does (see the Joints rows).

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
| Joints | Every joint is one `JointConstraint`, a Jolt constraint of ours with a row per locked translation and rotation, hard or with the ODE spring, solved together as one linear system. A UniversalJoint or DoubleAxisHingeJoint with both axes has one angular row that keeps axis1 perpendicular to axis2 |
| Stiff joints | A joint spring stiffer than m / h² (m the bodies' reduced mass) stays rigid, like a contact's |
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
- Jolt's six-DOF constraint solves soft rows one after another. A small body on
  a long lever then never converges and gains energy without bound: a 1 kg ball
  on a 4 m BallJoint reached 100,000 m/s at the default settings. Solving the
  rows together removes this for one joint. The backend now extends the solve
  across [chains of joints](../../reference/subsystems/physics-jolt.md#chains-and-loops)
  because adjacent joints on long levers can oppose one another in the same way.
- Jolt's own joint constraints are not used; a backend
  other than Jolt maps the same `ConstraintDesc` fields.

## Related

- [Physics contacts](../../reference/subsystems/physics-contacts.md)
- [Jolt physics backend](../../reference/subsystems/physics-jolt.md)
- [ADR-0019: Physics seam](0019-physics-seam.md)
- [ADR-0104: Collision shapes come from rendered geometry; the system decides sleep](0104-collision-shapes-and-sleep.md)

---
title: "ADR-0034: Environmental Sensor Activation Under Switch/LOD"
summary: Environmental sensors run only while a path of chosen Switch and LOD children reaches them; Scripts and time nodes always run.
tags: [adr, sensors, switch, lod, traversal, conformance]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/system-viewdependent.md
---

# ADR-0034: Environmental Sensor Activation Under Switch/LOD

## Status

Accepted (2026-06-25)

## Context

§22.4 activates environmental sensors when they are "inserted into" the
transformation hierarchy and never says whether an unchosen Switch child or LOD
level counts. §10.4.3 says events still reach such children. Xj3D and BS Contact
stop these sensors, Vivaty does not. Without a rule, a ProximitySensor in a hidden
branch could fire although nothing around it was drawn.

## Decision

A node is active when at least one path from a scene root reaches it through the
chosen child of every Switch and the current level of every LOD. A node used in
several places is active if any of its paths is.

- ProximitySensor, VisibilitySensor and TransformSensor run only while active.
  Leaving sends `isActive` FALSE and `exitTime` once. Returning evaluates the
  sensor in that tick.
- Scripts and time-dependent nodes keep running in unchosen branches, as §10.4.3
  requires.

## Consequences

- Sensors agree with what is drawn.
- `ViewDependentSystem` has to work out which sensors are reachable each tick.
- X3D 4.1 does not settle the question, so this remains a reading.

## Related

- [Architecture](../architecture.md)
- [View-dependent system](../../reference/subsystems/system-viewdependent.md)

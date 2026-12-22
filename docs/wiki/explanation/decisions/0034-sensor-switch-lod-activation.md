---
title: "ADR-0034: Environmental Sensor Activation Under Switch/LOD"
summary: "An environmental sensor reachable only through a non-selected Switch child or inactive LOD level is treated as removed from the transformation hierarchy (deactivated); Script and time-dependent nodes are not gated."
tags: [adr, sensors, switch, lod, traversal, conformance]
updated: 2026-12-12
related:
  - ../architecture.md
  - ../../reference/subsystems/system-viewdependent.md
  - ../../../conformance/findings.yaml
---

# ADR-0034: Environmental Sensor Activation Under Switch/LOD

## Status

Accepted — 2026-06-25. Implemented for `SENSOR-SWITCH` / ENV-06 in `ViewDependentSystem::update`
(active-path reachability from `ctx.sceneRoots()`).

## Context

§22.4/§22.4.3 define environmental-sensor activation via being "inserted into / removed from the
transformation hierarchy", but never say whether a non-selected `Switch` child or inactive `LOD` level
counts as "in" it. §10.4.3 (`grouping.md:222`) pulls the other way for *event routing*: a TimeSensor
in a dead branch keeps ticking. Implementations split — Xj3D/Contact cull such sensors; Vivaty does
not. Open since 2009 (Parisi/Puk).

Originally, `attachViewDependent()` enrolled sensors in every branch, and
`ViewDependentSystem::update` ticked them all. A ProximitySensor in a hidden Switch
child could still fire. The render walk
in `runtime/extract/SceneExtractor.cpp` uses `traversedChild()` to visit only the selected
Switch child or LOD level.

## Decision

Define an **active transformation path**: a path from a scene root to the node that, at every `Switch`
ancestor, enters `children[whichChoice]` (none if `whichChoice < 0` or out of range), and at every
`LOD` ancestor, enters the selected level. A node is **in the active transformation hierarchy** iff at
least one active path reaches it (union over DEF/USE, consistent with the existing union-of-boxes rule).

- **ProximitySensor / VisibilitySensor / TransformSensor** tick only while in the active hierarchy.
    - active→inactive edge (branch deselected / LOD level changes away): treated as *removed* — if
    active, `deactivateIfActive()` in `runtime/events/ViewDependentSystem.cpp` sets
    `isActive=FALSE` and emits `exitTime` once. Further events are suppressed.
    - inactive→active edge (branch reselected): treated as *inserted* — re-evaluate this tick; emit
    `isActive=TRUE` + `enterTime` if the condition holds; reset the change-gate state.
- **Script and time-dependent nodes are NOT gated** — they keep initializing, running, and routing
  events in a dead branch, per §10.4.3.

This is the line that reconciles §10.4.3 (event routing) with §22 (viewer-relative activation, which
requires an instantiated coordinate system a non-traversed branch does not have).

## Consequences

**Positive:**

- Removes the render-vs-sensor asymmetry; matches Xj3D/Contact and the natural reading of "removed
  from the transformation hierarchy".
- Deterministic `isActive`/`enterTime`/`exitTime` edges on branch selection changes.

**Trade-offs:**

- Sensor enrolment must become reachability-aware (gate on the visibility-aware walk, or have
  `worldTransform` report active-path membership) — more bookkeeping per tick.
- Multiply-instanced sensors with mixed active/inactive paths use strict union (the chosen convention).

## X3D 4.1 alignment

Unresolved upstream (open since 2009; never landed). The engine adopts the Xj3D/Contact reading ahead
of the spec; an upstream erratum (a §22.2 clause cross-referencing §10.4.3/§23.4.3) is owed.

## Related

- [Architecture](../architecture.md)
- [View-Dependent System](../../reference/subsystems/system-viewdependent.md)

---
title: "ADR-0031: SCP Frames for Collinear and Coincident Extrusion Spines"
summary: An Extrusion whose spine is a straight line takes its cross-section frame from §13.3.5.4.3; fewer than two distinct points draw nothing.
tags: [adr, geometry, extrusion, scp, determinism, conformance]
updated: 2026-12-23
related:
  - ../architecture.md
  - ../../reference/subsystems/extract.md
---

# ADR-0031: SCP Frames for Collinear and Coincident Extrusion Spines

## Status

Accepted (2026-06-25). Revised 2026-12-08: straight spines follow §13.3.5.4.3 instead
of a projected model axis.

## Context

Extrusion places its cross-section at each spine point in a plane computed from the
neighbouring points (§13.3.5.3). Three points on one line do not define that
plane's axes, and every two-point spine is such a line.

§13.3.5.4.3 settles it: the cross-section takes the rotation that turns +Y onto the
first segment, or 180 degrees about Z when that segment points along -Y. This record
first chose another rule, which gave a different result for spines outside the XY
plane. The Extrusion spec model found the difference.

## Decision

| Spine | Rule |
|---|---|
| Fewer than two distinct points | The mesh is empty |
| All points on one line | The §13.3.5.4.3 rotation at every point |
| Repeated points in a row | Treated as one point, and each copy gets its frame (§13.3.5.4.4) |

## Consequences

- The clause text fixes the frame for every spine.
- Content written against the first rule can turn its cross-section about the
  spine, by up to 90 degrees for a spine along Z.

## Related

- [Architecture](../architecture.md)
- [Extraction pipeline](../../reference/subsystems/extract.md)

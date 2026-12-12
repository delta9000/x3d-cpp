---
title: "ADR-0031: SCP Frames for Collinear and Coincident Extrusion Spines"
summary: "A wholly collinear Extrusion spine takes, at every point, the rotation of +Y onto its first segment (§13.3.5.4.3); spines with fewer than 2 distinct points render nothing."
tags: [adr, geometry, extrusion, scp, determinism, conformance]
updated: 2026-12-08
related:
  - ../architecture.md
  - ../../reference/subsystems/extract.md
  - ../../../conformance/findings.yaml
---

# ADR-0031: SCP Frames for Collinear and Coincident Extrusion Spines

## Status

Accepted 2026-06-25. Revised 2026-12-08: the in-plane rule for collinear spines is the one
§13.3.5.4.3 states, replacing the projected-model-axes rule first adopted here.

## Context

Extrusion builds a spine-aligned cross-section plane (SCP) per spine point from its neighbours
(§13.3.5.3). The general rule leaves no Z axis where every three consecutive points are collinear,
which includes every 2-point spine. §13.3.5.4.5 says only that the SCPs of a 2-distinct-point spine
are perpendicular to the spine, and that fewer than 2 distinct points render nothing.

The first version of this ADR read §13.3.5.4.5 alone, took the in-plane axes to be free, and
pinned them by projecting the model Z axis onto the SCP. §13.3.5.4.3 of 4.0 already settles them:
for a wholly collinear spine every SCP is the rotation taking +Y to the first segment
`spine[k] - spine[0]` (`k` the first point not coincident with `spine[0]`), or 180 degrees about Z
when that segment points along -Y. The two rules agree when the spine lies in the XY plane and
differ otherwise; the Extrusion spec model (`tests/spec_models/geometry3d_extrusion.py`, rule
`spine-collinear`) found the difference on spines along Z.

## Decision

1. **Cull** when fewer than 2 distinct (coincident-collapsed) spine points remain: the mesh is empty.
2. **Collinear spines** use the §13.3.5.4.3 rotation of +Y onto the first segment at every point.
3. **Coincident consecutive points** are merged before the SCPs are computed, so each copy gets the
   SCP of the merged point (§13.3.5.4.4).

## Consequences

- Every spine has one SCP per point fixed by the clause text, with no engine convention left.
- Content authored against the projected-axes rule with a collinear spine that leaves the XY plane
  turns its cross-section about the spine (by up to 90 degrees for a spine along Z).

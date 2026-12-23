---
title: "ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam"
summary: NURBS tessellation is part of the mesh builder, not a plug-in, because the standard fixes the result and it needs no I/O.
tags: [adr, nurbs, extract, mesh-builder, tessellation, geometry, seam]
updated: 2026-12-23
related:
  - 0088-nurbs-trim-triangulation.md
  - 0022-scriptengine-second-backend-swap-test.md
  - 0001-ext-firewall.md
  - ../../reference/subsystems/extract.md
  - 0015-extraction-pull-per-path.md
---

# ADR-0040: NURBS Curve + Patch Tessellation is First-Party, Not a Seam

## Status

Accepted (2026-06-27). Trimmed, swept and swung surfaces followed in
[ADR-0088](0088-nurbs-trim-triangulation.md).

## Context

`NurbsCurve` and `NurbsPatchSurface` were parsed and never drawn. They could be
tessellated in the mesh builder, or through a plug-in interface with two backends
as in [ADR-0022](0022-scriptengine-second-backend-swap-test.md).

A plug-in interface is worth its cost when the work needs something outside the
SDK (files, codecs, a physics engine) and good implementations differ. NURBS
evaluation needs only arrays, and §27 defines the result.

## Decision

`runtime/geometry/NurbsEval.cpp` evaluates curves and surfaces over plain arrays.
`MeshBuilderNurbs.cpp` reads the nodes.

| Topic | Rule |
|---|---|
| Weights | Control points are taken as already multiplied by their weights. §27 does not say, and FreeWRL, view3dscene, InstantPlayer, White Dune and X3DOM all do this. `MeshBuildOptions::nurbsWeightMode` selects the other reading |
| Wrong knot count | Replaced by a clamped uniform knot vector |
| Wrong weight count | All weights are 1 |
| Invalid order | The geometry is recognized and empty |
| `closed` | Wraps control points and knots, so tangents and normals match at the seam |
| Normals | Computed from surface derivatives |
| Bounds | The box around the control points, which always contains the surface |

`externalGeometryResolver` is still asked only about geometry the builder does not
recognize ([ADR-0001](0001-ext-firewall.md)).

## Consequences

- NURBS shapes draw in every build with no dependency.
- Results are stored as 32-bit floats, which is too coarse for some CAD work.

## Related

- [Extraction pipeline](../../reference/subsystems/extract.md)
- [ADR-0015: Extraction pull](0015-extraction-pull-per-path.md)
- [Original design](https://github.com/delta9000/x3d-cpp/blob/db23737f43f9ec16d983583834c40c70c810bf63/docs/superpowers/specs/2026-06-27-nurbs-curve-patch-design.md)

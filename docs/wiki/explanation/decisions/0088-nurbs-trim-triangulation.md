---
title: "ADR-0088: Constrained triangulation for NURBS trims"
summary: "Triangulate oriented trimming loops and grid constraints with vertical decomposition in parameter space."
tags: [adr, nurbs, tessellation, extract]
updated: 2026-12-02
related:
  - 0040-nurbs-tessellation-first-party.md
  - ../../reference/subsystems/extract-geometry.md
---

# ADR-0088: Constrained triangulation for NURBS trims

## Status

Accepted

## Context

X3D trimming keeps regions defined by oriented loops in a surface's knot
domain. The mesh needs to preserve those boundaries, handle contact with the
patch perimeter, and retain the samples requested by surface tessellation.
[ADR-0040](0040-nurbs-tessellation-first-party.md) places parametric evaluation
in first-party, I/O-free code.

## Decision

Use vertical decomposition and ear clipping over oriented segments. Sweep the
winding in each slab delimited by endpoints, intersections, and grid columns. Split
each retained band at grid rows and clip ears with shared vertices along
the slab sides. This lets the same winding calculation handle holes, nested
islands, perimeter contact, and grid constraints without introducing bridges
between loops.

## Consequences

| Effect | Trade-off |
|---|---|
| Contour and clip edges appear as chains of mesh edges. Adjacent slabs share every subdivided edge. | A contour vertex can introduce additional vertices across the patch at the same parameter coordinate. |
| The triangulator consumes points and emits indexed triangles independently of X3D. | Edge-pair intersection checks are quadratic in the number of segments in the worst case, and triangle quality follows the slab geometry. |
| NURBS evaluation supplies positions, normals, and UVs at every mesh vertex. | Curved trims are approximated by sampled chords at the selected density. |

## Related

- [ADR-0040: First-party NURBS tessellation](0040-nurbs-tessellation-first-party.md)
- [NURBS geometry extraction](../../reference/subsystems/extract-geometry.md#nurbs)

---
title: "ADR-0123: Per-view placement visibility"
summary: "Hosts can query conservative placement masks for up to sixteen independent clip transforms."
tags: [adr, rendering, extract, c-api]
updated: 2026-12-23
related:
  - 0118-multiview.md
  - 0119-reverse-z.md
  - 0121-splat-lod.md
  - ../../reference/c-api/index.md
---

# ADR-0123: Per-view placement visibility

## Status

Accepted

## Context

A camera, a texture capture and a shadow face can see different parts of
one extraction. A caster outside the camera can shadow a visible receiver.
Some hosts already perform visibility tests on the GPU.

## Decision

Keep snapshots and deltas complete. A host can query the current placements
with its own column-major world-to-clip matrices after extraction. This
query neither reads nor changes the view volumes used for traversal.
The batched query is the CAVE path. Supply one matrix per wall and eye,
up to sixteen, with the same pixel dimensions or the smallest width and
height in the batch. Each dense placement ID indexes a 16-bit mask.
Testing a bit during draw recording preserves order and avoids a JavaScript
set or a search through a separate ID list per view.

For matrix rows x, y, z and w, use the inward planes w ± x, w ± y, z
and w − z (Gribb–Hartmann). Signed depth replaces z with w + z.
No symmetry or field of view enters the test. Infinite reverse Z makes z
constant, leaving five planes. A support corner must lie strictly outside
a plane beyond a floating-point error allowance to reject the box.

Cache local position bounds and splat radii by immutable mesh identity.
A replacement mesh gets a new entry. Weak ownership detects address reuse
and the last placement to release a mesh drops its entry. Allocate the
world-bound cache on the first query. Accumulate changed IDs across deltas
and refresh them from the current live set on demand. A full snapshot
discards the cache. Skin pose deltas invalidate deformed bounds. A query
before delta reads the current joints directly. Particle frames can change
on every tick without a geometry delta. Their bounds come from the
simulation (`ParticleSystemSim::bounds`), without expanding a mesh.

Store ordinary world boxes by axis in blocks of sixteen placement IDs.
Refit each changed block once. A union outside a plane rejects the block
because its support value and rounding allowance are each at least as large
as any member's. A nonnegative minimum satisfies the plane for every member.
For crossing planes, test each box in the original double-precision term
order with the same allowance. Screen-sized and uncertain bounds bypass
block rejection. Matrices and results remain local to each query.
For sprites, half the sum of the absolute side lengths bounds each coordinate
for every pair of normalized camera axes. Widen side planes for point and line
diameters in pixels, including rounding. Keep screen-sized primitives when
viewport size is unknown.

For GaussianSplats, bound the largest leaf variance plus the variance of
the centres by the largest squared scale plus the squared centre-box
diagonal. This covers moment-matched LOD parents as well as leaves. Allow
20% extra variance for Mip-Splatting, project the three-sigma radius with
a bound on the perspective derivative over the centre box, and add three
pixels for the 0.3 pixel² filter and rounding. Keep clouds that reach the
eye plane. Keep author shader programs because vertex displacement has no
feed bound. Empty or uncertain bounds and volume ray passes also stay visible.

## Consequences

Draw recording can skip rejected placements. Shadow fitting, projector rays,
transparent sorting and shared LOD budget selection retain their complete
inputs. A splat group is one composite draw. Both GPU hosts skip it only
when every cloud is outside, preserving equal-distance ties. The CPU renderer uses the same plane test on local boxes with its
own matrix multiplication order and expanded vertices. Its user clip planes
and winding checks depend on rasterization and remain local.

## Related

- [ADR-0118: Multiple views of one viewer](0118-multiview.md)
- [ADR-0119: Reverse Z for reference cameras](0119-reverse-z.md)
- [ADR-0121: Screen-space level of detail for GaussianSplats](0121-splat-lod.md)
- [C API](../../reference/c-api/index.md)

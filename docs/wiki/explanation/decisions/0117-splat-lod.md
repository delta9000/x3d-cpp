---
title: "ADR-0117: Screen-space level of detail for GaussianSplats"
summary: "The CPU and WebGPU examples select a deterministic cut of a local Gaussian hierarchy before sorting and drawing."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-12
related:
  - 0116-mip-splatting.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/web.md
  - ../../reference/subsystems/extract-splats.md
---

# ADR-0117: Screen-space level of detail for GaussianSplats

## Status

Accepted

## Context

A dense capture can place several splats inside a pixel. Projecting, sorting
and blending all of them costs work even when the viewer cannot resolve
their separation. The renderer knows the current camera, placement and
viewport. A single GaussianSplats node can appear at several scales in
the same frame.

## Decision

Keep the full [render feed](../../reference/subsystems/extract-splats.md)
and make level of detail optional in the [CPU](../../reference/examples/cpu-raster.md)
and [WebGPU](../../reference/examples/web.md) renderers. With both options
absent they use the original splats in mesh order and build no hierarchy.

### Local hierarchy

Share a tree across placements of the same mesh. Rebuild it when the
splat data changes. Map local centres to a cube anchored at their componentwise
minimum with side equal to their longest extent. Quantise each axis to
`min(1023, floor(1024 × offset / side))`, using zero for a collapsed cube.
Interleave x, y and z bits starting at the least significant bit. Sort on
this Morton code, breaking ties by original index. Recursively split each
range at the highest bit that differs between its endpoints. Halve an
equal-code range, rounding the left count down. This yields exactly
`n − 1` parents for `n > 0` leaves and bounds depth even for coincident
points.

### Merge equations

Use the [capture filter](0116-mip-splatting.md#capture-sampling) once on
each leaf. Let `Σ` be its smoothed local covariance, `μ` its centre, `α`
its compensated opacity and `h` its vector of RGB spherical harmonics.
Use the root sum of squared areas of three orthogonal projections,
omitting their common factor of π.

```text
A(Σ) = sqrt(max(0, Σxx Σyy + Σxx Σzz + Σyy Σzz − Σxy² − Σxz² − Σyz²))
w    = α A(Σ)
```

This weight includes flat splats with positive projected area. For left
and right children numbered 1 and 2, merge their first and second moments
and each coefficient independently.

```text
w = w₁ + w₂
u = w₁ / w                 v = 1 − u
μ = u μ₁ + v μ₂            d = μ₁ − μ₂
Σ = u Σ₁ + v Σ₂ + u v d dᵀ
h = u h₁ + v h₂
α = w / A(Σ)
```

Use equal fractions for zero total weight and zero opacity for zero area.
Keep the sum of weights in binary64. Store centres, symmetric covariance
entries, opacities and SH in binary32 after each merge. A merged peak can
exceed one before pixel filtering. The existing per-fragment alpha limit,
depth test and source-over blend still apply.

### Cut and budget

Project each candidate parent using the [pixel filter's Jacobian](0116-mip-splatting.md#pixel-filter).
Let `C = (J V M) Σ (J V M)ᵀ` before adding the pixel filter's 0.3 px².
Accept a parent when its one-standard-deviation major diameter
`2 sqrt(λmax(C))` is at most the threshold in pixels. The pixel filter
would otherwise impose a minimum diameter larger than one pixel. Refine
a perspective parent with nonpositive or near-zero clip w. A leaf or a
subtree with only one budget slot always terminates the walk.

Each layer or capture view has one budget, capped by its authored count.
Allocate the next placement its fraction of remaining slots in proportion
to its share of remaining leaves, rounding half up. Reserve one slot for
each later placement when possible. If there are fewer slots than placements,
the first placements get one each. Return unused slots to the remaining
placements. At a split with `B ≥ 2` slots, give the left child
`clamp(floor(B n₁ / (n₁ + n₂) + 0.5), 1, B − 1)` and the right child the
rest. A budget can force coarser approximations than the threshold alone.

Visit left before right. Preserve original mesh order for a placement
with no merges. Sort the selected entries across placements by the same
squared eye distance as the full draw. Camera motion, projection changes
and resizes use the same rule at one and four samples. The choice uses
no random samples, frame numbers or previous-frame decisions.

## Consequences

Tree construction costs a spatial sort and linear storage. A coarse
cut reduces the number of ellipses, SH evaluations and sort keys. The
budget counts entries before visibility and opacity rejection. Merging
approximates projected area and replaces child depths by one depth, so
strong occlusion, small budgets and abrupt colour changes can produce
visible differences. Picking and scene bounds retain the authored data.

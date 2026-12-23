---
title: "ADR-0121: Screen-space level of detail for GaussianSplats"
summary: "A deterministic binary hierarchy in the runtime limits splat projection and sorting per layer."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-23
related:
  - 0116-mip-splatting.md
  - 0120-linear-splat-blending.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/webgpu.md
  - ../../reference/examples/wgpu-host.md
  - ../../reference/subsystems/extract-splats.md
---

# ADR-0121: Screen-space level of detail for GaussianSplats

## Status

Accepted

## Context

At a distance many ellipses cover less than a pixel. Projecting and sorting
the full capture still costs work proportional to the source count or more.

## Decision

LOD is opt-in. The runtime builds the hierarchy (`SplatHierarchy`) and takes
the cut (`selectSplats`), and the C ABI exposes both as `x3d_splats_cut`, so
every renderer draws the same merged splats. A renderer chooses the threshold
and budget and draws the result as it draws any splats.

Cache a binary tree per immutable splat payload. Quantise
each centre axis to 0 through 1023 within the local bounds by truncation
(zero for a constant axis). Interleave bits in x, y, z order from the low
end. Sort by Morton code then source index. Store the sorted leaves at
indices N through 2N−1, with children 2i and 2i+1 for each parent i.

### Merge

A leaf has covariance Σ = R diag(sx², sy², sz²) Rᵀ. For each child,
including an internal node, use weight w = opacity × A(Σ). The footprint
A is the RMS one-sigma projected area without the common π factor.
For each coordinate plane ij, let Dij = Σii Σjj − Σij², the determinant
of the projected covariance. Then A = √max(0, (Dxy + Dyz + Dzx)/3).
The sum of these principal minors is rotation invariant.

For W = wa + wb, use t = wb/W (½ when W is zero). The parent stores

- centre μ = (1−t)μa + tμb,
- each SH coefficient C = (1−t)Ca + tCb,
- covariance Σ = (1−t)Σa + tΣb + t(1−t)(μa−μb)(μa−μb)ᵀ,
- opacity min(1, W/V) for V = tr(Σ)/3, or zero for V = 0.

The covariance is the weighted mean of Σi + (μi−μ)(μi−μ)ᵀ.
Centres and SH round to binary32 at each node. Covariance and weights
use binary64. Selected leaves retain their authored shape. For selected
parents, diagonalise with up to six cyclic Jacobi sweeps in xy, yz, zx
order. Skip terms with |Σij| ≤ 10⁻¹⁵ √|Σii Σjj|. Accumulate rotations
from the identity quaternion, taking the positive tangent for equal
diagonals. Store the quaternion and square roots of the nonnegative
clamped diagonal in binary32 when the tree is built. Filtering and linear blending follow
[ADR-0116](0116-mip-splatting.md) and [ADR-0120](0120-linear-splat-blending.md).

### Cache

A tree belongs to the immutable mesh that holds the centres and SplatData.
The C++ caller keeps it: the CPU still renderer prepares trees after
extraction and keys them by weak ownership of the mesh. A C session keeps one
per mesh for all handles, built by the first cut and dropped with the mesh, so
views of one session share it.
A changed payload gets a new tree. Camera, placement, threshold and budget
changes only require a new cut. With LOD off nothing builds trees.

### Cut

Start with one root per nonempty placement in layer order, taking the
first B if the budget B is smaller. Estimate a parent's one-sigma diameter
in pixels as max(|P00| width, |P11| height) × s × √V / wclip, where s
is the longest model basis column. Orthographic wclip is one. Nonpositive
wclip gives infinite priority. The estimate excludes pixel filtering.

Split the largest parent while its diameter exceeds the threshold and
the cut contains fewer than B entries. Each split adds one entry.
Leaves have priority zero. Compare binary32 diameters, breaking ties by
larger placement ordinal then larger tree index. Emit in descending
priority within each placement before the usual global depth sort.
No frame history or random samples enter the cut.

With LOD enabled, sRGB decoding uses a binary32 reciprocal of 1.055
and four Newton steps for the fifth root of the squared channel. The
initial estimate averages the square and fourth roots of the channel.

The renderers then round the linear result to sRGB bytes
by comparing it with the 255 binary32 linear equivalents of sRGB
half-byte boundaries. This avoids device-dependent powers in the final
encode. The source-over equation is unchanged.

## Consequences

The budget takes precedence over the threshold. The cut bounds the
number of inputs to projection and sorting, including invisible entries.
Tree construction and storage still depend on the full capture.
The cut runs on the CPU, also for the GPU renderers.

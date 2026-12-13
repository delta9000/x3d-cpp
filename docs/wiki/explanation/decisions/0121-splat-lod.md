---
title: "ADR-0121: Screen-space level of detail for GaussianSplats"
summary: "A deterministic binary hierarchy limits splat projection and sorting per layer."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-12
related:
  - 0116-mip-splatting.md
  - 0120-linear-splat-blending.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/web.md
---

# ADR-0121: Screen-space level of detail for GaussianSplats

## Status

Accepted

## Context

At a distance many ellipses cover less than a pixel. Projecting and sorting
the full capture still costs work proportional to the source count or more.

## Decision

LOD is opt-in. Cache a binary tree per immutable splat payload. Quantise
each centre axis to 0 through 1023 within the local bounds by truncation
(zero for a constant axis). Interleave bits in x, y, z order from the low
end. Sort by Morton code then source index. Store the sorted leaves at
indices N through 2N−1, with children 2i and 2i+1 for each parent i.

### Merge

Use a spherical approximation to the covariance. A leaf contributes
variance v = tr(Σ)/3 = (sx² + sy² + sz²)/3 and weight w = opacity × v,
an area proxy. For children a and b use W = wa + wb and t = wb/W
(or ½ for zero total weight). The parent has weight W and

- centre μ = (1−t)μa + tμb,
- each SH coefficient C = (1−t)Ca + tCb,
- variance V = (1−t)va + tvb + t(1−t)‖μa−μb‖²/3,
- covariance V I and opacity min(1, W/V), or zero when V is zero.

This preserves the trace of the mixture covariance. A selected leaf
keeps its full authored shape. Parents lose anisotropy and can saturate
when opaque splats overlap. Filtering and linear blending follow
[ADR-0116](0116-mip-splatting.md) and [ADR-0120](0120-linear-splat-blending.md).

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

Both renderers then round the linear result to sRGB bytes
by comparing it with the 255 binary32 linear equivalents of sRGB
half-byte boundaries. This avoids device-dependent powers in the final
encode. The source-over equation is unchanged.

## Consequences

The budget takes precedence over the threshold. The cut bounds the
number of inputs to projection and sorting, including invisible entries.
Tree construction and storage still depend on the full capture.

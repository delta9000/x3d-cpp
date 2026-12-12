---
title: "ADR-0115: Mip-Splatting for GaussianSplats"
summary: "The CPU and WebGPU renderers smooth each splat in local space and integrate its projected footprint with a Gaussian pixel filter."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-12
related:
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/web.md
  - ../../reference/subsystems/extract-splats.md
---

# ADR-0115: Mip-Splatting for GaussianSplats

## Status

Accepted

## Context

Adding variance to a projected Gaussian while retaining its peak opacity
increases its integral. As the camera recedes, even a tiny splat can colour
a whole pixel. A fixed screen-space footprint also does little to cover gaps
between samples when magnified. The [CPU reference](../../reference/examples/cpu-raster.md)
and [WebGPU renderer](../../reference/examples/web.md) use the two Gaussian
convolutions of Yu et al., *Mip-Splatting* (CVPR 2024), with a common
estimate of the capture rate.

## Decision

### Capture sampling

The X3D 4.1 draft §43.4.1 node and its [render feed](../../reference/subsystems/extract-splats.md)
carry principal standard deviations `s = (sx, sy, sz)`. They supply neither
capture cameras nor a sampling frequency. Estimate one sample per shortest
principal standard deviation. This uses the finest scale represented by
each splat and requires no neighbour search. The pitch `p = min(sx, sy, sz)`
is in node-local units. The rate `ν = 1/p` is independent of the viewing
camera, viewport, placement and other splats.

For positive pitch, convolve with an isotropic Gaussian of variance
`v = 0.2 / ν² = 0.2 p²` along each local axis. Set each smoothed spread to
`s′ᵢ = sqrt(sᵢ² + v)` and multiply the authored opacity by
`g₃ = (sx/sx′)(sy/sy′)(sz/sz′)`. This is the square root of the ratio of
the original and smoothed covariance determinants. At zero pitch keep the
authored spreads and use `g₃ = 1`. A flat splat can still project to an
ellipse with positive area.

### Pixel filter

Let `M` and `V` be the linear parts of the model and view transforms,
`R` the splat orientation, and `fx, fy` the projection's x and y scales
times half the viewport width and height respectively. At eye-space centre
`(x, y, −z)` the perspective Jacobian `J` has rows `(fx/z, 0, fx x/z²)`
and `(0, fy/z, fy y/z²)`. Orthographic rows are `(fx, 0, 0)` and
`(0, fy, 0)`.

1. Form `B = J V M R diag(s′)` and the projected covariance `C = B Bᵀ`,
   in square pixels. Placement scale acts on the smoothing kernel too.
2. Convolve once with a Gaussian of variance **0.3 px² per axis**.
   Use `F = C + 0.3 I₂` and `g₂ = sqrt(det(C) / det(F))`. This replaces
   the uncompensated dilation. A nonpositive determinant contributes nothing.
3. Bound the footprint by `ceil(3 sqrt(λmax(F)))` pixels. At pixel-centre
   offset `d`, keep `q = dᵀ F⁻¹ d` in the closed interval [0, 9].
   Compute `alpha = min(0.99, opacity × g₃ × g₂ × exp(−q/2))`,
   discarding alpha below 1/255.

To keep exponential rounding consistent, set `t = −q/2`,
`k = floor(0.5 − t/ln(2))` and `r = t + k ln(2)`. Evaluate the degree-seven
Taylor polynomial for `exp(r)` in descending powers by Horner's rule, then
divide by `2ᵏ`. This keeps `|r|` at most `ln(2)/2`.

### Compositing and MSAA

Use decreasing squared eye distance across all placements in the layer.
Evaluate spherical harmonics along the original view direction and encode
linear colours to sRGB per splat. At both 1× and 4× evaluate the same
ellipse once per pixel. Round each source colour channel and the filtered
alpha to a byte with `floor(255 x + 0.5)`. With byte inputs the source-over
result in byte units has denominator 255, so it cannot fall exactly halfway
between two bytes. Blend and round to the nearest byte on each sample
where the centre depth passes LESS, without writing depth. Resolve four
stored bytes per channel as `floor((sum + 2) / 4)`.

## Consequences

Both gains preserve the corresponding continuous Gaussian integral before
truncation, blending and quantisation. A distant splat can fall below the
alpha cutoff. The local pitch is a proxy for missing capture data. A thin
axis limits smoothing even on a sparsely sampled surface. Filtering changes
neither the authored ellipsoids used for picking nor the extraction API.

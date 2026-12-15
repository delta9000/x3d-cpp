---
title: "ADR-0117: Linear-light blending for GaussianSplats"
summary: "The CPU and WebGPU renderers accumulate splats in linear f32 RGBA and encode the composite once per sample."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-12
related:
  - 0116-mip-splatting.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/web.md
---

# ADR-0117: Linear-light blending for GaussianSplats

## Status

Accepted

## Context

Averaging sRGB values darkens the overlap of bright and dark colours.
For example, half-opacity white over black gives 0.5 in encoded space,
while half the light of white encodes to about 0.735. Rounding every
contribution to a byte also accumulates error along a ray.

## Decision

The [CPU reference](../../reference/examples/cpu-raster.md) and
[WebGPU renderer](../../reference/examples/web.md) use the same linear
source-over equation. This replaces the byte blending in
[ADR-0116](0116-mip-splatting.md) and retains its filter and sort.

### Colour and precision

Clamp the reconstructed spherical-harmonic RGB to [0, 1]. Use
`LIN_REC709_DISPLAY` directly. Decode sRGB values with `D` and encode the
finished RGB with `E`, component by component.

| Function | Low branch | Otherwise |
|---|---|---|
| `D(x)` | `x / 12.92` for `x ≤ 0.04045` | `((x + 0.055) / 1.055)^2.4` |
| `E(x)` | `12.92 x` for `x < 0.0031308` | `1.055 x^(1/2.4) − 0.055` |

Alpha is linear. Both renderers use **f32** for source colour, filtered
alpha and the premultiplied RGBA accumulator. There is no intermediate
byte rounding.

### Per-layer composite

1. Draw the background, opaque and masked geometry, blended geometry,
   then volumes. Keep the resulting colour and depth at each sample.
2. Visit splats across all placements in decreasing squared eye distance.
   Use the same pixel-centre Gaussian weight for all samples. For each
   sample whose stored depth is strictly greater than the splat centre
   depth, blend linear RGB `c` and filtered opacity `a` into the accumulator
   `(P, A)`, initially `(0, 0)`. Leave depth unchanged.

   ```text
   P ← a c + (1 − a) P
   A ← a   + (1 − a) A
   ```

3. Leave samples with no contribution untouched. For a stored scene sample
   `(B, β)` in [0, 1], write the following result once, rounding each
   clamped channel to a byte with `floor(255 x + 0.5)`.

   ```text
   RGB = E(P + (1 − A) D(B))
   α   = A + (1 − A) β
   ```

4. The next layer starts with this colour. Resolve 4× MSAA after the
   layers have drawn. The reference and WebGPU byte readback round the
   mean of the four encoded bytes as `floor((sum + 2) / 4)`. RenderedTexture
   and generated cube faces use one sample.

## Consequences

A layer can mix splats from both colour spaces. Linear accumulation
preserves low-opacity contributions until output quantisation. The CPU
needs a float buffer for the viewport. WebGPU needs a readable scene
attachment and storage for projected splats and tile coverage. Its fragment
shader accumulates each sample in a local f32 variable, so devices need
no optional float32 attachment blending support.

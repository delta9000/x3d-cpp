---
title: "ADR-0120: Linear-light blending for GaussianSplats"
summary: "The CPU and WebGPU renderers accumulate splats in linear f32 colour per sample and encode once per layer."
tags: [adr, rendering, gaussian-splats]
updated: 2026-12-23
related:
  - 0116-mip-splatting.md
  - 0119-reverse-z.md
  - ../../reference/examples/cpu-raster.md
  - ../../reference/examples/webgpu.md
---

# ADR-0120: Linear-light blending for GaussianSplats

## Status

Accepted

## Context

Averaging sRGB values darkens overlaps. Rounding after every source-over
operation also loses contributions from faint splats.

## Decision

In each layer, draw the background, opaque surfaces, blended surfaces and
volumes before splats. For each sample initialise `D` by decoding its stored
sRGB colour and take `A` from its stored alpha. The CPU, browser WebGPU and native wgpu renderers accumulate
RGB and alpha in f32.

Visit splats in decreasing squared eye distance across placements. Clamp
the reconstructed spherical-harmonic RGB to [0, 1]. Use it directly for
`LIN_REC709_DISPLAY` and decode sRGB otherwise to obtain linear `S`.
Use the pixel-centre opacity `a` from [ADR-0116](0116-mip-splatting.md)
without byte rounding. Where the splat centre depth is strictly greater
than the stored [reverse Z](0119-reverse-z.md) sample depth, apply

```text
D = a S + (1 - a) D
A = a   + (1 - a) A
```

Leave depth unchanged. After the last splat encode each channel of `D`
once to sRGB. Store RGB and unencoded alpha with `floor(255 x + 0.5)`.
At 4× resolve the stored bytes with `floor((sum + 2) / 4)`.

## Consequences

The layer boundary remains an 8-bit boundary. A partially occluded pixel
can have different linear composites at its four samples even though the
Gaussian weight is identical. The CPU needs temporary sample storage.
WebGPU reads colour and depth from separate textures while writing the
composite, so it needs no optional floating-point attachment blending.

## Related

- [Headless CPU rasterizer](../../reference/examples/cpu-raster.md)
- [WebGPU renderer](../../reference/examples/webgpu.md)

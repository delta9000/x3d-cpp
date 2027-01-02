---
title: "ADR-0135: WebGL2 under the browser renderer"
summary: Where a browser has no WebGPU, the same renderer draws through a WebGL2 device with the part of the WebGPU interface it uses.
tags: [adr, rendering, webgpu]
updated: 2027-01-02
related:
  - 0133-slang-shaders.md
  - 0134-scene-glsl-through-naga.md
  - ../../reference/examples/webgpu.md
---

# ADR-0135: WebGL2 under the browser renderer

## Status

Accepted (2027-01-02).

## Context

The viewer pages showed a message in place of the world where the browser had no
WebGPU: Firefox on Linux, older phones and systems, blocklisted GPUs, and every
page on plain `http`. Nearly all of those have WebGL2.

| Option | Why not |
|---|---|
| A renderer written for WebGL2 | Every feature and fix would be made twice, and the two would drift apart |
| `x3d_cpu_raster` in WebAssembly | Exact, but 4 to 470 ms for a 640 × 360 image on one core |
| WebGPU's compatibility mode | Reaches few of these browsers |

## Decision

- `web/webgl/device.js` implements the part of `GPUDevice` that `web/webgpu/`
  calls. The renderer asks `device.webgl2` only where WebGL2 lacks something:
  compute, or a shader reading samples and attributes one by one.
- The shaders are the Slang modules of
  [ADR-0133](0133-slang-shaders.md). `wgsl2gles` rewrites their WGSL for GLSL ES
  3.00 in naga's intermediate form: storage buffers become reads of one integer
  texture, and depth and 2D textures become array textures.
- Attributes are interpolated by the GPU in every draw. Evaluating them in the
  shader, as WebGPU does in capture draws, takes about a hundred texture reads
  a fragment.
- The CPU rasterizer stays the reference. WebGL2 has a baseline of its own in
  the suite gate.

## Consequences

**Positive:**

- A feature or fix in the renderer or its shaders reaches both.
- 513 of 552 suite scenes are byte-identical to the CPU rasterizer on WebGL2 and
  514 on WebGPU, at one sample on SwiftShader.

**Trade-offs / costs:**

- The renderer can use a new WebGPU feature only after `web/webgl/` has it or the
  renderer has a branch for it.
- Splat sorting, skins and irradiance cost CPU time on WebGL2.
- The site carries the shaders and the GLSL compiler twice. A page downloads the
  WebGL2 ones only where it draws with them.

## Related

- [WebGPU renderer](../../reference/examples/webgpu.md#webgl2)
- [ADR-0134](0134-scene-glsl-through-naga.md)

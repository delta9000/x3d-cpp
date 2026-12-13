---
title: "ADR-0117: One WGSL source for the browser and native wgpu hosts"
summary: "The native example captures the browser renderer’s shader modules at build time and consumes the native C render feed."
tags: [adr, rendering, webgpu, c-api]
updated: 2026-12-13
related:
  - ../../reference/examples/wgpu-host.md
  - ../../reference/examples/web.md
  - ../../reference/c-api.md
---

# ADR-0117: One WGSL source for the browser and native wgpu hosts

## Status

Accepted

## Context

The WebGPU renderer builds WGSL from ES modules. Some sources include
interpolated layout constants, generated texture switches or shared functions.
Others are constructed only when a frame needs a particular pass. Copying the
result into a second renderer would give the two hosts independent versions of
the shading equations.

## Decision

Keep the browser modules as the source of the rendering equations. At build time the
[native example](../../reference/examples/wgpu-host.md) runs their constructors
under Node, captures the source passed to `createShaderModule`, validates it
with naga and writes it to Cargo’s output directory.

The native host also builds Vulkan variants of five modules. Two volume
variants lower a dynamically indexed pointer argument to a local copy and
writeback for naga’s SPIR-V backend. The surface variant reads positions
projected by the host and executes clip-plane discards after derivatives.
The surface and volume variants preserve byte normalization and the CPU’s
arithmetic order for texture filtering and volume blending.
The surface, capture and resolve variants account for blending into a
floating-point attachment and converting individual samples to bytes.
Naga validates the variants before the build embeds them alongside the
seven unmodified modules. Both the original and adapted sources remain
available in the build directory.

The native host links `x3d_c`. Bindgen reads the same public header as the
WebAssembly binding generator, using the native target's integer widths and
alignment. Owned handles pair with their C release calls. The host copies
borrowed arrays or uploads their contents while the owner is alive. Render
target keys stay opaque 64-bit values.

| Owner | Responsibilities |
|---|---|
| Runtime | Load the document, advance the session clock supplied by the host, resolve scene semantics and extract the feed |
| Browser host | Page input, resource fetches, image decoding, WebAssembly memory views, WebGPU commands and canvas presentation or readback |
| Native host | Local resources, glyph metrics, camera fitting, packing and uploading feed data, wgpu pipelines and passes, Vulkan readback and PPM output |

## Consequences

The native binary runs without
Node, a browser or a WebAssembly runtime. Building it requires the browser
sources, Node, Python and libclang. The capture checks the number of distinct
shader sources against the construction sites. A new lazy path needs a build
invocation that reaches it. The build checks each source substitution so
that an incompatible change to a shared function fails at build time.

Pipeline state, resource bindings and field offsets must agree with the shader
interfaces in each host. Naga checks the shader code. The pixel models and
scene comparisons also exercise the host's choice of data, pass ordering,
coverage, blending and byte conversion.

## Related

- [Browser viewer and WebGPU renderer](../../reference/examples/web.md)
- [C ABI](../../reference/c-api.md)
- [Reference shadow maps](0113-reference-shadow-maps.md)
- [Mip-Splatting for GaussianSplats](0116-mip-splatting.md)

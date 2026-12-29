---
title: "ADR-0117: One shader source for the browser and native wgpu hosts"
summary: "The browser and native renderers draw with one set of shader modules, and the native host consumes the C render feed."
tags: [adr, rendering, webgpu, c-api]
updated: 2026-12-25
related:
  - 0133-slang-shaders.md
  - ../../reference/examples/wgpu-host.md
  - ../../reference/examples/webgpu.md
  - ../../reference/c-api/index.md
---

# ADR-0117: One shader source for the browser and native wgpu hosts

## Status

Accepted. Amended by [ADR-0133](0133-slang-shaders.md): the shared source is
Slang, and the native host selects options instead of adapting WGSL text.

## Context

The browser and the native host draw with the same WebGPU shading language.
Copying the browser's WGSL into a second renderer would give the two hosts
independent versions of the shading equations.

## Decision

Keep one set of shader files, `examples/web/shaders/`, as the source of the
rendering equations. `gen_shaders.py` builds the modules for both hosts, so no
JavaScript or Rust assembles shader text. The
[native example](../../reference/examples/wgpu-host.md) commits the modules it
gets, and a test validates each with naga
([ADR-0133](0133-slang-shaders.md)).

The native host builds with options for Vulkan and its floating-point
attachments ([list](../../reference/examples/webgpu.md#shader-options)): the
CPU’s coverage grid and arithmetic order, blending in the shader, and the
conversion of individual samples to bytes.

The native host reaches the C ABI through the
[`x3d` crate](../../reference/subsystems/rust-crate.md). Bindgen reads the same
public header as the WebAssembly binding generator. The host copies borrowed
arrays or uploads their contents while the owner is alive. The
[desktop browser](../../reference/desktop-browser.md) draws with the native host's
library.

| Owner | Responsibilities |
|---|---|
| Runtime | Load the document, advance the session clock supplied by the host, resolve scene semantics and extract the feed |
| Browser host | Page input, resource fetches, image decoding, WebAssembly memory views, WebGPU commands and canvas presentation or readback |
| Native host | Packing and uploading feed data, movie decoding, wgpu pipelines and passes. Its command line tool adds local resources, glyph metrics, camera fitting, readback and PPM output |

## Consequences

The native binary runs without Node, a browser or a WebAssembly runtime.
Building it needs Cargo and libclang. Only a change to the shaders needs the
Slang compiler, Node and Python.

Pipeline state, resource bindings and field offsets must agree with the shader
interfaces in each host. Naga checks the shader code. The pixel models and
scene comparisons also exercise the host's choice of data, pass ordering,
coverage, blending and byte conversion.

## Related

- [WebGPU renderer](../../reference/examples/webgpu.md)
- [C ABI](../../reference/c-api/index.md)
- [Reference shadow maps](0113-reference-shadow-maps.md)
- [Mip-Splatting for GaussianSplats](0116-mip-splatting.md)

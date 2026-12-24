---
title: "ADR-0134: Scene GLSL is rewritten by the runtime and compiled by naga"
summary: The WebGPU and wgpu renderers run authors' GLSL through a rewrite step in the runtime and naga's GLSL front end. Slang stays the source of the renderers' own shaders.
tags: [adr, rendering, webgpu, shaders]
updated: 2026-12-24
related:
  - 0021-material-shader-design.md
  - 0133-slang-shaders.md
  - ../../reference/subsystems/shaders.md
---

# ADR-0134: Scene GLSL is rewritten by the runtime and compiled by naga

## Status

Accepted (2026-12-24)

## Context

§31 lets a scene carry GLSL. The CPU and OpenGL hosts run it. WebGPU takes only
WGSL, and wgpu takes WGSL or naga's own modules. Authors write for OpenGL and WebGL, with
loose uniforms, samplers bound by name and names that a browser supplies. No
compiler for the newer APIs reliably accepts that text. Of 39 shader stages
published with X_ITE, Castle Model Viewer and X3DOM, naga 31.0.1 compiles none unchanged
and Slang 2026.24.2 compiles seven.

After one rewrite to GLSL 4.50, naga, Slang and glslang compile all 33 of the
vertex and fragment programs among them. Slang's
WebAssembly build is 10.6 MB after gzip and leaves out its GLSL module. naga with only its GLSL
reader and WGSL writer is 0.28 MB. The native host already contains naga.

## Decision

- `ShaderTranslate` in `runtime/extract/` rewrites a program as GLSL 4.50 in the
  Vulkan form and lists its uniforms, textures and vertex inputs. It is free of any graphics
  API, and the C ABI exposes it. `ShaderUniformData` fills the uniform buffer.
- The browser compiles the result with naga in its own WebAssembly module,
  downloaded when a world first needs it. The native host uses naga's GLSL front end in process.
- The rewrite covers what naga's front end lacks. A program outside its scope is reported
  invalid, and §31.2.2.3 selection moves on.
- The renderers' own shaders stay in Slang ([ADR-0133](0133-slang-shaders.md)).

## Consequences

**Positive:**

- One translator serves the browser, the native host and out-of-tree hosts, which may
  give its output to glslang or Slang instead.
- The core stays free of shader compilers, and worlds without shaders download nothing more.

**Trade-offs / costs:**

- The runtime maintains a GLSL preprocessor and a declaration parser, bounded and
  fuzzed because the text is untrusted.
- Building the browser viewer needs Rust.
- Geometry and tessellation stages have no form in WebGPU. Only the OpenGL
  example runs them.

## Related

- [Shaders](../../reference/subsystems/shaders.md)
- [WebGPU renderer](../../reference/examples/webgpu.md)
- [Native wgpu host](../../reference/examples/wgpu-host.md)

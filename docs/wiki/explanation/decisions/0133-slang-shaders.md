---
title: "ADR-0133: Slang is the source of the renderer shaders"
summary: The browser and native wgpu renderers compile one set of Slang modules to WGSL, and each host selects what differs with options.
tags: [adr, rendering, webgpu]
updated: 2026-12-23
related:
  - 0117-native-wgpu-host.md
  - ../../reference/examples/webgpu.md
  - ../../reference/examples/wgpu-host.md
---

# ADR-0133: Slang is the source of the renderer shaders

## Status

Accepted (2026-12-23)

## Context

[ADR-0117](0117-native-wgpu-host.md) kept one set of WGSL files for the browser
and the native host. WGSL has no imports, options or generics. Modules were
lists of files joined as text, and the native host made its variants by
replacing about fifty fragments of the joined source in its build script. A
third host would have had to copy that script. A host on another graphics API
could use the shaders only through a WGSL translator.

## Decision

- `examples/web/shaders/` holds Slang modules. `modules.json` names each
  compiled module, its source and its options, for all hosts and per host.
- `gen_shaders.py` compiles them to WGSL with `slangc` in every build. The
  output is not committed. `mise.toml` pins the compiler.
- Behaviour that differs by host is an option in the shader source, named for
  what it does ([list](../../reference/examples/webgpu.md#shader-options)).
  Hosts do not edit shader text.
- What a pipeline selects stays a specialization constant, set by name.
- The WGSL stays within what naga and Tint both accept.

## Consequences

**Positive:**

- A new WebGPU or wgpu host picks options instead of patching source.
- Colour, spherical harmonics, cube lookup and lighting functions are modules
  without bindings (`shared/`), which other shaders can import.
- The compiler checks names, types and interfaces across files.
- `slangc` can also emit SPIR-V, HLSL and Metal. Only WGSL is built and tested
  here.

**Trade-offs / costs:**

- Every build of the browser viewer and the native host needs `slangc`.
- The compiled WGSL is longer than the hand-written source was, 82 KB instead
  of 52 KB for the browser after gzip, and its names carry suffixes. Driver
  messages refer to the WGSL.
- Slang does not support a WGSL storage struct that ends in a runtime-sized
  array. The splat tile grid, the sort jobs and the cut state are therefore
  arrays of words with named offsets.

## Related

- [ADR-0117](0117-native-wgpu-host.md)
- [WebGPU renderer](../../reference/examples/webgpu.md)
- [Native wgpu host](../../reference/examples/wgpu-host.md)

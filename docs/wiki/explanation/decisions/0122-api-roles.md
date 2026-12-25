---
title: "ADR-0122: The C++ runtime is canonical and the C ABI is the host boundary"
summary: "Scene semantics live in the C++ runtime; the C ABI marshals them for every host outside the source tree and must reach each host-facing feature."
tags: [adr, c-api, sdk]
updated: 2026-12-25
related:
  - 0089-c-api-abi.md
  - ../../reference/c-api/index.md
  - ../../reference/subsystems/sdk-facade.md
---

# ADR-0122: The C++ runtime is canonical and the C ABI is the host boundary

## Status

Accepted

## Context

The SDK has two embedding surfaces.

| Surface | Form | Users |
|---|---|---|
| C++ SDK (`include/x3d/`) | `using` declarations over runtime types: standard containers, node classes, exceptions | Code built with the source tree: the CLI tools, the X3DRC server, `cpu_raster`, the tests |
| C ABI (`adapters/c_api`) | Opaque handles, C99 structs and status codes ([ADR-0089](0089-c-api-abi.md)) | Every other host: the WebAssembly viewer, the native wgpu host, the desktop browser, and the JavaScript, Python and Rust bindings |

The C++ surface exposes runtime types directly, so it cannot be a binary
boundary. The C header is the interface the generated bindings read. The
adapter is about 4% of the runtime's size, and it had started to hold scene
rules that C++ callers could not reach.

Three other arrangements were considered.

| Arrangement | Why not |
|---|---|
| The C ABI as the core, with a C++ wrapper over it | A third surface. The C ABI copies meshes and field values, so the wrapper would serve in-tree C++ worse than the runtime types do. |
| A C layer generated from the C++ surface | Handle, ownership and copy shapes are design choices, and the C++ surface has no stable description to generate from. |
| `cpu_raster` on the C ABI | The reference renderer reads the runtime directly while the WebGPU and wgpu renderers read the C ABI, so pixel parity between them also checks the adapter. |

## Decision

The C++ runtime is the one implementation of scene semantics. The C ABI is
the boundary for hosts outside the source tree. Two rules bind them.

1. A host-facing feature is complete when the C ABI reaches it, or when
   [C++ SDK features without a C entry point](../../reference/c-api/index.md#c-sdk-features-without-a-c-entry-point)
   lists it.
2. The adapter marshals. A rule about the scene (an ordering, a default, a
   clamp, a mapping the specification defines) is implemented in `runtime/`
   and the adapter copies the result.

## Consequences

**Positive:**

- C++ callers and C callers get the same answers from the same code.
- The reference renderer and the C ABI renderers stay independent readers of
  the runtime.
- A feature has one place to be implemented and one thin place to be exposed.

**Trade-offs / costs:**

- A host-facing runtime change also changes the C header, the export map, the
  layout record and the generated bindings.
- A C++ host that needs a prebuilt binary has no C++ interface and uses the
  C ABI.

## Related

- [ADR-0089: Version the C ABI independently of the C++ SDK](0089-c-api-abi.md)
- [ADR-0125: Sessions are caller-synchronized, not thread-bound](0125-caller-synchronized-sessions.md)
- [ADR-0126: A running session is walked and edited through the C ABI](0126-live-scene-edits-in-c.md)
- [ADR-0127: The install ships the C ABI and the tools](0127-install-ships-the-c-abi.md)
- [C API](../../reference/c-api/index.md)
- [SDK facade](../../reference/subsystems/sdk-facade.md)

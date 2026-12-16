---
title: API stability
summary: What x3d-cpp promises about API, ABI, interface status and CMake target names before 1.0.
tags: [reference, stability, packaging]
updated: 2026-12-12
related:
  - seam-matrix.md
  - c-api/index.md
---

# API stability

x3d-cpp is pre-1.0. The promise is narrow.

## Releases

| Release step | API and ABI | Enforced by |
|---|---|---|
| Patch (0.1.0 to 0.1.1) | Intended to be preserved | The CMake package declares `SameMinorVersion`; the shared libraries carry `SOVERSION 0.1` |
| Minor (0.1.x to 0.2.0) | May break both | A consumer built against 0.1 is rejected at configure time and at load time |

Patch compatibility is intent backed by convention. There is no ABI checker in
CI. Pin an exact version if you depend on it.

The [C API](c-api/index.md) publishes its own ABI major and minor for C consumers.

## Interface status

`include/x3d/extract.hpp` marks node inspection and the contextual asset and
texture resolvers `[EXPERIMENTAL]`. These features may change.
Unmarked aliases carry no separate compatibility promise.

The [seam matrix](seam-matrix.md) states the status of each interface. Those
per-interface labels do not extend package API or ABI compatibility beyond the
pre-1.0 release policy above.

## CMake targets

| Target | Status |
|---|---|
| `x3d_cpp::c_api`, `x3d_cpp::c_api_static` | Documented C ABI targets with `X3D_CPP_BUILD_C_API=ON` |
| `x3d_cpp::sdk`, `x3d_cpp::authoring`, `x3d_cpp::x3d_cpp` | Documented entry points |
| `x3d_cpp::quickjs` | Documented entry point when built with `X3D_CPP_BUILD_QUICKJS` (default ON) |
| `x3d_cpp::duktape` | Documented entry point when built with `X3D_CPP_BUILD_DUKTAPE` (default OFF) |
| `x3d_cpp::import` | Documented entry point (mesh import); the `ImportScene` IR is experimental and may change |
| `x3d_cpp::quickjs_engine`, `x3d_cpp::duktape_engine` | Exist so the engine targets resolve; may be restructured |
| `x3d_cpp::ext` | Opt-in [extension](subsystems/ext-firewall.md) entry point with `X3D_CPP_BUILD_EXT=ON`; nonstandard nodes, may change |
| `x3d_cpp::physics_jolt` | Documented [physics](subsystems/physics.md) backend with `X3D_CPP_BUILD_PHYSICS=ON`; installs with the static Jolt archive |
| `x3d_cpp::headers`, `x3d_cpp::node_headers`, `x3d_cpp::authoring_headers`, `x3d_cpp::nodes`, `x3d_cpp::authoring_runtime`, `x3d_cpp::runtime` | Exist so the export set resolves; may be restructured |

## Other limits

- The render feed (`RenderDelta` and its descriptors) is an in-process C++
  contract, not a wire format or a C ABI.
- Runtime results are not bit-identical across compilers, architectures or
  backends; see [Architecture](../explanation/architecture.md#floating-point-reproducibility).

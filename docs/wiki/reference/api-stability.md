---
title: API stability
summary: What x3d-cpp promises about API, ABI, interface status and CMake target names before 1.0.
tags: [reference, stability, packaging]
updated: 2026-12-23
related:
  - seam-matrix.md
  - c-api/index.md
  - ../explanation/decisions/0127-install-ships-the-c-abi.md
---

# API stability

x3d-cpp is pre-1.0. The promise is narrow: the C ABI is the boundary for
hosts outside the source tree ([ADR-0122](../explanation/decisions/0122-api-roles.md)).

## Releases

| Surface | Promise | Enforced by |
|---|---|---|
| The installed C library and `x3d/x3d_c.h` | The [C API](c-api/index.md) ABI major and minor: a minor only adds, a major may break | `X3D_C_API_VERSION` and `X3D_C_API_MINOR`, the shared library's `SOVERSION`, the exported-symbol and layout gates |
| The C++ SDK | None between commits; pin a commit | Built from source only; nothing C++ is installed ([ADR-0127](../explanation/decisions/0127-install-ships-the-c-abi.md)) |

## Interface status

`include/x3d/extract.hpp` marks node inspection and the contextual asset and
texture resolvers `[EXPERIMENTAL]`. These features may change.
Unmarked aliases carry no separate compatibility promise.

The [seam matrix](seam-matrix.md) states the status of each interface. Those
per-interface labels do not add a C++ compatibility promise.

## CMake targets

| Target | Where | Status |
|---|---|---|
| `x3d_cpp::c_api` | Installed (`find_package(x3d_cpp)`) and build tree | Documented C ABI target with `X3D_CPP_BUILD_C_API=ON` |
| `x3d_c` (pkg-config), `CX3D` (Clang module) | Installed | Documented; the same library as `x3d_cpp::c_api` |
| `x3d_cpp::c_api_static` | Build tree | Documented static C ABI archive with `X3D_CPP_BUILD_C_API=ON` |
| `x3d_cpp::sdk`, `x3d_cpp::authoring`, `x3d_cpp::x3d_cpp` | Build tree | Documented entry points |
| `x3d_cpp::quickjs` | Build tree | Documented entry point when built with `X3D_CPP_BUILD_QUICKJS` (default ON) |
| `x3d_cpp::duktape` | Build tree | Documented entry point when built with `X3D_CPP_BUILD_DUKTAPE` (default OFF) |
| `x3d_cpp::import` | Build tree | Documented entry point (mesh import); the `ImportScene` IR is experimental and may change |
| `x3d_cpp::ext` | Build tree | Opt-in [extension](subsystems/ext-firewall.md) entry point with `X3D_CPP_BUILD_EXT=ON`; nonstandard nodes, may change |
| `x3d_cpp::physics_jolt` | Build tree | Documented [physics](subsystems/physics-jolt.md) backend with `X3D_CPP_BUILD_PHYSICS=ON` |
| `x3d_cpp::headers`, `x3d_cpp::node_headers`, `x3d_cpp::authoring_headers`, `x3d_cpp::nodes`, `x3d_cpp::authoring_runtime`, `x3d_cpp::runtime` | Build tree | Implementation layers; may be restructured |

## Other limits

- The render feed (`RenderDelta` and its descriptors) is an in-process
  contract, not a wire format. C hosts read it through the
  [C API](c-api/render-feed.md).
- Runtime results are the same across supported compilers and architectures,
  but not across optional backends; see
  [Architecture](../explanation/architecture.md#floating-point-reproducibility).

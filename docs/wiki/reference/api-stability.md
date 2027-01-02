---
title: API stability
summary: What x3d-cpp promises before 1.0 about its APIs, its ABI, the formats and protocols other programs read, and CMake target names.
tags: [reference, stability, packaging, formats, protocols]
updated: 2027-01-01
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

## Formats and protocols

Programs outside the source tree read, write or speak these. Each one with a
version has a page that says what the number covers.

| Format or protocol | Version | Declared in | A version the other side does not know |
|---|---|---|---|
| [X3DRC](x3drc.md#sessionhello) | 0.1 and 0.2; 0.2 only adds | `protocol` of `session.hello`, both ways | `version_mismatch`, with the versions the server speaks |
| [Script host wire](script-host-wire.md#version) | 0.1 | `protocol` of `session.hello`, both ways | The host does not start; the Script's log names both versions |
| [Runner format](scene-suite.md#runner-format-version) of `x3d run` and `x3d_scene_run` | 1 | `format` of every result and `--batch` error | The scripts stop with one error |
| [`extras.x3d`](subsystems/gltf-export.md#extras-format) in exported glTF | 1 | `format` of every `extras.x3d` object | The importer leaves these extras out, with a warning, and reads the rest of the file |
| [`x3d validate --json`](subsystems/cli-suite.md#json-formats) | 1 | `format` of the report | The reader checks it |
| [`--report`](subsystems/cli-suite.md#json-formats) of `x3d import`, `convert` and `extract` | 1 | `format` of the report | The reader checks it |
| [`x3d sim --json`](subsystems/cli-suite.md#json-formats) | 1 | `format` of the trace | The reader checks it |

One rule holds for every version above except X3DRC's, which also rises when
something is added:

| Change | Version |
|---|---|
| An addition that existing readers ignore, or that the other side refuses by name | Stays |
| A name or key removed, renamed or given another type | Goes up |
| Another meaning, unit, default or spelling for what exists | Goes up |
| Something new that every reader or writer now needs | Goes up |

So a reader ignores what it does not know and checks the version. A `format` is
a whole number. The runner format, the two reports and `extras.x3d` had none at
first: without the key they are in format 1. `x3d sim --json` printed a bare array then.

These have no version. They can change in any commit, and the
[changelog](https://github.com/delta9000/x3d-cpp/blob/main/CHANGELOG.md) names what a reader must change:

| Surface | What to go by |
|---|---|
| The browser viewer's [page-script API](examples/web.md#files) and [`<x3d-viewer>`](examples/web.md#embed-a-world): modules, methods, properties and event names | Serve the page modules and the wasm from one build |
| The [Python package](python-api.md) and the [Rust crate](subsystems/rust-crate.md) | Each refuses a C library of another ABI major |
| The [Java classes of a Script](script-host-wire.md#java-api), `org.web3d.x3d.sai` | The names and signatures of Xj3D's package |
| Commands, options and exit codes of [`x3d`](subsystems/cli-suite.md) and [`x3drc-serve`](x3drc-serve.md), and the text they print | `x3d --version` names the release |
| The X3DRC [policy file](x3drc.md#roles-and-policy) | A member the server does not know is an error |
| [Lesson files](examples/web.md#playground-and-lessons) of the playground | |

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

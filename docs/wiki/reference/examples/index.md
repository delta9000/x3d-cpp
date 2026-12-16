---
title: Examples
summary: Every example program in the repository, what it shows, how it is built and where its page is.
tags: [reference, examples]
updated: 2026-12-13
related:
  - cpu-raster.md
  - poc-renderer.md
  - x3d2svg.md
  - web.md
  - webgpu.md
  - wgpu-host.md
---

# Examples

All examples live under `examples/`. The renderers are consumers of the SDK,
not part of it.

## SDK façade programs

These headless programs link `x3d_cpp::sdk`. The first includes
`x3d/document.hpp` and the other two include `x3d/extract.hpp`.
Set `X3D_CPP_BUILD_EXAMPLES=ON` to build them. With
`X3D_CPP_BUILD_TESTS=ON`, CTest runs each program with its built-in scene.
Both options default to ON in a top-level build.

| File | Target | Shows |
|---|---|---|
| `01_load_validate_convert.cpp` | `x3d_example_01_load_validate_convert` | Load an optional scene path or a built-in scene, report diagnostics, and print previews of XML, JSON, and ClassicVRML output |
| `02_extract_render_feed.cpp` | `x3d_example_02_extract_render_feed` | Load an optional scene path or a built-in scene, take a full snapshot, and print items, camera, lights, and a per-tick delta |
| `03_attach_behavior_tick.cpp` | `x3d_example_03_attach_behavior_tick` | A custom `System` that rotates a Transform in a built-in scene through `ctx.writeField` |

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXAMPLES=ON
cmake --build build -j4 --target x3d_example_01_load_validate_convert \
  x3d_example_02_extract_render_feed x3d_example_03_attach_behavior_tick
./build/x3d_example_01_load_validate_convert
./build/x3d_example_02_extract_render_feed
./build/x3d_example_03_attach_behavior_tick
```

## Installed-package consumer

`examples/embed_minimal/` is a separate CMake project that finds an installed
x3d-cpp through `CMAKE_PREFIX_PATH`.

| Source | Target | Shows |
|---|---|---|
| `authoring.cpp` | `x3d_embed_authoring` | Builds a scene with `SceneBuilder` and writes `hello.x3d`; links only `x3d_cpp::authoring` |
| `main.cpp` | `x3d_embed_minimal` | `RuntimeSession`, `fullSnapshot()`, then tick and `delta()`. Takes an optional scene path and defaults to `hello.x3d` |
| `native_host.cpp` | `x3d_embed_native_host` | The [native host contract](../native-host-contract.md) checks |
| `ext.cpp` | `x3d_embed_ext` | The opt-in extension layer. Install the SDK with `-DX3D_CPP_BUILD_EXT=ON`, configure the example with `-DX3D_EMBED_EXT=ON`, and pass the installed `share/x3d_cpp/ext` directory as the argument |
| `script.cpp` | `x3d_embed_script` | An inline ECMAScript Script through `x3d_cpp::quickjs`, with its output ROUTEd to a Transform. Install the SDK with `-DX3D_CPP_BUILD_QUICKJS=ON` (the default) and configure the example with `-DX3D_EMBED_SCRIPT=ON` |

`scripts/verify_install_embed.sh` installs the package and chains these
programs. See [Build and install the SDK](../../how-to/build-and-install.md#check-the-install).

## Out-of-SDK consumers

The renderers are off by default.

| Example | Build option | mise task | Page |
|---|---|---|---|
| CPU rasterizer and GLSL emulation | `X3D_CPP_BUILD_CPURASTER` (builds `X3D_CPP_BUILD_STB`) | `mise run cpuraster` | [Headless CPU rasterizer](cpu-raster.md) |
| OpenGL renderer | `X3D_CPP_BUILD_POC` | `mise run poc` | [PoC OpenGL renderer](poc-renderer.md) |
| SVG projector (façade only, no dependencies) | `X3D_CPP_BUILD_X3D2SVG` | `mise run x3d2svg` | [Headless SVG projector](x3d2svg.md) |
| C ABI in WebAssembly: browser viewer and WebGPU renderer | Separate Emscripten project, `examples/web/` | `mise run web`, `mise run web-webgpu`, `mise run web-webgpu-suite` | [Browser viewer](web.md), [WebGPU renderer](webgpu.md) |
| Native WebGPU renderer on Vulkan | `X3D_CPP_BUILD_C_API` and Cargo, `examples/wgpu_host/` | `mise run wgpu-pixels` | [Native wgpu host](wgpu-host.md) |

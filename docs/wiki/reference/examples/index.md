---
title: Examples
summary: Every example program in the repository, what it shows, how it is built and where its page is.
tags: [reference, examples]
updated: 2026-12-26
related:
  - cpu-raster.md
  - poc-renderer.md
  - x3d2svg.md
  - web.md
  - webgpu.md
  - wgpu-host.md
  - wgpu-host-embedding.md
  - wgpu-host-checks.md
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
| `01_load_validate_convert.cpp` | `x3d_example_01_load_validate_convert` | Load an optional scene path or a built-in scene, report range, PROTO and Inline diagnostics, and print previews of XML, JSON, and ClassicVRML output |
| `02_extract_render_feed.cpp` | `x3d_example_02_extract_render_feed` | Load an optional scene path or a built-in scene, wire an `X3DExecutionContext` with the built-in behaviors, take a full snapshot, and print items, camera, lights, bounds and the deltas of three frames in which one item moves |
| `03_attach_behavior_tick.cpp` | `x3d_example_03_attach_behavior_tick` | A custom `System` that rotates a Transform in a built-in scene through `ctx.writeField` |

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXAMPLES=ON
cmake --build build -j4 --target x3d_example_01_load_validate_convert \
  x3d_example_02_extract_render_feed x3d_example_03_attach_behavior_tick
./build/x3d_example_01_load_validate_convert
./build/x3d_example_02_extract_render_feed
./build/x3d_example_03_attach_behavior_tick
```

## Integration programs

Each program in `examples/integrations/` does one job a host has, checks its
own result and exits 0 when it holds. The same options as above build them, as
the target and ctest `x3d_integration_<name>`.

| Program | Links | Shows |
|---|---|---|
| `museum` | `x3d_cpp::sdk` | A touchscreen: camera rays from pixels, `pick()`, `pointingSensors()`, and pointer input that toggles a light |
| `ticket_kiosk` | `x3d_cpp::sdk` | Keyboard input to a StringSensor, and a field listener that collects each entry |
| `live_scoreboard` | `x3d_cpp::sdk` | A LayoutLayer label pinned in pixels while the surface changes size, its scissor region, and a replaced baseline in `delta()` |
| `security_monitor` | `x3d_cpp::sdk` | `renderedTextures()`: a RenderedTexture's own camera and scene, when to draw it, and when to save its image |
| `design_library` | `x3d_cpp::sdk` | EXTERNPROTO urls through host resolvers: a pending url waits, a failed one falls back |
| `hangar_bay` | `x3d_cpp::sdk` | An Inline whose EXTERNPROTO arrives later, an IMPORTed node, and a node id that stays the same |
| `gallery_ingest` | `x3d_cpp::sdk` | `loadDocument()` with `ParseLimits`: limits, cancellation, a deadline, and the status of each |
| `machine_glb` | `x3d_cpp::sdk` | Millimetres through UNIT, `writeGlb()`, and measuring the reloaded glTF. An optional argument saves the GLB |
| `skylight_undo` | `x3d_cpp::sdk` | `SceneBuilder`: remove a node with a ROUTE, put both back, rename it, write XML and run it |
| `robot_arm` | `x3d_cpp::sdk` | `solveJointChainIK()` with joint stiffness, applied to the scene and measured in the extracted transform |
| `js_lost_property` | `x3d_cpp::sdk`, `x3d_cpp::quickjs` | Two ECMAScript Scripts that share data through the scene's metadata |
| `cabi_pinsetter` | `x3d_cpp::c_api` | The C API render loop: snapshot, deltas, and recovery after a missed tick |
| `cabi_camp_cache` | `x3d_cpp::c_api` | The C API's list of resource urls, and rewriting them as a document is written |

The last three need `X3D_CPP_BUILD_QUICKJS` or `X3D_CPP_BUILD_C_API`.

## Source-tree C++ host

`examples/embed_minimal/` is a separate CMake project that adds the x3d-cpp
checkout with `add_subdirectory` (`X3D_CPP_SOURCE_DIR`, default `../..`). The
x3d-cpp build also compiles and runs each program as the ctest named below.

| Source | Target | ctest | Shows |
|---|---|---|---|
| `authoring.cpp` | `x3d_embed_authoring` | `x3d_authoring_link_contract` | Builds a scene with `SceneBuilder` and writes `hello.x3d`; links only `x3d_cpp::authoring` |
| `main.cpp` | `x3d_embed_minimal` | `x3d_embed_consumer` | `RuntimeSession`, `fullSnapshot()`, then tick and `delta()`. Takes an optional scene path and defaults to `hello.x3d` |
| `native_host.cpp` | `x3d_embed_native_host` | `x3d_native_host_contract` | The [native host contract](../native-host-contract.md) checks |
| `script.cpp` | `x3d_embed_script` | `x3d_embed_script` | An inline ECMAScript Script through `x3d_cpp::quickjs`, with its output ROUTEd to a Transform |
| `ext.cpp` | `x3d_embed_ext` | `x3d_ext_embed_example` | The opt-in extension layer. Configure with `-DX3D_EMBED_EXT=ON` and pass `runtime/ext/protos` as the argument |

The programs are run from the build directory. Each exits 0 on success:

```sh
cmake -S examples/embed_minimal -B build-embed -G Ninja -DX3D_EMBED_EXT=ON
cmake --build build-embed
cd build-embed
./x3d_embed_authoring && ./x3d_embed_minimal
./x3d_embed_native_host
./x3d_embed_script
./x3d_embed_ext ../runtime/ext/protos
```

See [Build, embed and install x3d-cpp](../../how-to/build-and-install.md#try-the-example-host).

## Java Script

`examples/java_script/` is a Script node written in Java: each second `BoxTower.java` adds a box to
a Transform, until its `limit`. [Run Java Scripts](../../how-to/run-java-scripts.md#change-the-rest-of-the-scene)
has the commands. The `x3drc_java_hosts` ctest compiles and runs it.

## Out-of-SDK consumers

The renderers are off by default.

| Example | Build option | mise task | Page |
|---|---|---|---|
| CPU rasterizer and GLSL emulation | `X3D_CPP_BUILD_CPURASTER` (builds `X3D_CPP_BUILD_STB`) | `mise run cpuraster` | [Headless CPU rasterizer](cpu-raster.md) |
| OpenGL renderer | `X3D_CPP_BUILD_POC` | `mise run poc` | [PoC OpenGL renderer](poc-renderer.md) |
| SVG projector (façade only, no dependencies) | `X3D_CPP_BUILD_X3D2SVG` | `mise run x3d2svg` | [Headless SVG projector](x3d2svg.md) |
| C ABI in WebAssembly: browser viewer and renderer for WebGPU and WebGL2 | Separate Emscripten project, `examples/web/` | `mise run web`, `mise run web-webgpu`, `mise run web-webgpu-suite`, `mise run web-webgl2-suite` | [Browser viewer](web.md), [WebGPU renderer](webgpu.md) |
| Native WebGPU renderer on Vulkan | `X3D_CPP_BUILD_C_API` and Cargo, `examples/wgpu_host/` | `mise run wgpu-pixels` | [Native wgpu host](wgpu-host.md), [embedding](wgpu-host-embedding.md), [checks](wgpu-host-checks.md) |

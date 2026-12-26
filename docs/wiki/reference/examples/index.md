---
title: Examples
summary: Every example program in the repository, what it shows, how it is built and where its page is.
tags: [reference, examples]
updated: 2026-12-26
related:
  - explorations.md
  - extremes.md
  - frontiers.md
  - coverage.md
  - workflows.md
  - atlas.md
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

## Domain integrations

Each file in `examples/integrations/` is a separate C++20 program. It includes
its scene and any host inputs, prints the results and exits with a nonzero
status if a check fails. The examples run offline without a window, graphics
card or sound device. Their small, synthetic datasets are for exercising the SDK.

From the repository root, enable the extension layer, C adapter and
QuickJS for all 610 programs. Disabling extensions omits the ten `ext_`
programs. Without the C adapter, the ten `cabi_` programs are absent.
Disabling QuickJS omits `spice_blend`, `fossil_gallery` and the ten
`js_` programs. Use `-V` to see the successful measurements too.

```sh
cmake --preset dev -DX3D_CPP_BUILD_EXT=ON -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_QUICKJS=ON
cmake --build build --target x3d_integrations --parallel 4
ctest --test-dir build -L integration --output-on-failure
```

Each target and CTest name is `x3d_integration_` followed by the filename
without `.cpp`. For example, to build and run just the vise export and
save the verified model, use the following commands.

```sh
cmake --build build --target x3d_integration_machine_glb
./build/x3d_integration_machine_glb build/vise.glb
```

The field table covers the original ten. Each of the next six sets has its own
build target, test label, measurements and reproduction notes.

| Collection | Programs | Build target | CTest label |
|---|---:|---|---|
| [Domain explorations](explorations.md) | 50 | `x3d_explorations` | `exploration` |
| [Extreme cases](extremes.md) | 50 | `x3d_extremes` | `extreme` |
| [SDK integrations 111–160](frontiers.md) | 50 | `x3d_frontiers` | `frontier` |
| [Node coverage at 210 programs](coverage.md) | 50 | `x3d_coverage_cases` | `node-coverage` |
| [Application workflows at 410 programs](workflows.md) | 200 | `x3d_workflows` | `workflow` |
| [Field coverage and full integration report](atlas.md) | 200 | `x3d_atlas` | `atlas` |

| Field | Source | What the host checks |
|---|---|---|
| Acoustics | `acoustics.cpp` | Measures relative signal power from the built-in DSP at seven listener positions, including silence outside a loudspeaker's range and recovery on re-entry. |
| Retail | `catalog.cpp` | Resolves a rug swatch after a missing image and a pending response. Changing the weave updates the material and returning to the first weave reuses the decoded pixels. |
| Flight simulation | `flight_deck.cpp` | Projects runway lights onto two adjacent displays. Checks the seam rays and per-display visibility as the pilot moves. |
| Hydrology | `floodplain.cpp` | Clips terrain triangles at five water levels and compares flooded area and storage with a trapezoidal basin. Prints CSV. |
| Manufacturing | `machine_glb.cpp` | Exports a millimetre-scale vise to GLB, reimports it and checks mesh reuse, finishes and the 64 mm jaw opening. An optional path writes the GLB. |
| Museum exhibits | `museum.cpp` | Picks a globe through a camera, cancels a drag and toggles an inspection light through a TouchSensor and ROUTEs. |
| Robotics | `robot_arm.cpp` | Solves a two-joint arm with H-Anim inverse kinematics and checks the rendered tool position for two reachable stations and a raised tray. |
| Surveying | `survey.cpp` | Converts WGS84 stakes across the antimeridian into local coordinates and measures plan area and sloping fence length. |
| Traffic engineering | `traffic.cpp` | Samples a ClassicVRML junction every quarter second for two cycles. Checks the two visible signals against their timing plan and prints transitions as CSV. |
| Logistics | `warehouse.cpp` | Rejects a double booking, checks the rollback, then moves two pallets in one scene edit and verifies their identities and positions. |

The examples link `x3d_cpp::sdk`. The acoustics target also compiles the
[built-in audio backend](../subsystems/sound.md). Each program sets its
own inputs, so the order of execution does not matter.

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
| C ABI in WebAssembly: browser viewer and WebGPU renderer | Separate Emscripten project, `examples/web/` | `mise run web`, `mise run web-webgpu`, `mise run web-webgpu-suite` | [Browser viewer](web.md), [WebGPU renderer](webgpu.md) |
| Native WebGPU renderer on Vulkan | `X3D_CPP_BUILD_C_API` and Cargo, `examples/wgpu_host/` | `mise run wgpu-pixels` | [Native wgpu host](wgpu-host.md) |

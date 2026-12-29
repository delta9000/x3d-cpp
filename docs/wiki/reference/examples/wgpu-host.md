---
title: Native wgpu host
summary: Build and run the Rust renderer that draws X3D worlds with wgpu, and see how it draws them.
tags: [reference, examples, rendering, webgpu, c-api]
updated: 2026-12-29
related:
  - index.md
  - wgpu-host-embedding.md
  - wgpu-host-checks.md
  - webgpu.md
  - cpu-raster.md
  - ../c-api/index.md
  - ../subsystems/rust-crate.md
  - ../../explanation/decisions/0117-native-wgpu-host.md
---

# Native wgpu host

`examples/wgpu_host/` draws X3D worlds with wgpu on Vulkan. It runs a world with the
[`x3d` crate](../subsystems/rust-crate.md) and uses the shaders of the
[browser renderer](webgpu.md). The SDK itself has no wgpu dependency.

| To | See |
|---|---|
| Write a picture of a scene | This page |
| Draw worlds in your own window, egui program or CAVE | [Embed the wgpu renderer](wgpu-host-embedding.md) |
| Find out how its pictures are checked and how fast it is | [Checks of the wgpu host](wgpu-host-checks.md) |

## Build and render

The Linux build needs CMake, Ninja, a C++20 compiler, Rust 1.90 or later with
Cargo and libclang for bindgen. The shaders are committed as WGSL
([generated files](#generated-files)). Rendering needs the Vulkan loader
and a driver that supports blending into RGBA32Float attachments and, for
four samples, multisampling that format. Run from the repository root.

```sh
cmake -S . -B build-wgpu -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_CPURASTER=ON -DX3D_CPP_BUILD_PLMPEG=ON \
  -DX3D_CPP_WERROR=OFF -DX3D_CPP_BUILD_TESTS=OFF
cmake --build build-wgpu --target x3d_c x3d_cpu_raster
export X3D_C_LIB_DIR="$PWD/build-wgpu/adapters/c_api"
cargo build --locked --release --manifest-path examples/wgpu_host/Cargo.toml \
  --target-dir build-wgpu/cargo
build-wgpu/cargo/release/x3d-wgpu examples/web/web/worlds/scripts.x3d \
  -o build-wgpu/frame.ppm -w 512 -H 384 --samples 4
```

The [crate's variables](../subsystems/rust-crate.md#building) select the library.
The executable embeds its directory as a search path. A consuming binary or
shared library sets its own.

| Argument | Meaning |
|---|---|
| Scene path | Local input document. Relative image files resolve under the scene directory. |
| `-o FILE` | Required output path. Rows run from top to bottom. |
| `-w W -H H` | Width and height in pixels. Both default to 96. The image must fit the device limits and 16,777,216 pixels. |
| `--samples 1\|4` | One sample by default. At four samples the resolve averages the stored bytes and rounds ties up. |
| `--camera FILE` | Supply a [host view and projection](cpu-raster.md#host-camera) for a single render. |
| `--splat-lod PX COUNT` | Merge Gaussian splats narrower than PX pixels and draw at most COUNT per layer ([level of detail](../subsystems/extract-splats.md#level-of-detail)), for a single render. |
| `-h`, `--help` | Print the usage and exit. |
| `--batch` | Read one tab-separated line per request with scene, output, width, height and samples. Print `ok` after each file. A batch shares the device and pipelines. Each request starts a fresh session. |
| `--window SCENE SECONDS` | [Time a window](wgpu-host-checks.md#window-timing), 1920 × 1080 unless `-w` and `-H` say otherwise. |
| `--cave SCENE FRAMES [--live]` | Render [CAVE frames](wgpu-host-embedding.md#cave-frames) and print per-frame CPU times as CSV. `--live` selects live drawing. |

The command writes one still picture: it sets the surface size, ticks once at time zero and
takes a full snapshot. With `--camera` it registers the camera's matrix, eye, up vector and
pixel size before the tick and takes the snapshot for that view. It uses the built-in 8×8
glyphs, leaves navigation off, and fits the camera to a scene without a Viewpoint or
LayerSet.

## How a frame is drawn

Each layer draws in this order:

1. The background, black without a bound node (§7.2.2).
2. Opaque geometry, then the boxes of `bboxDisplay` as [white lines](cpu-raster.md#what-it-covers).
3. Blended geometry from back to front.
4. Volumes, which read the depth of what is already there.
5. Gaussian splats.

### Depth

| Pass | Depth |
|---|---|
| Cameras | Reverse Z: cleared to zero, greater values win |
| Perspective | An infinite far plane, unless the camera sets `far_limited` |
| Orthographic views and depth captures without a limit | The far distance is twice the greater of the near distance and the deepest scene bound. In a perspective depth capture it sets the white point only |
| Shadow maps | Cleared to one, less-than test, positive slope bias |

### Gaussian splats

Splats of all placements share one distance order. Compute passes project them and
[list the splats of each tile](webgpu.md#gaussian-splats). A fullscreen pass then reads the
layer's RGBA8Unorm colour and Depth32Float depth per sample, blends in linear light and
encodes to sRGB once per layer
([ADR-0120](../../explanation/decisions/0120-linear-splat-blending.md)). With later layers
to come, the samples go back to the float attachment, so all four survive until the resolve.

The device keeps the attributes of each set of splats while the session holds them. A moved
placement rewrites its own, and a new eye only sorts again.

`Session::splat_lod` draws merged splats instead
([level of detail](../subsystems/extract-splats.md#level-of-detail)). The device keeps the
hierarchy of each set and one cut for each eye and layer, and takes the cut again when the
eye or a placement moves. The runtime takes it when the hierarchy exceeds the device's
limits.

### Images

Files resolve through a synchronous callback, which confines reads to the scene directory
and accepts data URLs. The host decodes PNG, JPEG, GIF, BMP and WebP images and reads the
top mip of DDS cube maps. The NRRD, DDS, DICOM and `.vol` files of an ImageTexture3D go
through [`x3d_voxels_decode`](../c-api/render-feed.md#volume-files).

| Rule | Detail |
|---|---|
| Cube faces | Material and EnvironmentLight cubes read their composed faces through their own C ABI calls. An EnvironmentLight keeps each face's size and its magnification filter. Diffuse projection needs all six faces; a missing specular face samples white |
| Shared images | Materials that name the same file URLs with the same mip, volume and cube use share one texture for each device, as do equal inline pixels. The entries belong to one session |
| Read again | After the node's [`refresh_generation`](../c-api/render-feed.md) changes (§9.3.2), or after the last material with the image is gone, which frees the texture |
| Not shared | Backgrounds, projectors, EnvironmentLights and volumes decode their own images |

`Session::decode_in_background` moves the image files of materials to as many as eight
threads, for a session that draws on one device. Until its image is ready, a shape is drawn
without it or with the one before. Each update then spends up to 8 ms putting images in, and
`Session::decoding` counts those still missing. Files under 16 KiB, refreshed images, DDS
cube maps, composed textures and the images of backgrounds, lights, volumes and author
shaders are still decoded where they are read.

### Movies

A MovieTexture draws the MPEG-1 movie its session opened, when the C library has
`X3D_FEATURE_MOVIES`. Up to four threads read, open and decode a session's movies, so
a tick or a frame never waits for one. A picture that is not ready yet leaves the last
one up, and a movie that is still opening leaves the texture out.

| Textures | Drawing |
|---|---|
| Material textures, background faces, projector images, 2D samplers of author shaders | Take each new picture in place, with its mipmaps. A movie that opens rebuilds the scene once. |
| EnvironmentLight faces, slices of a composed volume or cube | Keep the picture of the moment they were read |

A single render and `Session::tick` wait for every movie's picture at that time. A
session's movies hold at most 1 GiB, files and pictures together.
`Session::update_movies` keeps their sound and duration going when there is a tick but
no frame, and `Session::take_problems` says why one did not open.

### Author shader programs

A shape with a usable ComposedShader or ProgramShader is drawn by it, under the
rules of the [WebGPU renderer](webgpu.md#author-shader-programs). The session's
shader callbacks run naga on the
[translated GLSL](../subsystems/shaders.md#translation-for-webgpu-wgpu-and-vulkan) during the
tick, on a thread with a stack of its own, and the pipelines take naga's modules without a WGSL step. The host
installs the callbacks with its glyphs. Room frames draw these shapes
for each eye after the kept surfaces, as they do particles.

### Buffers and visibility

- Meshes with equal packed vertices and indices share one vertex buffer, one index buffer
  and one CPU copy for each device, freed with the last mesh that uses them. wgpu does work
  in every pass for every live buffer, so a pair for each placement would cost CPU time in
  each eye. Skinned and particle meshes keep buffers of their own.
- The host asks for [placement masks](../c-api/views.md#placement-visibility) for each layer
  viewport, RenderedTexture and cube face, and batches each light's shadow faces after
  fitting them. Projector rays and the sorting of blended shapes use the full list before
  draws are skipped.
- For a layer with a shadowed projector and a receiver, frame binding 9 holds the
  [tree of caster triangles](webgpu.md#projectors-and-cube-maps) in eye space, scaled by the
  inverse layer diagonal. Blended shapes and casters outside the projector's scope
  contribute, before particle expansion, clipping and material tests.

## Source files

| Source | Responsibility |
|---|---|
| `src/lib.rs`, `src/main.rs` | The `x3d_wgpu` library and the `x3d-wgpu` executable over it |
| `src/cave.rs`, `src/cave/cache.rs` | Room frames, host deltas, eyes, visibility, retained targets and live and exact drawing |
| `src/world_view.rs` | A world in a window, through its own cameras |
| `generated/`, `generate.py`, `extract.mjs`, `build.rs` | [Generated files](#generated-files) and the check that they are current |
| `src/feed.rs`, `src/camera.rs` | Session and handle lifetimes, snapshot, camera fitting, layer and clip rectangles |
| `src/gpu.rs`, `src/render.rs` | Resource layouts, pipelines, per-item uniforms, nested RenderedTexture passes, generated cube faces, colour and depth passes, MSAA resolve and padded readback |
| `src/mesh.rs`, `src/material.rs`, `src/images.rs`, `src/decoding.rs` | Deformed mesh and particle uploads, lines, points, glyphs, front and back materials, hatch settings, texture stages, 3D slices, cube maps, mipmaps and image decoding |
| `src/movies.rs` | [Movies](#movies): opening and decoding on worker threads, and the textures that show them |
| `src/program.rs` | [Author shader programs](#author-shader-programs): the session's shader callbacks, compiled programs, their textures, samplers and uniforms |
| `src/lighting.rs`, `src/shadow.rs`, `src/occluders.rs` | Background and fog, scoped lights, projectors and the tree of their casters, shadow depth layers, environment maps and irradiance projection |
| `src/volume.rs`, `src/splats.rs` | Packed voxel and transfer tables, style operations and isosurfaces, splat covariances, spherical harmonics, compute sorting, tile lists and the batches kept between frames |

### Generated files

`generated/` holds what the host takes from the browser renderer: the WGSL of
the `vulkan` modules in `examples/web/shaders/modules.json`, the buffer
layout, the MultiTexture mode order and the glyph atlas. It is committed, so a
Cargo build runs no other tool. After a change to one of the sources, run

```sh
mise run wgpu-gen    # python3 examples/wgpu_host/generate.py
```

This needs Python 3, Node and the [Slang](https://github.com/shader-slang/slang/releases)
compiler `slangc` in the version `mise.toml` pins, on `PATH` or named by
`SLANGC`. Another version can write different WGSL.

| Check | Finds |
|---|---|
| `build.rs` | A `.slang` file or `modules.json` that changed without `generated/`. The build stops. |
| `generate.py --check`, at the start of `mise run wgpu-pixels` | Any difference from what the sources give now |
| `shaders_are_valid` | WGSL that naga refuses |

### Vulkan modules

The `vulkan` modules are the browser's modules with [options](webgpu.md#shader-options), and
three more: `retained` and `instances`, which are `surface` for
[retained draws](wgpu-host-embedding.md#cave-frames), and `scatter`, which updates their
transform table. `surface-instanced` is browser only.

| Option | Why the host sets it |
|---|---|
| `SNAPPED_COVERAGE` | Drivers snap vertices differently from the CPU. Triangles use the capture entry points, which interpolate from unsnapped positions. Shadow coverage uses the same grid. |
| `LATE_DISCARD` | Lavapipe crashes when a discard precedes derivatives, as in Text with an image texture. |
| `PER_SAMPLE_CAPTURE` | Naga 31 declares a `sample_mask` output as a scalar, which Vulkan rejects (`VUID-SampleMask-SampleMask-04359`). |
| `FOLDS_CONSTANT_PRODUCTS` | Mesa folds the renderer’s split division by 255 to a single rounded reciprocal, which moves some texels across a half-byte boundary. An integer shift preserves the high part. |
| `SPLIT_PRODUCTS` | Vulkan permits fusing a multiply and an add, and Mesa fuses them. Every product passes through an integer OR with a uniform zero, and the point transform and squared length sum in the CPU skinner's order, so on lavapipe the skinned positions and normals equal `x3d_session_item_deformed_mesh` bit for bit (`skinned_poses`). |
| `FLOAT_TARGET`, `SHADER_BLEND` | A float target keeps the source colour through blending. The native pass clamps lit colour at byte storage and rounds half steps up before another transparent draw and at readback. The four-sample resolve averages the four rounded bytes. |

`Mode::Smooth` draws Text with `fsText` (`SMOOTH_TEXT`), so a pixel at a letter's edge
takes its share of four samples. The other modes match the CPU rasterizer, which keeps or
drops whole pixels.

`Mode::Live` and `Mode::Smooth` draw each line segment as one polygon with `vsSegment`
(`LINE_QUADS`), so its cost does not depend on its length on screen. Exact mode draws the
steps of the CPU rasterizer, with a vertex for each pixel of the target's longer side. A
transparent wide line takes its opacity once; the steps of exact mode blend over each other.
The shader finds where a line pattern stands by walking back along the polyline. For a
polyline of more than 512 segments, or a mesh drawn in parts, `pattern_offsets` counts it on
the CPU for each eye instead, and such a line is not retained.

Live triangle pipelines set the constants `classicSurface` for simple Phong or
unlit materials and `fullCoverage` when no fragment can discard. Both keep
shadow lookups.

---
title: Native wgpu host
summary: Build the headless Rust renderer and compare its Vulkan output with the pixel models and CPU rasterizer.
tags: [reference, examples, rendering, webgpu, c-api]
updated: 2026-12-16
related:
  - index.md
  - webgpu.md
  - cpu-raster.md
  - ../c-api/index.md
  - ../../explanation/decisions/0117-native-wgpu-host.md
---

# Native wgpu host

`examples/wgpu_host/` renders a local X3D scene into a binary RGB PPM with
wgpu on Vulkan. It links the [C ABI](../c-api/index.md) and uses the WGSL of the
[browser renderer](webgpu.md). The SDK has no wgpu dependency.

## Build and render

The Linux build needs CMake, Ninja, a C++20 compiler, Rust with Cargo,
libclang for bindgen, Python 3 and Node. Rendering needs the Vulkan loader
and a driver that supports blending into RGBA32Float attachments and, for
four samples, multisampling that format. The pixel gate also needs the
Khronos validation layer (`vulkan-validation-layers` on Fedora,
`vulkan-validationlayers` on Debian). Run from the repository root.

```sh
cmake -S . -B build-wgpu -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DX3D_CPP_BUILD_C_API=ON -DX3D_CPP_BUILD_CPURASTER=ON \
  -DX3D_CPP_WERROR=OFF -DX3D_CPP_BUILD_TESTS=OFF
cmake --build build-wgpu --target x3d_c x3d_cpu_raster
cargo build --locked --release --manifest-path examples/wgpu_host/Cargo.toml \
  --target-dir build-wgpu/cargo
build-wgpu/cargo/release/x3d-wgpu examples/web/web/worlds/scripts.x3d \
  -o build-wgpu/frame.ppm -w 512 -H 384 --samples 4
```

`X3D_C_LIB_DIR` selects a directory containing the matching shared library.
The default is `build-wgpu/adapters/c_api`. The build embeds its absolute
path as a library search path. The host checks the ABI version at startup.

| Argument | Meaning |
|---|---|
| Scene path | Local input document. Relative image files resolve under the scene directory. |
| `-o FILE` | Required output path. Rows run from top to bottom. |
| `-w W -H H` | Width and height in pixels. Both default to 96. The image must fit the device limits and 16,777,216 pixels. |
| `--samples 1\|4` | One sample by default. At four samples the resolve averages the stored bytes and rounds ties up. |
| `--camera FILE` | Supply a [host view and projection](cpu-raster.md#host-camera) for a single render. |
| `--batch` | Read one tab-separated line per request with scene, output, width, height and samples. Print `ok` after each file. A batch shares the device and pipelines. Each request starts a fresh session. |
| `--cave SCENE FRAMES [--live]` | Render [CAVE frames](#cave-frames) and print per-frame CPU times as CSV. `--live` selects live drawing. |

## Render path

The host sets the surface dimensions, ticks at time zero and takes a full
snapshot. With `--camera` it registers the combined matrix, eye, up vector
and pixel size before ticking and calls `x3d_session_snapshot_view` for view zero.
It uses the built-in 8×8 glyphs, disables interactive navigation
and fits an unbound camera for scenes without a LayerSet. Each layer draws
its background, opaque geometry and back-to-front transparency. Volumes read
the resulting depth. Splats share a distance order across placements.
A compute pass projects them and marks candidate splats per tile. A fullscreen
pass reads the layer’s RGBA8Unorm colour and Depth32Float depth per sample,
accumulates source-over in linear light and encodes to sRGB once per layer
([ADR-0120](../../explanation/decisions/0120-linear-splat-blending.md)).
The host copies the byte samples back to the float attachment for subsequent
layers, preserving all four samples until resolve.

Camera passes clear depth to zero and keep greater values. Perspective
uses an infinite far plane unless the camera sets `far_limited`. Unlimited
orthographic views and depth captures use twice the greater of the near
distance and the deepest scene bound for the far distance. For perspective
depth captures this distance sets the white point only. Shadow maps clear
to one and use a less-than test with positive slope bias.

| Source | Responsibility |
|---|---|
| `src/lib.rs`, `src/main.rs` | The `x3d_wgpu` library and the `x3d-wgpu` executable over it |
| `src/cave.rs`, `src/cave/cache.rs` | Room frames, eyes, visibility and drawing targets; the retained cache, live and exact drawing, and `draw_into` |
| `build.rs`, `extract.mjs` | Generate native FFI declarations, capture WGSL and layout sizes, validate the modules and build the glyph atlas in Cargo’s output directory |
| `src/feed.rs`, `src/camera.rs` | Session and handle lifetimes, snapshot, camera fitting, layer and clip rectangles |
| `src/gpu.rs`, `src/render.rs` | Resource layouts, pipelines, per-item uniforms, nested RenderedTexture passes, generated cube faces, colour and depth passes, MSAA resolve and padded readback |
| `src/mesh.rs`, `src/material.rs`, `src/images.rs` | Deformed mesh and particle uploads, lines, points, glyphs, front and back materials, hatch settings, texture stages, 3D slices, cube maps, mipmaps and image decoding |
| `src/lighting.rs`, `src/shadow.rs` | Background and fog, scoped lights, projector occlusion, shadow depth layers, environment maps and irradiance projection |
| `src/volume.rs`, `src/splats.rs` | Packed voxel and transfer tables, style operations and isosurfaces, splat covariances, spherical harmonics and compute sorting |

Local resources resolve through a synchronous C callback. The host confines
file reads to the scene directory and accepts data URLs. It decodes PNG,
JPEG, GIF, BMP and WebP images and reads the top mip of DDS cube maps.
Material and EnvironmentLight cubes use their respective C ABI stage
accessors for composed faces. EnvironmentLight preserves each face’s size
and specular magnification filter. Diffuse projection requires all six faces.
A missing specular face samples white.

For a layer with a shadow-enabled projector and a receiver, frame binding 9
holds indexed caster triangles in eye space, scaled by the inverse layer
diagonal. Blended shapes and casters outside the projector’s scope contribute
before particle expansion, clipping and material tests. Each triangle uses
48 bytes. Author GLSL programs are outside the WebGPU material model.

The shader constructors for capture, irradiance, splat sorting, projection,
compositing and byte resolve run lazily. The extractor records
`createShaderModule` calls for both sample counts without submitting GPU
commands. The frame pipelines supply the two volume depth variants.
The extractor also reads the renderer’s layout constants and
MultiTexture mode order. See [ADR-0117](../../explanation/decisions/0117-native-wgpu-host.md).

The host queries [placement masks](../c-api/views.md#placement-visibility) per
layer viewport, RenderedTexture and generated cube face. The snapshot renderer
batches each light's shadow faces after fitting them. Projector rays and transparent
sorting use the full list before the host skips draws.

## CAVE frames

`--cave` renders two eyes per wall of a 2 m cube at 1024 × 1024, 12 views per
frame. The room starts at the bound viewpoint except for the
[generated benchmarks](../../how-to/measure-tick-phases.md#12-view-cave-frame),
which use a tilted room near the grid center. A tracked head sways and yaws.
The eyes sit 64 mm apart along its x axis.

The first two frames warm up the renderer. The first prints per-eye visible
item counts to stderr. At the end, stderr gives p50/p99 for each eye in the
same order. The first eye drawn includes the batch's instance selection and
upload. The frame CSV on stdout uses host-thread CPU milliseconds for the
feed, visibility, group preparation, encoding, submission and total. It then
lists counts of prepared and drawn items, created objects, buffer writes,
pipelines, bindings and draw calls.

`src/cave.rs` advances the session once per room frame:

1. Register every eye's view volume, eye point and pixel size, then tick.
2. Read one delta and apply it to every drawing target. Removals apply before
   additions, because an addition in the same delta can reuse a removed ID.
3. Reread the layer, so a ROUTE to `NavigationInfo.headlight` takes effect
   even when the delta reports no lighting change.
4. Query visibility once per viewport size for all eyes. Eye `e` reads bit
   `e % 16` of the masks of the `e / 16`-th group of 16 views, so every
   target uses room-wide eye indices. Query a separate set of caster masks
   for each shadowed PointLight and SpotLight.

Drawing then makes no session calls. A target holds a cache for a range of
room eyes at one size; targets can differ in size and could record in
parallel. The head pose is separate from the wall cameras: the headlight
points along the head's forward vector, transformed into each eye's view
space, rather than along each wall camera's −Z, which would light the floor
from straight above.

`src/cave/cache.rs` keeps the layer's surfaces across frames. Placements have
slots in a shared matrix table and transform updates scatter into it with one
compute dispatch. The cache groups opaque meshes by pipeline, material,
viewport and clip. For each batch of up to 16 eyes it walks the instance
runs once, appends each placement's slot to the eyes in its mask and uploads
the packed lists together. Each eye issues one draw per visible mesh in a
group. Shadow-enabled texture projectors, generated cube maps,
RenderedTexture, volumes, splats, particles, more than one layer or any
other render target still use the full renderer for every eye.

Both modes draw [shadow maps](../../explanation/decisions/0113-reference-shadow-maps.md)
from the retained placements after applying transform updates. A caster
outside a wall's view can still shadow that wall. Each target reuses its
depth array and face bindings, growing them as needed. When only point and
spot lights cast shadows, the first eye draws the maps once per room frame.
Each eye gets its own lookup matrices. A shadowed DirectionalLight fits
receivers to the eye's frustum, so the target redraws the maps per eye and
lets the GPU clip directional casters.

| Mode | Triangles | Target | Blending |
|---|---|---|---|
| Exact (default) | `vsCapture` and `fsCapture`, with the snapshot renderer's clipping and 1/16-pixel coverage | RGBA32Float, encoded to RGBA8 after the layer | Source-over in float, rounded to bytes before each later transparent draw |
| Live (`--live`) | `vs` and `fs` from vertex and index buffers, hardware clipping and coverage | RGBA8Unorm | Source-over into bytes, sorted back to front without intermediate passes |

Small edits stay incremental. Each mesh upload carries a fingerprint of its
packed vertices and indices, taken once when it is read. The cache groups
instance runs by fingerprint and compares the full data only on a hit, so a
changing Text label or morphing face no longer rehashes every mesh. A
skin pose update reruns the placement's skin compute pass into its own vertex
buffer and uploads only the pose; the placement, its bindings and the cache
stay as they are. A skinned mesh is never shared with an instance run. A
geometry update keeps the placement's packed light offset while its
scoped light list, layer and render target are unchanged. Additions under
lights, changed light membership and geometry edits with projectors or
EnvironmentLight repack the lights and rebuild the cache. Removals leave
unused entries in place.

For a `lights_changed` delta, `cave::frame` calls
`scene.lights.refresh(scene.session, &mut scene.items)`. This reads the
current light descriptors and checks each placement's scoped indices.
A host applying its own deltas can use the same call after updating the
item list. A `true` result keeps the cache, including for a ROUTE to
`PointLight.intensity`. On `false`, the count or membership changed.
Repack with `Lights::read` and recreate the target caches with `Cache::new`
using the current items. Neither case needs a new session snapshot.
Supply fresh `Visibility` each room frame and share it across that frame's
eyes. `Visibility::query` alone supplies wall masks and leaves shadow
clipping to the GPU. Truncated deltas and changes to the background or
fog still cause `cave::frame` to return an error.

Live drawing keeps the capture entry points for triangles with
EnvironmentLight, image cube textures, back materials or hatching. Lines and
points use the same entry points in both modes. Instanced live draws select a
placement per instance and pass its slot to the fragment stage as a flat
varying. Transparent live draws premultiply in the shader and blend with
`one, one-minus-src-alpha`. Without this, the byte target would clamp a lit
colour above one before blending, unlike the float target. Pipeline keys
contain the kind, the specialization, the sample count and the colour format.

### Drawing into host targets

The crate is also a library, `x3d_wgpu`, for hosts that own presentation.
A host embeds it as follows.

| Step | API |
|---|---|
| Share the host's device | `gpu::Gpu::from_device(device, queue)` creates the modules and layouts on it. Exact mode needs `Gpu::FEATURES`; live mode needs no optional features. |
| Load and tick | `feed::Session::load`, then `cave::set_views` with every eye and `Session::tick` for the first scene. |
| Choose targets | A `cave::Target` per group of eyes at one square size, with `Cache::new(…, mode, side, format)`. The format is `Rgba8Unorm` or `Bgra8Unorm`. |
| Advance | `cave::frame` once per room frame with all eyes and the tracked head pose. It returns the room's visibility. |
| Draw | `Cache::draw_into(…, index, eye, visibility, times, color, depth)` for each eye of the target. |

`draw_into` takes a single-sampled colour view in the cache's format and a
Depth32Float view, both `side` × `side`. It clears colour and depth (to zero)
and leaves reverse-Z depth for the opaque surfaces, nearer surfaces greater.
In live mode it draws straight into the colour view. In exact mode it shades
into its own float target and encodes into the colour view. It returns the
submission. A consumer on another API, such as a Vulkan compositor sharing
the images, must wait for that submission before sampling them. The host
must also not hand the views back to `draw_into` until the last consumer has
finished with them, including when the consumer replays a frame. The example
renders no window and does not present.

`draw_into_host_targets` draws two frames of `tests/live.x3d` into a
Bgra8Unorm and a depth texture created by the test on a device passed through
`from_device`. Live output must equal an Rgba8Unorm cache's image with the
channels swapped, and exact output must equal the snapshot renderer. Depth
must lie in [0, 1], be zero at the uncovered corner and cover more than
10,000 texels.

### Vulkan modules

Naga 31.0.1 parses and validates all thirteen captured modules and the nine
derived from them. Cargo embeds the original background, clear, irradiance,
splat-sort, splat-project and both splat-composite modules. The other six use
the following adaptations in `OUT_DIR`. Both versions remain there for inspection.

| Modules | Native behaviour |
|---|---|
| `surface` | The host clips triangles against the near plane and uploads both unsnapped positions for interpolation and positions snapped to 1/16 pixel for coverage. Triangles use the capture entry points. Shadow coverage uses the same grid. The clip-plane test runs after shading to avoid a lavapipe fault when a discard precedes derivatives. Bilinear sampling uses the CPU’s interpolation order. |
| `surface`, `volume`, `volume-msaa` | An integer shift preserves the high part of the renderer’s split division by 255. This prevents folding to a single rounded reciprocal, which moves some texels across a half-byte boundary. |
| `volume`, `volume-msaa` | The SPIR-V writer in naga 31 cannot pass the address of a dynamically indexed local array element to `projectSample`. The call uses a local copy and stores the result back at the same index. Each volume reads the prior sample colour and evaluates source-over in the CPU framebuffer’s arithmetic order. |
| `surface` | Naga 31 declares a `sample_mask` output as a scalar, which Vulkan rejects (`VUID-SampleMask-SampleMask-04359`). The capture fragment stage reads `sample_index` instead, so it runs once per sample, and discards every sample but its instance's own after shading. |
| `retained`, `instances` | Retained draws read matrices from a slot table. `instances` reads item data and the visible slot per instance, and adds `vsLive` and `fsLive`. A `premultiply` override serves blending into byte targets. |
| `skin` | Vulkan permits fusing a multiply and an add, and Mesa fuses them. Every product passes through an integer OR with a uniform zero, and the point transform and squared length sum in the CPU skinner's order, so on lavapipe the skinned positions and normals equal `x3d_session_item_deformed_mesh` bit for bit (`skinned_poses`). |
| `surface`, `capture`, `resolve` | A float target keeps the source colour through blending. The native pass clamps lit colour at byte storage and rounds half steps up before another transparent draw and at readback. The four-sample resolve averages the four rounded bytes. |

## Vulkan validation

Naga validates WGSL, not the SPIR-V it emits for the driver. With
`X3D_VULKAN_VALIDATION=1` the host enables the Khronos validation layer
through wgpu, prints its warnings and errors on stderr, and fails a render, a
`--batch` request or the retained CAVE test that raised an error. A missing
layer also fails. Set `VK_KHRONOS_VALIDATION_CHECK_SHADERS_CACHING=false`:
the layer otherwise skips modules its on-disk cache already checked,
including ones that failed. `check.sh` sets both for every pixel model and
suite scene. Its CAVE cargo tests run without the layer, which takes about
25 minutes per bench scene on lavapipe; each fails on a validation error, so
run them with the two variables set to check their pipelines.

## Pixel comparisons

`mise run wgpu-pixels` builds both programs, selects Mesa lavapipe and runs under [Vulkan validation](#vulkan-validation). Set
`VK_DRIVER_FILES` to the lavapipe ICD manifest if it lives outside
`/usr/share/vulkan/icd.d`. The check rejects a different adapter. The default
is eight seeds of 25 cases per model, selected by `X3D_WEBGPU_SEEDS`.
The gate also compares off-axis renders with the CPU using
`examples/web/webgpu/off_axis.py`. The comparison writes JSON and scene images under `build-wgpu/pixels/`.
`X3D_WGPU_OUT` overrides that directory.

The 23 [browser gate models](webgpu.md#pixel-models) render at 64 × 64.
The report counts mismatches against each model’s predicted colours with
the spec oracle’s 1.02-step tolerance. It separately counts exact RGB
differences against `x3d_cpu_raster` at the checked pixels and across the
whole image. The [scene suite](../scene-suite.md) uses 96 × 96 images and
the first animation frame for particle scenes. A scene is identical only
when all RGB bytes match. The two-step count is a separate diagnostic.

At both 1× and 4×, each model must have zero exact CPU differences at
checked pixels. Full-image differences and equation mismatches are
diagnostics. This includes the 4× `LayoutRectangles` edge samples, where
the centre prediction can differ from the resolved colour in both images.

The task also runs eight CAVE tests, including `draw_into_host_targets`
(described [above](#drawing-into-host-targets)). `retained_cave_views` requires exact
equality with the full renderer for every eye of three generated benchmark
scenes. `shadowed_cave_views` compares all twelve eyes of `tests/shadows.x3d`
with independent snapshots in both modes. A PointLight dims, a caster moves
and a DirectionalLight starts casting. The test checks the original cache
survives and compares the front wall with an unshadowed image to verify
the SpotLight and PointLight each cast a visible shadow.
`room_targets` feeds two targets, six eyes at 1024 and six at 512,
from one room frame and compares each eye with an independent session's
snapshot render. It uses `animated50` and `tests/swap.x3d`, where one Inline
unloads a box and another loads a sphere that takes the box's ID in the same
delta. `headlight_follows_head` renders `tests/headlight.x3d` in both modes:
one white surface spans the front wall and the floor, lit only by the
headlight. With the head level and pitched down 30°, both front eyes must
show 255·cos θ and both floor eyes 255·sin θ, within two steps. After a
ROUTE turns the headlight off, all four are black. `small_edits` morphs one
face under a scoped PointLight among 27 unchanged boxes and turns a box
transparent and back. Each frame must fingerprint less than a tenth of the
mesh data and create fewer than 24 GPU objects, and the cache must report
the expected blended placements. Exact images must equal an independent
session; live images must meet the live tolerance. `skinned_poses` swings the
arm of `tests/skin.x3d`, a two-joint humanoid with creased normals and joint
and humanoid displacers, through four poses in both modes. Each pose must
neither re-read nor fingerprint the mesh nor create a GPU object, must upload
less than a tenth of the mesh, and must leave the vertex buffer's positions
and normals equal to `x3d_session_item_deformed_mesh`; the images must match
an independent session as in `small_edits`. `live_cave_views` compares live drawing with the exact full renderer
for every eye of `tests/live.x3d`, `tests/mixed.x3d` and, from inside the
grid, `animated50` and `city100`. The fixtures cover glyphs, nearest texture
sampling, overlapping transparency, lines, points and motion. Pixels that
match the most common reference colour in both images are background. For
each other pixel the test takes the smallest largest-channel difference to
the reference pixel and its eight neighbours. At most 0.2% of these pixels may
differ by more than two steps. `X3D_LIVE_OUT` names a directory that receives
both PPM images for each compared eye.

For `tests/scenes/`, `examples/wgpu_host/allowlist.json` gives the maximum
number of differing pixels for each scene path and sample count. Missing
entries allow zero. A new difference or an increase above a listed count
fails the task even if another scene improves.

### Model results

On 2026-12-12 the Release build ran on Mesa 26.3.1 lavapipe with llvmpipe
and LLVM 23.1.5. Each sample setting covered 4,600 images, 200 per model.
All 23 models matched the CPU at every one of the 192,891 checked pixels
at both settings. The complete images contain 18,841,600 pixels per setting.
Of those, 48 differed across 35 images at 1× and 59 across 45 images at 4×.
All these differences are outside the model checks.

The table gives the number of differing pixels in the complete images and
the number of affected images in parentheses. A checked pixel is one for
which the model supplies a colour.

| Model | Checked per setting | 1× pixels (images) | 4× pixels (images) | Where the difference occurs |
|---|---:|---:|---:|---|
| `LitFace` | 4,544 | 24 (16) | 25 (17) | Phong lighting rounds differently at byte boundaries. The larger changes occur at clipped face edges. |
| `ShadowedFace` | 400 | 0 (0) | 0 (0) | — |
| `ClipPlanes` | 51,200 | 0 (0) | 0 (0) | — |
| `ScopedFog` | 7,506 | 0 (0) | 0 (0) | — |
| `AuthoredFogDepth` | 7,200 | 0 (0) | 0 (0) | — |
| `CreasePixels` | 2,400 | 0 (0) | 0 (0) | — |
| `PhysicallyLitFace` | 4,375 | 5 (5) | 5 (5) | The physical lighting and sRGB calculations differ by one step at highlight boundaries. |
| `SpherePixels` | 22,737 | 0 (0) | 2 (1) | Two pixels differ at the textured sphere’s multisample edges. |
| `CylinderPixels` | 22,387 | 0 (0) | 0 (0) | — |
| `ConePixels` | 23,957 | 0 (0) | 1 (1) | A single multisample edge crosses a texel boundary. |
| `TexturedFace` | 3,801 | 19 (14) | 26 (21) | Texture filtering and lighting round differently near half steps. Coverage and texel selection change at edges. |
| `LayeredTransparency` | 6,400 | 0 (0) | 0 (0) | — |
| `MultiTextureStages` | 400 | 0 (0) | 0 (0) | — |
| `GeneratedTextureCoordinates` | 3,200 | 0 (0) | 0 (0) | — |
| `CubeMapOrientation` | 400 | 0 (0) | 0 (0) | — |
| `PngTextureFormats` | 400 | 0 (0) | 0 (0) | — |
| `ProjectedTexture` | 7,200 | 0 (0) | 0 (0) | — |
| `LayoutRectangles` | 15,984 | 0 (0) | 0 (0) | The 4× footprint crosses layout edges. Both renderers agree. |
| `VolumeOpacity` | 600 | 0 (0) | 0 (0) | — |
| `VolumeSegments` | 600 | 0 (0) | 0 (0) | — |
| `IsoContour` | 600 | 0 (0) | 0 (0) | — |
| `VolumeNormals` | 600 | 0 (0) | 0 (0) | — |
| `GaussianSplats` | 6,000 | 0 (0) | 0 (0) | — |

The equation check found zero mismatches at 1×. At 4× the
`LayoutRectangles` equation missed 65 of 15,984 checked pixels. All 65
also miss in the CPU render. For example, seed 0, case 0 predicts
(63.75, 63.75, 63.75) at (28, 37). Both renderers resolve the four samples
to (112, 112, 48).

All six fixtures under `examples/web/webgpu/scenes/` and all three under
its `reverse-z/` subdirectory matched at both settings.

### Scene results

| Samples | Native identical | [Browser identical](webgpu.md#suite-gate) | Native within two steps | Browser within two steps |
|---|---:|---:|---:|---:|
| 1× | 520/523 | 492/523 | 521/523 | 503/523 |
| 4× | 516/523 | 491/523 | 518/523 | 501/523 |

The following table includes every scene with a difference in either
setting. Parentheses give the largest absolute channel difference in
8-bit steps. Only the two NURBS scenes have differences greater than two
steps on at least 1% of pixels.

| Scene under `tests/scenes/` | 1× pixels (max) | 4× pixels (max) | Source of differences |
|---|---:|---:|---|
| `Geospatial/geo-elevation-grid.x3d` | 0 | 2 (57) | Two pixels pick up a covered sample from the nearly edge-on grid. |
| `Layering/viewport.x3d` | 0 | 1 (45) | One sample at the edge of the sphere in the right viewport. |
| `NURBS/contour-2d.x3d` | 764 (155) | 1,497 (155) | Coplanar surfaces compete for the same depth. |
| `NURBS/nurbs-trimmed-surface.x3d` | 274 (133) | 846 (133) | Overlapping coplanar trimmed and untrimmed surfaces change depth order. |
| `PointingDeviceSensor/trackball-inside-the-transform-it-rotates.x3d` | 0 | 1 (34) | One sample at the sphere silhouette. |
| `Rendering/color-rgba.x3d` | 0 | 9 (1) | Interpolated vertex alpha and source-over rounding shift one channel by one step. |
| `VolumeRendering/tone-mapped-volume-style.x3d` | 52 (1) | 52 (1) | The tone-mapped gradient rounds red and green to 127 or 128 at half intensity. |

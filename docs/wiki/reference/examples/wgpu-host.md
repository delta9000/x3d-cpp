---
title: Native wgpu host
summary: Build the headless Rust renderer and compare its Vulkan output with the pixel models and CPU rasterizer.
tags: [reference, examples, rendering, webgpu, c-api]
updated: 2026-12-25
related:
  - index.md
  - webgpu.md
  - cpu-raster.md
  - ../c-api/index.md
  - ../subsystems/rust-crate.md
  - ../../explanation/decisions/0117-native-wgpu-host.md
---

# Native wgpu host

`examples/wgpu_host/` renders a local X3D scene into a binary RGB PPM with
wgpu on Vulkan. It runs worlds with the [`x3d` crate](../subsystems/rust-crate.md) and uses the shaders of the
[browser renderer](webgpu.md). The SDK has no wgpu dependency.

## Build and render

The Linux build needs CMake, Ninja, a C++20 compiler, Rust 1.90 or later with
Cargo and libclang for bindgen. The shaders are committed as WGSL
([generated files](#generated-files)). Rendering needs the Vulkan loader
and a driver that supports blending into RGBA32Float attachments and, for
four samples, multisampling that format. The pixel gate also needs the
Khronos validation layer (`vulkan-validation-layers` on Fedora,
`vulkan-validationlayers` on Debian). Run from the repository root.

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
| `--window SCENE SECONDS` | [Time a window](#window-timing), 1920 × 1080 unless `-w` and `-H` say otherwise. |
| `--cave SCENE FRAMES [--live]` | Render [CAVE frames](#cave-frames) and print per-frame CPU times as CSV. `--live` selects live drawing. |

## Render path

The host sets the surface dimensions, ticks at time zero and takes a full
snapshot. With `--camera` it registers the combined matrix, eye, up vector
and pixel size before ticking and takes the snapshot for view zero.
It uses the built-in 8×8 glyphs, disables interactive navigation
and fits an unbound camera for scenes without a LayerSet. Each layer draws
its background (black without a bound node, §7.2.2), opaque geometry and
back-to-front transparency. The boxes of `bboxDisplay` follow the opaque
geometry as [white lines](cpu-raster.md#what-it-covers). Volumes read
the resulting depth. Splats share a distance order across placements.
Compute passes project them and [list the splats of each tile](webgpu.md#gaussian-splats).
The device keeps the attributes of each set of splats while the session holds
them: a moved placement rewrites its own, and a new eye only sorts again.
A host sets `Session::splat_lod` to draw merged splats instead
([level of detail](../subsystems/extract-splats.md#level-of-detail)). The device
then keeps the hierarchy of each set of splats and one cut per eye and layer,
which compute passes take again when the eye or a placement moves. The runtime
takes the cut if the hierarchy exceeds the device's limits. A fullscreen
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
`movies_play_in_place` compares updated frames with fresh ones over a jump and a loop.

### Author shader programs

A shape with a usable ComposedShader or ProgramShader is drawn by it, under the
rules of the [WebGPU renderer](webgpu.md#author-shader-programs). The session's
shader callbacks run naga on the
[translated GLSL](../subsystems/shaders.md#translation-for-webgpu-wgpu-and-vulkan) during the
tick, on a thread with a stack of its own, and the pipelines take naga's modules without a WGSL step. The host
installs the callbacks with its glyphs. Room frames draw these shapes
for each eye after the kept surfaces, as they do particles.

Scene files resolve through a synchronous callback. The host confines
file reads to the scene directory and accepts data URLs. It decodes PNG,
JPEG, GIF, BMP and WebP images and reads the top mip of DDS cube maps.
The NRRD, DDS, DICOM and `.vol` files of an ImageTexture3D go through
[`x3d_voxels_decode`](../c-api/render-feed.md#volume-files).
Material and EnvironmentLight cubes use their respective C ABI stage
accessors for composed faces. EnvironmentLight preserves each face’s size
and specular magnification filter. Diffuse projection requires all six faces.
A missing specular face samples white.

After `Session::decode_in_background` the image files of materials are decoded on up to
eight threads, for a session that draws on one device. A shape is drawn without its image,
or with the one before, until its own is ready. Each update then spends up to 8 ms putting
images in. `Session::decoding` counts those that are missing. Files under 16 KiB, refreshed
images, DDS cube maps, composed textures and the images of backgrounds, lights, volumes and
author shaders are still decoded where they are read.

Each device decodes and uploads a material image once. Materials that name
the same file URLs with the same mip, volume and cube use share the texture,
as do equal inline pixels. A file is read again only after the node's
[`refresh_generation`](../c-api/render-feed.md) changes (§9.3.2) or after
every material holding it is gone, which frees the texture. Entries belong to
one session. Backgrounds, projectors, EnvironmentLights and volume items
decode their own images.

Meshes with equal packed vertices and indices share one vertex buffer, one
index buffer and one CPU copy per device, freed with the last mesh that uses
them. wgpu does work in every pass for every live buffer, so a buffer pair per
placement would add CPU time to each eye. Skinned and particle meshes keep
buffers of their own.

For a layer with a shadow-enabled projector and a receiver, frame binding 9
holds the [tree of caster triangles](webgpu.md#projectors-and-cube-maps) in
eye space, scaled by the inverse layer diagonal. Blended shapes and casters
outside the projector’s scope contribute before particle expansion, clipping
and material tests.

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
[generated benchmarks](../benchmarks.md#12-view-cave-frame),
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
   even when the delta reports no lighting change. Reread the boxes of
   `bboxDisplay` too, which no delta lists.
4. Query visibility once per viewport size for all eyes. Eye `e` reads bit
   `e % 16` of the masks of the `e / 16`-th group of 16 views, so every
   target uses room-wide eye indices. Query a separate set of caster masks
   for each shadowed PointLight and SpotLight.

Drawing kept surfaces then makes no session calls (see
[mixed drawing](#mixed-drawing) for the rest). Each target groups a range of
room eyes at one size. Targets can differ in size. `cave::frame` points the
headlight along the tracked head's forward vector, transformed into each
eye's view space. This keeps the light level when looking at the floor
with the head upright.

`src/cave/cache.rs` keeps the first layer's surfaces across frames. Placements have
slots in a shared matrix table and transform updates scatter into it with one
compute dispatch. The cache groups opaque meshes by pipeline, material,
viewport and clip. For each batch of up to 16 eyes it walks the instance
runs once, appends each placement's slot to the eyes in its mask and uploads
the packed lists together. Each eye issues one draw per visible mesh in a
group. Items draw in `x3d_session_item_order`, and a group at the place of its
first member. A later member that is coplanar with a surface of another group
can therefore show where the full renderer hides it.

### Mixed drawing

What the cache cannot keep, the full renderer draws in the same eye, over the
kept surfaces and against their depth, in the order it would use alone:

| Content | Drawn | Cost per eye |
|---|---|---|
| Particle systems | Merged with the first layer's surfaces, opaque ones after the kept opaque groups and blended ones at their distance | Mesh read, item and texture bindings |
| Surfaces sampling a RenderedTexture or GeneratedCubeMapTexture | As above | Item and texture bindings |
| Volumes, Gaussian splats | After the surfaces | Snapshot renderer |
| Later layers of a LayerSet | After the first layer, each with its own depth clear and background | Snapshot renderer |
| RenderedTexture and generated cube passes | Before the first eye of a target after the runtime asks for the image. A request holds until the target is drawn, so an image wanted once (`update` NONE or NEXT_FRAME_ONLY) also appears when the host does not draw that tick | Snapshot renderer |

Particles and capture consumers cast the same shadows as in the full
renderer; with any present, a shadowed target redraws its maps for each eye.
Live drawing of volumes, splats or later layers keeps its surfaces in a byte
target, copies them to a float one for these passes and encodes the result,
so it needs the float targets of exact mode. Live blended particles and
capture consumers premultiply in the shader like kept surfaces.

Kept surfaces also follow three things that change under them:

| Case | What the target redoes | How often |
|---|---|---|
| A TextureProjector or TextureProjectorParallel with `shadows` | Transforms the first layer's `castShadow` triangles on the CPU and uploads them with their boxes | Per eye |
| An EnvironmentLight sampling a generated cube map | Projects the new images to irradiance and copies them into the specular atlas. The cube passes themselves see the light of the previous frame, as in the full renderer | When cube maps are drawn |
| A first layer that is not the active one | Queries visibility for that layer's own camera, which every eye shares. The host cameras go to the active layer, which the full renderer draws | Once per room frame |

The full renderer draws the whole scene when the first layer has an empty
viewport, when the item table outgrows one storage buffer binding, or when the
device lacks `Gpu::FEATURES` and the scene has more than one layer, a volume or
splats.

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

A mesh larger than the device's storage binding or buffer limit is drawn in several parts,
each with whole triangles, segments or points. An author shader program draws it from one
pair of buffers, and the shape's own material does if they do not fit. A shape or volume
that still cannot be read is left out, and `Session::take_problems` says why.

Small edits stay incremental. Each mesh upload carries a fingerprint of its
packed vertices and indices, taken once when it is read. The cache groups
instance runs by fingerprint and compares the full data only on a hit, so a
changing Text label or morphing face rehashes only its own mesh. A
skin pose update reruns the placement's skin compute pass into its own vertex
buffer and uploads only the pose; the placement, its bindings and the cache
stay as they are. A skinned mesh is never shared with an instance run. A
geometry update keeps the placement's packed light offset while its
scoped light list, layer and render target are unchanged. New placements
may share an identical packed range with an existing placement. Removals
leave unused entries in place. Geometry edits with projectors or
EnvironmentLight require fresh per-placement bindings.

For a `lights_changed` delta, `cave::apply_delta` calls `Lights::refresh`.
It updates light descriptors and checks each placement's scoped indices.
A ROUTE to `PointLight.intensity` keeps the cache. Changes to light count
or membership repack the lights and rebuild the caches. A background edit
refreshes each layer environment and rebuilds bindings. A fog edit rereads
the global and LocalFog values and rewrites the fog words of each placement
in place, keeping every binding. Instanced placements share one item buffer,
so their fog change is one write. These changes reuse the imported geometry.
No delta flag covers projectors, EnvironmentLights or the Background and Fog of
a layer that is not active, so `cave::apply_delta` checks them on every delta.
It asks `x3d_session_projected_light_revisions` for the first two: new values,
such as a moving projector or a dimming EnvironmentLight, keep the cache, while
another image, scope or number of lights rebuilds it. It compares the
Background and Fog, and a new Background rebuilds the bindings.
The [embedding contract](#drawing-into-host-targets) describes when
`cave::frame` takes a replacement snapshot.

Live drawing keeps the capture entry points for triangles with
EnvironmentLight, image cube textures, back materials or hatching. Points use
the same entry points in both modes. Instanced live draws select a
placement per instance and pass its slot to the fragment stage as a flat
varying. Transparent live draws premultiply in the shader and blend with
`one, one-minus-src-alpha`. Without this, the byte target would clamp a lit
colour above one before blending, unlike the float target. Pipeline keys
contain the kind, the specialization, the sample count and the colour format.

### Drawing a window

`world_view::WorldView` draws a running world through the cameras the world
gives each layer, in each viewport's own shape. The host cameras of a room
replace the active layer's camera and stretch over its viewports.

```rust
let session = feed::Session::attach(world, assets);
let mut view = WorldView::new(session, Mode::Smooth);
// Each frame:
view.session().world.borrow_mut().tick(seconds)?;
view.draw(&gpu, &color, &mut Times::default())?;
```

| Part | Contract |
|---|---|
| `world` | An `x3d::Session` that the host started, with the surface size of `color`. Pass `feed::use_builtins` to `Document::start_with` for Text and author shader programs. |
| `assets` | A `feed::Assets`, which reads the image and movie files the world names, movies on other threads. An answer of `Asset::Pending` draws without the image and sets `Session::awaits_images`; the next url of the list is asked for only after `Asset::Failed`. `Asset::Old` holds the bytes from before an `autoRefresh`, to show meanwhile. Call `WorldView::reload_images` when the image has arrived: the next draw reads the materials that wait for one again, and takes a new snapshot only if something else waits. |
| `color` | A single-sampled `Rgba8Unorm` or `Bgra8Unorm` view of a whole texture. Its size can change between frames. |
| Mode | `Live`, or `Smooth` for four samples per pixel. |
| `set_headlight` | Draws every layer with this `feed::Headlight` instead of its NavigationInfo's. A RenderedTexture keeps its own. |
| `set_polygons` | Draws the triangles of surfaces filled, as lines, or as `Polygons::Points(side)`, a square of `side` pixels at each corner (`vsCorner`). Lines need a device with `Gpu::OUTLINES`. Lines and points show both sides of a surface. An author's program draws one pixel for a corner. |
| `options::offered` | The [browser options](../desktop-browser.md#browser-options) a `WorldView` follows, for `x3d::SessionOptions::browser_options`: `Antialiased`, `QualityWhenMoving` and `TextureQuality`, and `Shading` on a device with `POLYGON_MODE_LINE`. Each draw takes up what a Script set. `Antialiased` only changes a view made with `Mode::Smooth`. `set_polygons` comes before `Shading`. |
| `drawing`, `moving` | The options at the last draw, and whether it was at a smaller size because the camera moved. Draw again until the camera has rested for 200 ms. |
| `scene` | The items, layers and lights of the last draw. |
| `update`, `still`, `draw_updated` | The two halves of `draw`. After `update` has taken in the tick, `still` says whether a new picture of the same size would be the last one again, so a host can leave out `draw_updated`. It is false for a world with movies, splats, author shader programs or rendered textures. |

The runtime reports a change once, in the delta of its tick. A host that ticks
twice between two draws makes the next one read the whole scene again.

`--window` offers these options. Stills, batches and room views do not, and
Scripts there read `false` from `setBrowserOption`, because their pictures are
compared pixel by pixel with the CPU rasterizer. `browser_options` checks the
picture of each option.

`Session::own_cameras` gives a `Cache` the same cameras without a `WorldView`.
`window_views` compares both modes with the snapshot renderer over a resize, and
measures that a ball in a narrow viewport is round. `corner_views` does the
same comparison for corners.

### With egui

`x3d-wgpu` uses wgpu 31. A device can only be shared between crates with the
same wgpu major, and eframe 0.38, the latest release on 2026-12-25, uses
wgpu 30. The [desktop browser](../desktop-browser.md) builds egui with a small patch that
moves it to wgpu 31. An application can use the same copies:

1. Run `apps/browser/egui/fetch.sh` in the x3d-cpp checkout. It needs `curl`
   and `patch`, and writes `apps/browser/egui/crates/`.
2. Point Cargo at them in the application's own `Cargo.toml`. Cargo ignores
   `[patch]` in a dependency.

```toml
[dependencies]
eframe = { version = "0.38.1", default-features = false, features = ["default_fonts", "wayland", "wgpu", "x11"] }
wgpu = "31"
x3d-wgpu = { path = "x3d-cpp/examples/wgpu_host" }

[patch.crates-io]
eframe = { path = "x3d-cpp/apps/browser/egui/crates/eframe-0.38.1" }
egui-wgpu = { path = "x3d-cpp/apps/browser/egui/crates/egui-wgpu-0.38.1" }
```

eframe 0.38 needs Rust 1.95 or later. An application that keeps the released
eframe can give the renderer a device of its own (`Gpu::new`), read the
picture back and upload it as an egui texture, at the cost of a copy
through main memory per frame.

### Drawing into host targets

Use `x3d-wgpu` as a Cargo path dependency on `examples/wgpu_host` in a
checkout with the C header and browser sources. The Rust crate is
`x3d_wgpu`. A single-device host can use `feed::Session::load`,
`cave::set_views` and `Session::tick(g, time, false)` for the first scene,
then `cave::frame` for each subsequent frame. For host-controlled time or
multiple devices, use the same operations separately.

| Step | API and ownership |
|---|---|
| Create devices | One `gpu::Gpu::from_device(device, queue)` per device. Request `Gpu::FEATURES` for exact mode and full rendering. Live retained drawing alone needs no optional features. With `Gpu::with_shaders`, all `Gpu`s on one device share a `gpu::Shaders`, from any thread. |
| Start one session | `Session::load` returns an `Rc<Session>`. For separate parsing and session creation use `feed::Document` as described below. Set `session.fit.set(false)` to skip automatic camera fitting. `Session::world` is its `x3d::Session`. |
| Register cameras and tick | Build each `cave::Eye::new(view, projection, [width, height])` from world-to-eye and reverse-Z matrices with depth in [0, 1]. Call `cave::set_views(&session, &eyes)` with all room eyes (up to 16), then `ffi::x3d_session_tick` once. |
| Import the first frame | Take one `x3d_session_snapshot`. Wrap the result in `feed::Owned(ptr, x3d_delta_free)`. Call `session.snapshot(g, &full)` on each device with that same full extraction. Each `Scene` holds the shared session and device-local resources. |
| Group eyes | Keep a `material::Captures` per scene and one `cave::Target { size, format, eyes, cache }` per range of room eyes of the same size. Use `Cache::new(g, &scene, &images, mode, size, format)`. |
| Advance | After each new tick take one `x3d_session_delta` and wrap it as above. Call `cave::apply_delta(g, &mut scene, &mut targets, &images, &delta, mode)` once per device, before the next tick. |
| Query visibility | Call `cave::Visibility::query(&scene, &eyes, targets)` once with any current replica and an iterator over references to **all** devices' targets. Share this frame's result across the room. It includes positional shadow casters. |
| Draw retained eyes | For `Some(cache)`, call `cache.draw_into(g, &scene, index, &eyes[index], &visibility, &mut times, color, depth)`. Use the room index, starting at zero. With [mixed drawing](#mixed-drawing) (`cache.needs_scene()`) this may query the session. |
| Draw other eyes | For `None`, call `scene.draw_into(g, &eyes[index], &mut images, &mut times, color, depth)`. This runs the full renderer with the host camera on the active layer. |

`Apply::Applied` and `Apply::BackgroundRefreshed` are ready to draw. On
`Apply::SnapshotRequired` (truncation, or a change to the layer count,
order, active layer or viewports), take one full snapshot at the
current time and replace all scenes and targets **without another tick**:
`cave::replace(g, &mut scene, &mut targets, &images, &full, mode)`, once per
device, also keeps the images drawn earlier for RenderedTextures and generated
cube maps. A new `Cache` alone would lose those that the runtime wants once.
On an error discard all replicas together. A missing cache alone needs no
new snapshot. Continue to apply deltas even while drawing in full.

The session, snapshots, deltas, visibility queries and full draws stay on
the feed thread. For scoped recording on separate devices, pass
`cave::Retained::from(&scene)` to `Cache::draw_into` in place of `&scene`.
This borrows only the items, layer and lights, so it cannot draw a cache that
`needs_scene()`: draw those on the feed thread. Join all workers before
advancing again. A fresh visibility query each frame also tells the cache
when to redraw shared shadow maps.

Both draw calls require full-size `RENDER_ATTACHMENT` views of single-sampled
`Rgba8Unorm` or `Bgra8Unorm` colour and `Depth32Float` depth. Depth has
`Mode::samples` samples, and the full renderer draws with as many as its depth has. For volumes
and splats also enable `TEXTURE_BINDING` on depth. They clear colour and
depth and leave opaque reverse-Z depth, zero at uncovered pixels. Live mode
draws directly into colour, and smooth mode resolves into it. Exact and full rendering encode from float.
Wait for the returned submission before sampling the images on another API.
Only reuse them after every consumer, including any frame replay, finishes.

#### Host options

- `Document::parse(path, LoadOptions { .. })` checks the document
  and local resources against a canonical content root. The default root
  and the base for relative paths are the document directory. Local files
  must be regular files of at most 256 MiB. `strict_urls` rejects empty
  paths, a leading `//` and any `:`, `?`, `%` or backslash in the path
  before the fragment. Data URLs remain supported. The resolver refuses
  `X3D_RESOURCE_KIND_SCRIPT` unless `allow_script_resources` is set.
- `LoadOptions::extensions` loads the SDK's extension nodes; the library
  must have `X3D_FEATURE_EXTENSIONS`. Submit [room and device
  input](../c-api/sessions.md#room-and-device-input) through `Session::raw`.
- `LoadOptions::adapt` rewrites document bytes before they are parsed, for
  [private geometry syntax](../c-api/render-feed.md#host-document-adaptation).
  It receives the scene file, then each Inline and EXTERNPROTO file with its
  URL, during the load and later ticks. An error from it fails that document.
- Borrow `doc.as_ptr()` for `x3d_session_check_anchor_world`, then drop the
  document or consume it with `doc.start(x3d::SessionOptions { .. })`.
  `unsafe doc.start_with(options, |raw| ..)` also changes the C options, for
  an Anchor callback or a glyph handler. Its state must stay alive through
  the last session reference. Script execution and external Script resources
  are independent. `Session::load` permits external scripts and enables
  scripts when an engine is available. A custom glyph handler needs a
  matching `Gpu::glyphs` atlas, RGBA or one channel, on each device before importing materials.
- Set `Layer::lighting` to `feed::Headlight::Scene` (default), `Off`, `On`
  or `Ambient(intensity)`. For host eyes set `scene.lights.head` to a
  world-space forward vector, for example `Some(layer.forward())` each
  frame. `None` uses camera-local −Z. Overrides leave authored fields,
  RenderedTexture cameras and generated cube cameras alone.
- With device feature `PIPELINE_CACHE`, install a device-local
  `Gpu::pipeline_cache` before creating pipelines. The host can warm
  selected variants with `Gpu::pipeline_for` and manages cache data.
- Each shader module and pipeline is made when it is first needed.
  `Gpu::warm_up` makes the ones that most worlds need in a window. Call it on
  another thread, with a `Gpu` that shares its `gpu::Shaders`.

`draw_into_host_targets` draws two frames of `tests/live.x3d` into a
Bgra8Unorm and a depth texture created by the test on a device passed through
`from_device`. Live output must equal an Rgba8Unorm cache's image with the
channels swapped, and exact output must equal the snapshot renderer. Depth
must lie in [0, 1], be zero at the uncovered corner and cover more than
10,000 texels.

### Vulkan modules

The build compiles the `vulkan` modules of `modules.json` to WGSL in `OUT_DIR`,
validates each with naga 31.0.1 and embeds it. They are the browser's modules
with [options](webgpu.md#shader-options), and three more: `retained` and
`instances`, which are `surface` for retained draws, and `scatter`, which
updates their transform table. `surface-instanced` is browser only.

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

## Window timing

`mise run wgpu-window` times the [window view](#drawing-a-window) on the
machine's GPU, with four samples per pixel at 1920 × 1080. It builds the host,
writes [`city100`, `b10`, `shadows`, `lines` and `splats`](../benchmarks.md#generated-scenes)
and draws ten seconds of each. The view turns from side to side. Each line gives
the load time, then the median, the 99th percentile and the longest frame after
the first second, and the longest frame within it. A frame runs from its tick
until the GPU has finished, so 60 frames per second needs 16.7 ms. The device in
use is printed first. `mise run wgpu-window SCENE...` times other scene files.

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

The 37 [browser gate models](webgpu.md#pixel-models) render at 64 × 64.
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

The task also runs `window_views` and nineteen CAVE tests, including `draw_into_host_targets`
(described [above](#drawing-into-host-targets)). `host_driven_frame` feeds
two devices from one session and compares 192 × 112 off-axis eyes with
independent snapshots of `tests/host.x3d`. It checks SpotLight caster masks,
a sky edit, a fog edit that must keep the cache and a volume, which one
device draws over its kept surfaces and the other with the full renderer.
`mixed_cave_views` draws `tests/overlay.x3d`, with particles, a volume,
splats, a RenderedTexture, a generated cube map, two layers and a shadowed
SpotLight, and compares retained eyes with the full renderer: equal bytes in
exact mode, the live bound in live mode.
`line_views` compares thin, wide, patterned and coloured lines of `tests/lines.x3d`, and the long
patterned line that turns in `tests/turning-line.x3d`, the way
`window_views` does. `oversized_meshes` draws triangles, points and lines on a device that
binds 256 KB at a time, with a pattern along the lines, and requires the image of a device without that limit.
`undrawable_shapes` checks that a shape the device cannot hold leaves the others drawn.
`dependent_cave_views` draws `tests/projectors.x3d` (two shadowed projectors),
`tests/environment.x3d` (generated cube maps lighting the scene) and
`tests/backdrop.x3d` (an orthographic first layer behind the active one). It
compares four eyes over three frames with independent snapshots in both modes,
checks that motion keeps the cache and that a new background rebuilds it
without losing the cube images, and checks that the shadows and the light
change the picture.
`unflagged_edits` edits a projector, an EnvironmentLight and an inactive layer's
Background and Fog in `tests/unflagged.x3d`, compares each frame with an
independent snapshot and checks which edits keep the cache.
`draw_order_after_edits` shows a coplanar and a blended surface late in
`tests/order.x3d`, ahead of the ones they overlap in the scene, and compares
each frame with an independent snapshot.
`undrawn_frames` applies 40 deltas between two draws.
`background_images` checks that a view that decodes in the background ends with the picture
of one that does not.
`displayed_boxes` turns bounding boxes on and off, moves them and compares each
frame with an independent snapshot.
`shared_images` checks that three shapes with one image hold one texture
through material edits and that dropping the scene frees it.
`shared_meshes` checks the same for the buffers of three equal boxes.
`retained_cave_views` requires exact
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
and LLVM 23.1.5. Each sample setting covered 4,600 images, 200 per model, of
the 23 models in the gate then. All of them matched the CPU at every one of the 192,891 checked pixels
at both settings. The complete images contain 18,841,600 pixels per setting.
Of those, 48 differed across 35 images at 1× and 59 across 45 images at 4×.
All these differences are outside the model checks. `ProjectedIntensity` was
measured on 2026-12-23 with Mesa 25.2.8 and is not in these totals, nor are
the seven volume models after it.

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
| `ProjectedIntensity` | 400 | 0 (0) | 0 (0) | — |
| `EdgeAndSilhouette` | 400 | 0 (0) | 0 (0) | — |
| `BlendedVolumes` | 400 | 0 (0) | 0 (0) | — |
| `WeightTables` | 400 | 0 (0) | 0 (0) | — |
| `BoundaryOpacity` | 400 | 0 (0) | 0 (0) | — |
| `ComposedStyles` | 400 | 0 (0) | 0 (0) | — |
| `IsoContours` | 400 | 0 (0) | 0 (0) | — |
| `ShadedVoxel` | 400 | 0 (0) | 0 (0) | — |
| `GaussianSplats` | 6,000 | 0 (0) | 0 (0) | — |

`BackgroundPanorama` runs in the browser gate only: the native check wants the
CPU's byte at every checked pixel, and a gradient that ends near a half step
rounds either way. In 200 images it had no mismatch with the model and 53 such
pixels of 5,037.

`LayoutViewports` runs at 1× only. At 4× lavapipe (Mesa 25.2.8) fills samples of the
pixel column or row before a scissor rectangle, so an edge half a pixel outside
the clip shows. SwiftShader and the CPU leave that pixel alone.
`LayerViewports` (29,640 checked pixels) and `SplatHarmonics` (600) match the CPU
in every pixel at both settings.

The equation check found zero mismatches at 1×. At 4× the
`LayoutRectangles` equation missed 65 of 15,984 checked pixels. All 65
also miss in the CPU render. For example, seed 0, case 0 predicts
(63.75, 63.75, 63.75) at (28, 37). Both renderers resolve the four samples
to (112, 112, 48).

All fixtures under `examples/web/webgpu/scenes/` and
its `reverse-z/` subdirectory must match at both settings. Mesa crashes on
`textured-text.x3d` if the glyph test runs before the texture derivatives.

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

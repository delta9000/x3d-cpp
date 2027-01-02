---
title: Embed the wgpu renderer
summary: Draw X3D worlds in a Rust program's own window, egui interface, render targets or CAVE with the x3d-wgpu library.
tags: [reference, examples, rendering, wgpu, cave, rust]
updated: 2026-12-29
related:
  - wgpu-host.md
  - wgpu-host-checks.md
  - ../subsystems/rust-crate.md
  - ../c-api/views.md
---

# Embed the wgpu renderer

`x3d-wgpu` is a library as well as a [command](wgpu-host.md). Use it as a Cargo path
dependency on `examples/wgpu_host` in a checkout; the crate's name in Rust is `x3d_wgpu`.

| You have | Use |
|---|---|
| A window, and a world that brings its own cameras | [`WorldView`](#a-window) |
| An egui or eframe program | [`WorldView` with a patched eframe](#with-egui) |
| Your own cameras, targets or devices, such as the walls of a CAVE | [`cave::Cache`](#host-cameras-and-targets) |

Drawing needs the driver features listed under
[Build and render](wgpu-host.md#build-and-render).

## Drawing modes

| Mode | Triangles | Target | Blending |
|---|---|---|---|
| `Exact`, the default of `--cave` | `vsCapture` and `fsCapture`, with the snapshot renderer's clipping and 1/16-pixel coverage | RGBA32Float, encoded to RGBA8 after the layer | Source-over in float, rounded to bytes before each later transparent draw |
| `Live` (`--live`) | `vs` and `fs` from vertex and index buffers, hardware clipping and coverage | RGBA8Unorm | Source-over into bytes, sorted back to front without intermediate passes |
| `Smooth` | As `Live`, with four samples per pixel | RGBA8Unorm, resolved | As `Live` |

`Live` and `Smooth` are for frames on a screen. `Exact` equals the still pictures, which are
compared with the CPU rasterizer.

- Triangles with an EnvironmentLight, image cube textures, back materials or hatching use the
  capture entry points in live modes too. Points use the same entry points in every mode.
- Instanced live draws select a placement per instance and pass its slot to the fragment
  stage as a flat varying.
- Blended live draws premultiply in the shader and blend with `one, one-minus-src-alpha`.
  Otherwise the byte target would clamp a lit colour above one before blending, which the
  float target does not.
- Pipeline keys hold the kind, the specialization, the sample count and the colour format.

## A window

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

`--window` offers the browser options. Stills, batches and room views do not, and
Scripts there read `false` from `setBrowserOption`, because their pictures are
compared pixel by pixel with the CPU rasterizer.

`Session::own_cameras` gives a `Cache` the same cameras without a `WorldView`.

## With egui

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

## Host cameras and targets

A host with one device can use `feed::Session::load`, `cave::set_views` and
`Session::tick(g, time, false)` for the first scene, then `cave::frame` for each frame after
it. To control time or draw on several devices, call the same operations one by one:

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

`cave::apply_delta` answers what to do next:

| Answer | Do |
|---|---|
| `Apply::Applied`, `Apply::BackgroundRefreshed` | Draw |
| `Apply::SnapshotRequired`: a cut delta, or a change to the layer count, order, active layer or viewports | Take one full snapshot at the current time, **without another tick**, and replace all scenes and targets: `cave::replace(g, &mut scene, &mut targets, &images, &full, mode)`, once per device |
| An error | Discard all replicas together |

`cave::replace` keeps the images drawn earlier for RenderedTextures and generated cube maps.
A new `Cache` alone would lose those that the runtime wants once. A missing cache alone needs
no new snapshot. Keep applying deltas while you draw in full.

### Threads

The session, snapshots, deltas, visibility queries and full draws stay on the feed thread.
To record on separate devices from scoped threads, pass `cave::Retained::from(&scene)` to
`Cache::draw_into` in place of `&scene`. It borrows only the items, layer and lights, so it
cannot draw a cache that `needs_scene()`: draw those on the feed thread. Join all workers
before you advance again.

### Targets

| | Needed |
|---|---|
| Colour | A full-size `RENDER_ATTACHMENT` view of a single-sampled `Rgba8Unorm` or `Bgra8Unorm` texture |
| Depth | A `Depth32Float` view with `Mode::samples` samples. The full renderer draws with as many samples as its depth has. For volumes and splats, also `TEXTURE_BINDING` |

Both draw calls clear colour and depth, and leave opaque reverse-Z depth with zero at
uncovered pixels. Live mode draws straight into the colour and smooth mode resolves into it;
exact and full rendering encode from float. Wait for the returned submission before another
API samples the images, and reuse them only after every consumer has finished, including a
replayed frame.

### Host options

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

## CAVE frames

`--cave` shows the calls above at work. It draws two eyes for each wall of a 2 m cube at
1024 × 1024, so 12 views a frame. The room starts at the bound viewpoint, or, for the
[generated benchmarks](../benchmarks.md#12-view-cave-frame), tilted near the middle of the
grid. A tracked head sways and turns, with its eyes 64 mm apart along its x axis.

| Output | Holds |
|---|---|
| CSV on stdout, a line per frame | Milliseconds of host-thread CPU for the feed, visibility, group preparation, encoding, submission and total, then counts of prepared and drawn items, created objects, buffer writes, pipelines, bindings and draw calls |
| stderr | Visible items for each eye in the first frame, and at the end p50 and p99 for each eye in the same order |

The first two frames warm up. The first eye drawn includes selecting and uploading the
instances of its batch.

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

### Kept surfaces

`src/cave/cache.rs` keeps the first layer's surfaces from frame to frame.

- Placements have slots in one matrix table, and moved ones are scattered into it with one
  compute dispatch.
- Opaque meshes are grouped by pipeline, material, viewport and clip. For each batch of up to
  16 eyes the cache walks the instance runs once, appends each placement's slot to the eyes
  in its mask and uploads the packed lists together.
- Each eye issues one draw for each visible mesh in a group. Items draw in
  `x3d_session_item_order`, and a group at the place of its first member. A later member that
  is coplanar with a surface of another group can therefore show where the full renderer
  hides it.
- Shadow maps stay until the scene changes. A camera alone redraws only those of a room wall's
  DirectionalLight, which fits the eye's clip planes.
- A mesh larger than the device's storage binding or buffer limit is drawn in several parts,
  each with whole triangles, segments or points. An author shader program draws it from one
  pair of buffers, and the shape's own material does if they do not fit. A shape or volume
  that still cannot be read is left out, and `Session::take_problems` says why.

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

### What an edit costs

| Change | What the cache does |
|---|---|
| Geometry of one placement | Fingerprints only that mesh. Instance runs are grouped by fingerprint, and the full data is compared only on a hit. The placement keeps its light offset while its lights, layer and target are the same. With projectors or an EnvironmentLight it needs new bindings of its own |
| Skin pose | Runs the placement's skin compute pass into its own vertex buffer and uploads only the pose. A skinned mesh is never part of an instance run |
| Placement added or removed | A new one may share an equal packed range. A removed one leaves unused entries in place |
| Light values, such as a ROUTE to `PointLight.intensity` | Updates the light descriptors and keeps the cache |
| Number or scope of lights | Repacks the lights and rebuilds the caches |
| Fog and LocalFog | Rewrites the fog words of each placement in place. Instanced placements share one item buffer, so theirs is one write |
| Background | Refreshes each layer's environment and rebuilds the bindings |
| Projector or EnvironmentLight values | Keeps the cache. Another image, scope or number of them rebuilds it |

All of these reuse the imported geometry. No delta flag covers projectors, EnvironmentLights
or the Background and Fog of a layer that is not active, so `cave::apply_delta` checks those
on every delta: the first two through `x3d_session_projected_light_revisions`, the others by
comparing them.

## Related

- [Native wgpu host](wgpu-host.md)
- [Native host contract](../native-host-contract.md)
- [ADR-0113: Shadow maps in the reference renderer](../../explanation/decisions/0113-reference-shadow-maps.md)

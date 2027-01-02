---
title: Checks of the wgpu host
summary: How the native wgpu renderer is compared with the CPU rasterizer, what each test covers, the measured differences, and how to time it.
tags: [reference, examples, rendering, testing, wgpu]
updated: 2026-12-29
related:
  - wgpu-host.md
  - wgpu-host-embedding.md
  - cpu-raster.md
  - ../spec-models/pixels.md
  - ../gates.md
---

# Checks of the wgpu host

`mise run wgpu-pixels` builds the [native wgpu host](wgpu-host.md) and the
[CPU rasterizer](cpu-raster.md) and compares their pictures on Mesa lavapipe, under
[Vulkan validation](#vulkan-validation).

| Part | Passes when |
|---|---|
| Generated files | `generate.py --check` finds them [up to date](wgpu-host.md#generated-files) |
| [Renderer tests](#renderer-tests) | Kept, live and host-driven drawing match a full render |
| [Pixel models](#pixel-models) | Every checked pixel equals the CPU's |
| Off-axis cameras | `examples/web/webgpu/off_axis.py` finds the CPU's picture |
| [Scenes](#scenes) | No scene differs in more pixels than `examples/wgpu_host/allowlist.json` allows |

It needs the Khronos validation layer (`vulkan-validation-layers` on Fedora,
`vulkan-validationlayers` on Debian) and refuses another adapter than lavapipe. The JSON
reports and pictures go to `build-wgpu/pixels/`.

| Variable | Meaning |
|---|---|
| `VK_DRIVER_FILES` | The lavapipe ICD manifest, when it is not in `/usr/share/vulkan/icd.d` |
| `X3D_WEBGPU_SEEDS` | Seeds for each pixel model, 25 cases each. The default is eight |
| `X3D_WGPU_OUT` | Another folder for the reports |
| `X3D_LIVE_OUT` | A folder that gets both pictures of each eye `live_cave_views` compares |

## Renderer tests

The tests are part of the crate, in `examples/wgpu_host/src/`. Unless a row says otherwise, a
test compares each picture with an independent snapshot of the same scene: equal bytes in
exact mode, and within the [live bound](#the-live-bound) in live mode.

### Rooms and host targets

| Test | Checks |
|---|---|
| `retained_cave_views` | Every eye of three generated benchmark scenes, equal to the full renderer |
| `live_cave_views` | Live drawing of glyphs, nearest sampling, overlapping transparency, lines, points and motion, and from inside the grids `animated50` and `city100` |
| `mixed_cave_views` | Particles, a volume, splats, a RenderedTexture, a generated cube map, two layers and a shadowed SpotLight, over kept surfaces |
| `dependent_cave_views` | Two shadowed projectors, generated cube maps that light the scene, and an orthographic first layer behind the active one. Motion keeps the cache, a new background rebuilds it without losing the cube images, and shadows and light show in the picture |
| `shadowed_cave_views` | All twelve eyes while a PointLight dims, a caster moves and a DirectionalLight starts to cast. The cache survives, each light casts a visible shadow, and a frame without a change draws no map again |
| `room_targets` | Six eyes at 1024 and six at 512 from one room frame, also when one Inline unloads a box and another loads a sphere with the box's ID in the same delta |
| `headlight_follows_head` | The front wall shows 255·cos θ and the floor 255·sin θ for a level head and one pitched down 30°, within two steps, and black once a ROUTE turns the headlight off |
| `host_driven_frame` | Two devices fed from one session, off-axis: SpotLight caster masks, a sky edit, a fog edit that keeps the cache, and a volume over kept surfaces and in the full renderer |
| `draw_into_host_targets` | Two frames drawn into the host's own colour and depth textures. Depth lies in [0, 1], is zero at the uncovered corner and covers more than 10,000 texels |

### Edits

| Test | Checks |
|---|---|
| `small_edits` | A morphing face among 27 still boxes fingerprints less than a tenth of the mesh data and makes fewer than 24 GPU objects |
| `skinned_poses`, `skinned_normal_frames` | Four poses of a two-joint humanoid with displacers. No pose reads or fingerprints the mesh again or makes a GPU object, and the vertex buffer equals `x3d_session_item_deformed_mesh` |
| `unflagged_edits` | Edits of a projector, an EnvironmentLight and an inactive layer's Background and Fog, and which of them keep the cache |
| `cube_light_switched_on` | A light that was off when the scene loaded brings its cube maps with it |
| `program_edits` | A field and a texture of an author's shader program change the picture and keep the cache |
| `draw_order_after_edits` | A coplanar and a blended surface that appear late take their place in the scene's order |
| `mirrored_shapes` | Shapes that turn inside out and back, drawn in between or not |
| `displayed_boxes` | Bounding boxes turned on and off and moved |
| `undrawn_frames` | 40 deltas between two draws |
| `undrawn_captures` | Images that the runtime wants once, asked for in ticks that are not drawn |
| `shared_images`, `shared_meshes` | Three shapes with one image, or three equal boxes, hold one texture or pair of buffers through edits, and dropping the scene frees it |
| `streamed_frame_lifetime` | [Normal map frames](../c-api/render-feed.md#normal-map-frames) are read once for all placements, and a failed upload leaves nothing behind |

### Windows, lines, movies and splats

| Test | Checks |
|---|---|
| `window_views`, `corner_views` | Both window modes over a resize, for surfaces and for corners. A ball in a narrow viewport is round |
| `line_views` | Thin, wide, patterned and coloured lines, and a long patterned line that turns |
| `still_views` | When `WorldView::still` says that the next picture would be the last one again |
| `browser_options` | The picture of each browser option |
| `background_images` | Decoding in the background ends with the same picture |
| `oversized_meshes` | Triangles, points and lines on a device that binds 256 KB at a time |
| `undrawable_shapes` | A shape the device cannot hold leaves the others drawn |
| `movies_play_in_place` | Updated frames equal fresh ones over a jump and a loop |
| `moved_splats`, `splat_cuts`, `splat_lod_eyes` | Kept splat batches and cuts, for moved eyes and placements, and that the GPU keeps the nodes the runtime does |

### The live bound

Live drawing rounds edges and blending differently, so its pictures are compared with a
tolerance. Pixels with the most common reference colour in both pictures are background. For
every other pixel the test takes the smallest largest-channel difference to the reference
pixel and its eight neighbours. At most 0.2% of these pixels may differ by more than two
steps.

## Vulkan validation

Naga validates WGSL, not the SPIR-V it emits for the driver. With `X3D_VULKAN_VALIDATION=1`
the host turns on the Khronos validation layer through wgpu and prints its warnings and errors
on stderr. An error fails the render, the `--batch` request or the CAVE test that raised it,
and so does a missing layer.

Also set `VK_KHRONOS_VALIDATION_CHECK_SHADERS_CACHING=false`. The layer otherwise skips
modules that its cache on disk has already checked, including ones that failed.

`check.sh` sets both for every pixel model and suite scene. Its cargo tests run without the
layer, which takes about 25 minutes for each benchmark scene on lavapipe. Each of them fails
on a validation error, so run them with the two variables set to check their pipelines.

## Pixel models

The [browser gate models](webgpu.md#pixel-models) render at 64 × 64, with one and with four
samples. At both settings a model must have no difference from `x3d_cpu_raster` at the pixels
it checks. Two more counts are diagnostics and do not fail the task: differences in the rest of
the picture, and mismatches with the model's own prediction, at the spec oracle's tolerance of
1.02 steps.

### Results

On 2026-12-12 the Release build ran on Mesa 26.3.1 lavapipe with llvmpipe and LLVM 23.1.5, over
200 images for each of the 23 models the gate had then.

| Samples | Checked pixels | Differences there | Pixels in the whole pictures | Differences there |
|---|---:|---:|---:|---:|
| 1× | 192,891 | 0 | 18,841,600 | 48, in 35 images |
| 4× | 192,891 | 0 | 18,841,600 | 59, in 45 images |

These models had differences outside the pixels they check:

| Model | Checked per setting | 1× pixels (images) | 4× pixels (images) | Where the difference occurs |
|---|---:|---:|---:|---|
| `LitFace` | 4,544 | 24 (16) | 25 (17) | Phong lighting rounds differently at byte boundaries. The larger changes occur at clipped face edges. |
| `PhysicallyLitFace` | 4,375 | 5 (5) | 5 (5) | The physical lighting and sRGB calculations differ by one step at highlight boundaries. |
| `SpherePixels` | 22,737 | 0 (0) | 2 (1) | Two pixels differ at the textured sphere’s multisample edges. |
| `ConePixels` | 23,957 | 0 (0) | 1 (1) | A single multisample edge crosses a texel boundary. |
| `TexturedFace` | 3,801 | 19 (14) | 26 (21) | Texture filtering and lighting round differently near half steps. Coverage and texel selection change at edges. |

The other models of that run, and those added since, match in every pixel, with these
exceptions:

| Model | Case |
|---|---|
| `BackgroundPanorama` | Runs in the browser gate only. The native check wants the CPU's byte at every checked pixel, and a gradient that ends near a half step rounds either way. In 200 images it had no mismatch with the model and 53 such pixels of 5,037 |
| `LayoutViewports` | Runs at 1× only. At 4× lavapipe (Mesa 25.2.8) fills samples of the pixel column or row before a scissor rectangle, so an edge half a pixel outside the clip shows. SwiftShader and the CPU leave that pixel alone |
| `LayoutRectangles` | At 4× its prediction for the pixel centre misses 65 of 15,984 checked pixels, whose samples cross layout edges. Both renderers agree there. Seed 0, case 0 predicts (63.75, 63.75, 63.75) at (28, 37), and both resolve the samples to (112, 112, 48) |

## Scenes

The [scene suite](../scene-suite.md) renders at 96 × 96, with the first animation frame for
scenes with particles. A scene is identical only when all RGB bytes match.
`allowlist.json` gives the most pixels that may differ for a scene and sample count, and a
missing entry allows none. A new difference, or more pixels than listed, fails the task even
when another scene improves. The scenes in `examples/web/webgpu/scenes/` and its `reverse-z/`
folder must match at both settings.

| Samples | Native identical | [Browser identical](webgpu.md#suite-gate) | Native within two steps | Browser within two steps |
|---|---:|---:|---:|---:|
| 1× | 520/523 | 492/523 | 521/523 | 503/523 |
| 4× | 516/523 | 491/523 | 518/523 | 501/523 |

These scenes differ at one setting or both. In parentheses is the largest channel difference in
8-bit steps. Only the two NURBS scenes differ by more than two steps in at least 1% of their
pixels.

| Scene under `tests/scenes/` | 1× pixels (max) | 4× pixels (max) | Source of differences |
|---|---:|---:|---|
| `Geospatial/geo-elevation-grid.x3d` | 0 | 2 (57) | Two pixels pick up a covered sample from the nearly edge-on grid. |
| `Layering/viewport.x3d` | 0 | 1 (45) | One sample at the edge of the sphere in the right viewport. |
| `NURBS/contour-2d.x3d` | 764 (155) | 1,497 (155) | Coplanar surfaces compete for the same depth. |
| `NURBS/nurbs-trimmed-surface.x3d` | 274 (133) | 846 (133) | Overlapping coplanar trimmed and untrimmed surfaces change depth order. |
| `PointingDeviceSensor/trackball-inside-the-transform-it-rotates.x3d` | 0 | 1 (34) | One sample at the sphere silhouette. |
| `Rendering/color-rgba.x3d` | 0 | 9 (1) | Interpolated vertex alpha and source-over rounding shift one channel by one step. |
| `VolumeRendering/tone-mapped-volume-style.x3d` | 52 (1) | 52 (1) | The tone-mapped gradient rounds red and green to 127 or 128 at half intensity. |

## Window timing

`mise run wgpu-window` times the [window view](wgpu-host-embedding.md#a-window) on the
machine's own GPU, with four samples per pixel at 1920 × 1080. It builds the host, writes
[`city100`, `b10`, `shadows`, `lines` and `splats`](../benchmarks.md#generated-scenes) and draws
ten seconds of each while the view turns from side to side.
`mise run wgpu-window SCENE...` times other scene files.

The first line names the device. Each line after it gives the load time, the median, the 99th
percentile and the longest frame after the first second, and the longest frame within it. A
frame runs from its tick until the GPU has finished, so 60 frames per second needs 16.7 ms.

[CAVE frames](wgpu-host-embedding.md#cave-frames) are timed with `x3d-wgpu --cave`.

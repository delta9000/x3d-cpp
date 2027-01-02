---
title: WebGPU renderer
summary: "The browser renderer of the render feed on WebGPU and WebGL2: its view options, what it draws, and the gates that compare it with the CPU rasterizer."
tags: [reference, examples, rendering, webgpu, wasm]
updated: 2027-01-02
related:
  - web.md
  - cpu-raster.md
  - wgpu-host.md
  - ../spec-models/pixels.md
  - ../../explanation/decisions/0113-reference-shadow-maps.md
  - ../../explanation/decisions/0116-mip-splatting.md
  - ../../explanation/decisions/0119-reverse-z.md
  - ../../explanation/decisions/0120-linear-splat-blending.md
  - ../../explanation/decisions/0121-splat-lod.md
  - ../../explanation/decisions/0133-slang-shaders.md
  - ../../explanation/decisions/0134-scene-glsl-through-naga.md
  - ../../explanation/decisions/0135-webgl2-under-the-renderer.md
---

# WebGPU renderer

Source: `examples/web/shaders/`, `examples/web/web/webgpu/` and `examples/web/webgpu/`. A WebGPU
renderer of the [browser viewer](web.md)'s render feed with shaders for the X3D
lighting model. Every viewer page draws with it. Where the browser has no
WebGPU or gives no device, the same renderer draws on [WebGL2](#webgl2). Without
both, or when the device is lost, the page shows a "WebGPU or WebGL2 required"
message with the reason in place of the world. The shaders evaluate
the clauses as [`x3d_cpu_raster`](cpu-raster.md) does, which stays the
reference: colours are written without a transfer function and clamped at 1.
The [native wgpu host](wgpu-host.md) shares the shaders.

The renderer is not part of `mise run ci`. CI gates it against
`x3d_cpu_raster` on pull requests in the `webgpu` class, on the schedules and
on dispatch (`examples-webgpu-pixels`, [gates](../gates.md)).

## Files

| File | Role |
|---|---|
| `web/x3d-webgpu.js` | Entry point exporting `requestDevice`, `X3DWebGPUView` and `renderToPixels` |
| `web/webgpu/` | Modules for feed synchronization, pipelines, mesh and texture uploads, lighting and shadows, backgrounds, captures, splats and sorting, volumes, instanced batches (`batches.js`) and frame drawing |
| `web/webgl/` | The [WebGL2](#webgl2) device: `device.js`, the storage texture (`storage.js`) and the programs (`programs.js`). Loaded only where it draws |
| `shaders/` | The [Slang](https://shader-slang.org) source: `surface`, `volume` and `splats/` with the parts they include, small passes, and `shared/`, functions without bindings that any shader can import |
| `shaders/modules.json` | The compiled modules: source, [options](#shader-options) and entry points, for every host and per host |
| `gen_shaders.py` | Compiles the modules of one host to WGSL with `slangc`, as `webgpu/shaders.js` for the site or one `.wgsl` per module, or with `glsl`'s `wgsl2gles` to the GLSL ES of `webgl/shaders.js`. A `.slang` file in no module is an error |
| `shaders.sh` | Writes the shaders of WebGPU and WebGL2 and both GLSL compilers into a staged site |
| `glsl/` | The Rust crate behind `webgpu/glsl.wasm`: naga's GLSL reader and WGSL writer ([author shader programs](#author-shader-programs)). `build.sh OUT.wasm` builds it, and `build.sh OUT.wasm webgl` the one that writes GLSL ES, `webgl/glsl.wasm`. `src/gles.rs` and the program `wgsl2gles` turn the renderer's WGSL into GLSL ES |
| `web/x3d-webgpu-canvas.js` | `WebGPUCanvas`: an interactive canvas over `X3DWebGPUView` with 4x MSAA, at most two frames queued on the GPU, pointer, touch, wheel and key input; `startWebGPUCanvas` starts one on a new device (the option `renderer: 'webgpu'` or `'webgl2'` takes only that one) and reports a failed start or a lost device as a "WebGPU or WebGL2 required." message; `renderer` names the one in use; `dispose()` stops it |
| `web/render.html` | Offscreen page that renders one scene to RGBA bytes |
| `webgpu/server.mjs` | Persistent headless Chromium with `render.html` loaded, on WebGL2 with `X3D_WEB_RENDERER=webgl2`; answers `POST /render` with a PPM |
| `webgpu/x3d_webgpu_render` | The pixel-model renderer contract, `x3d_webgpu_render scene.x3d -o out.ppm -w W -H H [--samples 1\|4] [--camera FILE] [--splat-lod PX COUNT]`; starts the server when none is running |
| `webgpu/suite_diff.py` | Renders every scene under a folder with `x3d_cpu_raster` and this renderer at 96 × 96 and gates the differences against `webgpu/suite_baseline.json` ([suite gate](#suite-gate)) |
| `webgpu/suite_baseline.json` | Per-scene differences from `x3d_cpu_raster` at 1 and 4 samples, the flat-colour scenes, and the adapter and Chromium version they were taken on. `suite_baseline_webgl2.json` is the same on WebGL2 |
| `webgpu/scenes/` | Comparison scenes for textured and lit Text, shared geometry in different skin poses, a weighted morph, DDS cubes on a material and an EnvironmentLight, volume files on a material and a VolumeData, several sets of 3D texture coordinates, a composed cube on an EnvironmentLight, projector occlusion, displayed bounding boxes, line patterns along curves and reverse Z at 5 km, 10 km and 50 km |

## WebGL2

`requestDevice()` in `web/x3d-webgpu.js` resolves to a WebGPU device or, where
there is none, to a `WebGL2Device` with the part of the same interface that the
renderer uses ([ADR-0135](../../explanation/decisions/0135-webgl2-under-the-renderer.md)).
The renderer's modules are the same on both, and everything under
[What it draws](#what-it-draws) is drawn on both.

| WebGPU | On WebGL2 |
|---|---|
| Storage buffers | Ranges of one integer texture, 2,048 texels wide, which grows as the world needs. One buffer holds at most 256 MiB, or half the texture |
| Uniform buffers, textures, pipeline constants | std140 blocks, array textures and constants in the shader text |
| Reverse Z | `EXT_clip_control`. Without it the depth range is converted, which loses precision at a distance |
| A device for each canvas | A context for each canvas. Browsers keep about 16 contexts and drop the oldest, which then reports a lost device |

| Differs from WebGPU | Effect |
|---|---|
| Attributes of [capture draws](#instanced-drawing) | Interpolated by the GPU in every draw. Pixels at the edges of shadowed, environment-lit and captured surfaces can differ |
| 4x resolve | By the driver, which can round one step away from the CPU rasterizer. Splats, volumes and author programs read resolved pixels, so the edge of a surface behind splats blends after the resolve |
| Splats | One quad for each, sorted on the CPU, added in linear light in a float layer that is then put over the scene. The layer has 32 bits per channel with `EXT_float_blend` and 16 without |
| Skins, irradiance of cube maps, [splat LOD](#gaussian-splats) cuts | Computed on the CPU |
| Surface shaders | `plainTextures`, `classicSurface` and `fullCoverage` compile smaller programs for materials that need less, so a world has more programs and its batches split between them |

A device needs WebGL2 and `EXT_color_buffer_float` or `EXT_color_buffer_half_float`.
`?renderer=webgl2` on `render.html` selects it, as does `X3D_WEB_RENDERER=webgl2` for
`server.mjs` and the tasks that use it.

## Shader options

`modules.json` defines options (`-D` of `slangc`) for a module or for all
modules of a host. A new host adds an entry under `hosts` and picks from these.
`browser` and `webgl` set none for all modules. `webgl` compiles no compute
shaders, and its `splat-quads` replace the splat tiles.

| Option | Effect | Set by |
|---|---|---|
| `INSTANCED` | `surface` reads items from a storage array, and a flat varying carries the placement | `surface-instanced`, `instances` |
| `BROWSER_INSTANCES` | A vertex attribute selects the placement for depth and capture draws | `surface-instanced` |
| `INSTANCE_SLOTS` | A storage array maps each instance to its placement, for `vsLive` and `vsCapture` | `instances` |
| `TRANSFORM_TABLE` | Items hold a slot of a transform table instead of matrices | `retained`, `instances` |
| `MULTISAMPLED` | `volume` and `splats/composite` read multisampled attachments | `*-msaa` |
| `SPLAT_LOD` | Splat colours transfer as on the CPU's level-of-detail path | `splat-composite-lod*` |
| `FLOAT_TARGET` | Lit colour is not clamped, a `premultiply` constant serves blending into byte targets, and `capture` and `resolve` gain a `quantize` pass that rounds samples to bytes | `vulkan` |
| `SHADER_BLEND` | `volume` reads the stored colour and blends in the CPU framebuffer's arithmetic order | `vulkan` |
| `SNAPPED_COVERAGE` | Vertices snap to the CPU's 1/16 pixel grid for coverage, and capture triangles are clipped at the near plane first | `vulkan` |
| `LINE_PATTERN_WALK` | A line pattern's offset is summed over the preceding segments where the host gives none | `vulkan` |
| `PER_SAMPLE_CAPTURE` | `fsCapture` runs per sample and discards the others, instead of writing a sample mask | `vulkan` |
| `LATE_DISCARD` | Clip-plane and glyph tests run after shading | `vulkan` |
| `CORNER_SQUARES` | `surface` gains `vsCorner` and `fsCorner`, which draw a square for each corner of a mesh of triangles | `vulkan` |
| `LINE_QUADS` | `surface` gains `vsSegment` and `fsSegment`, which draw a line segment as one polygon | `vulkan` |
| `SMOOTH_TEXT` | `surface` gains `fsText`, which tests the glyph atlas for each of four samples | `vulkan` |
| `SPLIT_PRODUCTS` | `skin` keeps the compiler from fusing products with sums | `vulkan` |
| `FOLDS_CONSTANT_PRODUCTS` | Byte normalization survives a compiler that folds constant products | `vulkan` |

What varies by pipeline is a specialization constant, which `gen_shaders.py`
emits as a WGSL `override` of the same name. Matrices are indexed by column, as
the hosts store them, so `mul(v, M)` is M times v.

## View

`X3DWebGPUView(device, browser, format, options)` pulls the feed with
`sync(full)` and encodes a frame with
`render(encoder, colorView, depthView, w, h, resolveView)`. `depthView` must
come from a texture with `TEXTURE_BINDING` usage, because volumes read it. After a tick that will not be
drawn, call `skip()`: the session reports the changes of its latest tick only, and `skip()` keeps them
for the next `sync()`.

| Option | Effect |
|---|---|
| `samples: 4` | 4x multisampling as `x3d_cpu_raster --samples 4`: `colorView` and `depthView` are 4x multisampled and the frame resolves into `resolveView`. The view's `samples` can change between frames |
| `view.pixelRatio` | Target pixels to one pixel of a line width or point size, 1 unless set. It can change between frames. `WebGPUCanvas` sets its device pixel ratio (at most 2), so lines and points keep their size on a dense screen; `renderToPixels` leaves it alone, and RenderedTexture and generated cube passes draw at 1 |
| `hostCamera: { view, projection, width, height }` | Draw with the host's matrices; see [Host camera](#host-camera) |
| `fitCamera` (default true) | Without a bound Viewpoint, frame the scene as `fitCamera(bounds, fov, (0.45, 0.35, 1), 1.25)`; a finite visibility limit still applies. `render.html` turns it off for a scene with a LayerSet, as the CPU rasterizer does |
| `clearColor` (default 0 0 0) | The colour without a bound Background: the default `skyColor` (§7.2.2) |
| `glyphAtlas: { width, height, rgba }` | The atlas the browser's glyph handler indexes. The smaller of red and alpha is the coverage |
| `splatLod: { pixels, budget }` | [Splat LOD](#gaussian-splats) |
| `splatSort: 'cpu'` | Sort splats on the CPU ([Gaussian splats](#gaussian-splats)) |

`sync` follows the browser option `TextureQuality` where the page
[offers it](web.md#browser-options).

The GPU's standard sample positions, its 1/16 pixel vertex snapping and its
top-left rule are the ones the CPU rasterizer uses. On 8-bit unorm targets,
opaque triangles round half steps up after shading and any hatch overlay.
Blended triangles keep their unrounded source colour. For 4× readback,
`renderToPixels` averages the four stored bytes per channel and rounds half
steps up.

### Uploads and reuse

`sync()` and `render()` keep GPU resources whose inputs have not changed.

| Resource | Shared or kept while |
|---|---|
| Material, cube and 3D textures | Every item with the same pixels and mipmap need samples one reference-counted texture. A rebuild keeps it |
| Volume voxel atlas | The voxels and tables are unchanged, so a style change uploads only the style tables |
| Projectors and EnvironmentLights | `x3d_session_projected_light_revisions` counts no change and no item was added, removed or updated. A moved or dimmed projector keeps its image and scopes |
| Background panorama and projector atlases | Their images are unchanged. Once URL images are decoded a rebuild (an animated Fog or Background) has them at once |
| EnvironmentLight index buffer, light records, specular atlas and irradiance | The lights and their images are unchanged. A generated cube map redraws them in every frame it is drawn |
| Meshes | Placements of one geometry node, and nodes whose vertex and index data are equal, draw from one upload. Skinned, morphed-pose and particle meshes have their own. Equal data is found by hash and compared in full against a CPU copy: at most 1 MiB per mesh and 64 MiB per view, beyond which only placements of one node share |
| Item records | Each item keeps its slot (and one per generated cube), so culling and draw order rewrite nothing else. A moved item rewrites its two matrices |
| Instance slot lists | The visible items and their batches are unchanged |
| Item meshes, materials, volumes | A light change re-reads only each item's light list; a transform only its placement, clip rectangle and world clip planes |

### Instanced drawing

Opaque triangle items that share a mesh upload, a texture bind group, a
viewport, a scissor rectangle and a winding (a mirroring Transform reverses it) draw with one instanced call. Items whose
images, sampling properties and combine modes are equal share a texture bind
group. Material, model matrix, fog, clip planes and light list are per-item data, so they can differ
within a call. Items are records of 512 bytes in one buffer, which
`surface-instanced` reads as a storage array. A per-instance vertex attribute
holds each instance's slot.

| Drawn one call each | Reason |
|---|---|
| Blended items | Drawn back to front |
| Lines, points, dashed lines | The instance index selects the segment or point |
| Particle systems | Each has its own mesh every frame |
| Clipped, masked, unfilled and glyph shadow casters | Their fragment shader can discard samples |
| Capture and mapped triangles below 7 fragment or 4 vertex storage buffers | Their primitive buffers and the item array must fit together |
| Every item, on a device with fewer than 6 storage buffers per fragment stage, none in the vertex stage, or a `maxStorageBufferBindingSize` below the item buffer | No room for the item array. The buffer holds 512 bytes per item and grows by doubling |

Capture draws use the original triangle to evaluate attributes at the sample
position. This includes layers with shadow maps, RenderedTexture and cube
captures, and items lit by an EnvironmentLight. At 4×, the view repeats each
placement slot four times, starting at a multiple of four. The low two bits
of the instance index select the sample. At 1× each slot occurs once.
The batch key separates ordinary, capture and environment-lit pipelines.
Sharing a draw saves commands but keeps the same sample work.

Each shadow face groups fully opaque depth-only triangles by mesh after
light-space culling. A light with no visible caster on any face skips its
depth passes. It still counts towards the 48-face budget and keeps the
layer on the same sample evaluation path. A partly populated point light
keeps all six faces, including the clears of empty faces.

After `render()`, `view.drawStats` reports counts summed over the main and
offscreen views. `shadowFaces` counts depth passes issued after cache lookup, `emptyFacesSkipped`
counts omitted layers, and `shadowDraws` counts caster calls.
`surfaceDraws` counts built-in triangle surface calls, including the
`captureDraws` subset. These counters exclude author programs, lines,
points, backgrounds, clears, volumes, splats and resolves.

An equal depth keeps the first writer, so drawing order decides coplanar faces.
The view keeps its items in `x3d_session_item_order`, so an edited scene draws
like a fresh load of it.
A batch takes an item ahead of earlier ones only when it cannot tie with them:
their world boxes must be apart after growing each by 1/8 pixel at its eye
distance plus a rounding allowance. Items that touch, lines, points, particles
and a change of viewport keep their scene order. Coplanar faces of different
items therefore resolve as they do with one call per item, and touching items
with different meshes split batches.

A layer's plan covers culled items and lasts while the eye stays within a
quarter of the typical item distance. A moved item is checked against its
neighbours and changes batch if it must. An added item, a new material texture
or a move that fits no batch makes a new plan. When plans fail within a few
frames of each other, only neighbours in scene order share a call for up to 64
frames.

### Depth

Camera passes use [reverse Z](../../explanation/decisions/0119-reverse-z.md)
in `depth32float`. The near plane is 1 and each viewport clears to 0.
`greater` keeps the first opaque writer on an equal sample. Each layer and
RenderedTexture reads its own `far_limited` flag. A zero flag selects
infinite perspective depth or a scene-bound orthographic range. A finite
camera clips at `far_plane`. RenderedTexture `depth_map` output remains
linear from black at near to white at far or the scene bound. Untouched
pixels are white. Shadow maps keep the forward test in
[ADR-0113](../../explanation/decisions/0113-reference-shadow-maps.md).

### Host camera

Pass `hostCamera` to `X3DWebGPUView`, or call `view.setHostCamera(camera)`
before ticking and syncing each eye. Pass `null` to clear the registered views
and restore the bound camera. Each call with a camera replaces the list with
one view. `sync()` extracts slot zero. Use the
[CPU renderer's matrix convention](cpu-raster.md#host-camera). The browser gate
client accepts the same `--camera FILE` option, and `mise run web-webgpu-suite`
also compares off-axis views against the CPU renderer.

## What it draws

| Feature | Drawn as cpu_raster draws it | Not drawn |
|---|---|---|
| Geometry | Triangle meshes, indexed lines and points. Applied LineProperties set the square stamp width and carry linetype 1–5 along each chain. PointProperties scale and clamp point size by eye distance. Authored normals light lines and points. Each placement’s skin pose supplies positions and normals for colour, with or without shadow lights: a compute pass skins them into the placement’s own vertex buffer from `x3d_session_item_skin` and `x3d_session_item_skin_pose`, and the posed source positions give the pose bounds and shadow fits. Shadow depth uses the same pose. The feed includes morphs from coordinate changes and HAnim displacers. | Authored texture-coordinate streams on lines and non-sprite points. Neither renderer samples these streams. |
| Point sprites | The material’s `point_sprite` flag selects PointSet sprites even at the default point size. Each 2D texture stage applies its TextureTransform to the pixel-centre coordinates and their derivatives. The material’s alpha mode controls coverage and blending. | |
| Particle systems | Each layer expands the live particles with the camera’s world right and up axes. Blended systems sort by the eye depth of their local origin. | |
| Bounding boxes | White lines for `bboxDisplay` (`web/webgpu/boxes.js`), read at each sync and drawn as [cpu_raster draws them](cpu-raster.md#what-it-covers). | |
| Materials | Material (Phong), PhysicalMaterial (GGX), UnlitMaterial, no material; compatible `backMaterial` on non-solid meshes; FillProperties hatching (styles 1–6); Color and ColorRGBA; `alphaMode` OPAQUE, MASK, BLEND and AUTO (blends for transparency, ColorRGBA, or a colour texture with a pixel alpha below 255: 2 or 4 components, a grey+alpha or RGBA PNG, a PNG `tRNS` chunk, or any other decoded image with a pixel alpha below 255) | FillProperties on a shape with an author shader program |
| Textures | Every material slot uses texel-exact sampling (wrap, border, filters, mipmaps, anisotropy). Textures include PixelTexture, ImageTexture (decoded by the browser), MultiTexture modes, TextureTransform, TextureCoordinateGenerator, ComposedCubeMapTexture, ImageCubeMapTexture (DDS cube URLs), 3D textures (ImageTexture3D files through [`x3d_voxels_decode`](../c-api/render-feed.md#volume-files)), TextureProjector and TextureProjectorParallel (first 4) | The first four texture coordinate sets, 2D and 3D |
| Render targets | [RenderedTexture and GeneratedCubeMapTexture](#render-targets), with nested targets first | |
| Lights and fog | Directional, point and spot lights in scope, the headlight, Fog, LocalFog, FogCoordinate, ClipPlane. Positional lights measure distance and cone angle in the light’s falloff frame. | |
| Shadows | [ADR-0113](../../explanation/decisions/0113-reference-shadow-maps.md) shadows for directional, point and spot lights, with a one-texel normal offset and 3 × 3 percentage-closer filtering. Each view uses up to 48 single-sample 1024 × 1024 depth layers. A light whose complete map cannot fit still illuminates the scene. A layer keeps its depth until a face with another light view, caster, pose or cut-out needs it, so a still scene draws no shadow map after its first frame. Texture projectors test rays against the layer’s `castShadow` triangles. A hit reduces the projected light by `shadowIntensity`. Phong and physical materials receive shadows at the pixel centre at both sample counts. | |
| EnvironmentLight | Each light in a placement’s scope contributes ambient light, diffuse irradiance and specular reflections. Global lights stay in their own layer or RenderedTexture scene. Irradiance uses nine authored RGB coefficients, divided by π, or a projection of the diffuse cube. Phong samples the specular cube in display space. PhysicalMaterial blends its linear radiance with irradiance by roughness and applies the environment BRDF. ComposedCubeMapTexture and ImageCubeMapTexture use the light’s rotation. Generated cubes use world directions. | |
| Environment | Background sky and ground gradients, panoramas and transparency, per layer | |
| Layers and text | Layer, LayerSet, LayoutLayer, Layout and viewports (with `browser.setSurface`), ScreenGroup; Text through the browser glyph handler with the CPU rasterizer's 8x8 font | |
| Splats and volumes | GaussianSplats (EWA projection, spherical harmonics to degree 3, global back-to-front sort). VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData with every render style, including opacity and blend weight transfer functions from image URLs. | |

### Render targets

| | RenderedTexture | GeneratedCubeMapTexture |
|---|---|---|
| Draws | Nested targets first, then 1–4 colour channels or linear depth | Six views along the world axes, without the map's material users |
| Seen from | Its own viewpoint | The EnvironmentLight's origin, or that of the first material user |
| Layer | Its own scene | The first drawn layer whose EnvironmentLight selects the cube, then the first material user's layer, then the first drawn layer |

Both capture at one sample, clamp each dimension to 1–4096 pixels and keep the last image between
updates. Without a Background, a RenderedTexture clears to transparent black.

A one-shot capture (`NEXT_FRAME_ONLY`, or a RenderedTexture's first draw) stays requested from the
sync that sees it until a `render()` draws it. A host that ticks and syncs twice before its first
frame, as `WebGPUCanvas` does when it loads, still draws it. `render.html` draws one-shot captures
before it advances to the next resource-loading tick.

### Author shader programs

A shape whose Appearance has a usable ComposedShader or ProgramShader is drawn by
that program (`web/webgpu/programs.js`), on triangles, lines, points, particles
and Text. The runtime [translates the GLSL](../subsystems/shaders.md#translation-for-webgpu-wgpu-and-vulkan),
and naga, compiled to WebAssembly (`webgpu/glsl.wasm`, 0.28 MB after gzip), turns it into WGSL. The page
downloads that file when the first world with a shader needs it. On WebGL2 `webgl/glsl.wasm` writes GLSL ES instead.

| | |
|---|---|
| Selection | `X3DWebGPUView` is the browser's shader compiler (`X3DBrowser.setShaderCompiler`). Compiling is asynchronous, so the material draws for the first frames |
| A program that fails | The next shader in `Appearance.shaders` draws, else the material. `X3DBrowser` dispatches a `shader` event whose `detail.error` has the compiler's message |
| Alpha | The program's alpha is written as it is. Blending is on when the material is transparent |
| Points | Squares of `gl_PointSize` pixels with `gl_PointCoord`; one pixel without either |
| Text | The glyph atlas cuts the letters out of the quads: a fragment with less than half coverage is discarded |
| Clip planes | Passed in `clipPlane[]`. The program clips |
| Shadows cast | From the shape's own geometry, not from positions the program moves |
| CLAMP_TO_BOUNDARY | Clamps to the edge. WebGPU samplers have no border colour |
| Vertex attributes | Up to 2,048 bytes per vertex. Streams past that read zeros |

`render()` keeps a one-shot capture requested while programs compile, so a
RenderedTexture shows its shapes with their programs.

### Projectors and cube maps

With `shadows` enabled, TextureProjector tests the segment from the fragment
to the projector. TextureProjectorParallel tests an unbounded ray opposite
its direction. Both use the same eye-space triangles, including blended
casters. The triangles are the leaves of a tree of bounding boxes
(`web/webgpu/occluders.js`), at most four to a box, and the shader skips the
content of each box the ray misses. Each mesh keeps the order of its triangles
along a Morton curve, and each frame writes the boxes and corners again for
its eye. The buffer uses 48 bytes per triangle or box, about one box for every
two triangles, and must fit `maxStorageBufferBindingSize`.

For ComposedCubeMapTexture on an EnvironmentLight, the renderer reads each
PixelTexture or ImageTexture face through `x3d_environment_lights_texture_stage_at`.
Diffuse projection requires all six faces. Specular reflections use each
face’s magnification filter, clamp to its edges and sample white where a
face is missing. The six RGBA8 layers use the largest face width and height
and must fit within 1 GiB and the device’s 2D texture limits.

For ImageCubeMapTexture, the browser tries URLs in order relative to the
texture’s base URL. It decodes the top mip level of DDS cubes for materials
and EnvironmentLight. Supported formats include uncompressed RGB and
luminance with optional alpha, BC1, BC2 and BC3. The six RGBA8 faces
must fit within 1 GiB and each face must fit the device’s 2D texture limit.
Missing faces in a partial cube sample white. A resolved 2D image supplies
no cube map. `texturesReady()` waits for the decode.

### Gaussian splats

GaussianSplats use [Mip-Splatting](../../explanation/decisions/0116-mip-splatting.md).
The renderer estimates the capture pitch from each splat's smallest local
spread. It uploads smoothed world covariances, compensated opacities, centres
and spherical harmonics in mesh order and reuses them as the camera moves.
The compute shader projects each ellipse, adds 0.3 px² per axis and scales
opacity by the ratio of projected areas before and after filtering. At both
sample counts the fragment shader evaluates the ellipse at the pixel centre.

After surfaces and volumes, the fragment shader reads the scene colour and
depth per sample. It walks its tile's list of splats in draw order,
[blends in linear f32](../../explanation/decisions/0120-linear-splat-blending.md)
and encodes the result to sRGB once.

`tiles.slang` builds the lists. Each sorted splat emits one pair per tile that
its 3 sigma box touches, and a stable radix sort by tile keeps the draw order
within the tile. The pair buffers hold four pairs per splat (at least 65,536).
Tiles start at 16 × 16 pixels and the shader doubles them until the pairs fit.
A tile that covers the viewport needs at most one pair per splat, so no splat
is left out. The view reuses these buffers for every layer and frame.

| Buffer | Bytes per splat |
|---|---:|
| Centre, covariance and draw order | 56 |
| Spherical harmonics, degree 0 / 1 / 2 / 3 | 12 / 48 / 108 / 192 |
| Distance sort | about 18 |
| Projected record | 48 |
| Tile pairs and their sort | 66 |

Splats share one draw order per layer or capture target.
A compute radix sort orders indices by decreasing
squared distance from the eye. Its key is the full binary32 distance from
`SplatProjection.hpp`. Eight four-bit passes use workgroup scans and require
no subgroups. For equal keys, the renderer reproduces the partition order of
the CPU reference build's libstdc++ `std::sort`, including culled entries.
Other C++ standard libraries can order ties differently.

The order stays valid until the eye position, splat data or placements
change. A placement that moves uploads its own centres and covariances again
and leaves the coefficients in place. A device without the required compute limits uses a CPU index sort
automatically. The view option `splatSort: 'cpu'` selects that path explicitly.
Each attribute buffer must fit the device's `maxStorageBufferBindingSize`.
`requestDevice()` requests the adapter's buffer limits.

At 1× and 4× MSAA, opaque triangles in a layer with splats interpolate divided
depth at each sample in the same [0, 1] range as the splat's centre.

Set `splatLod: { pixels: 1, budget: 400000 }` for a
[1 px diameter threshold](../../explanation/decisions/0121-splat-lod.md) and at
most 400000 splats per layer. Use a finite positive threshold and an integer
budget from 1 to 4294967295. Omit the option for full detail. The
[runtime](../subsystems/extract-splats.md#level-of-detail) merges the splats
once per capture, and compute passes pick the ones to draw for each view. The
first frame builds and uploads the hierarchy. After that a new camera or
placement uploads only matrices, and a still view keeps its cut. Without the
compute limits, eight storage buffers per stage or room for the hierarchy, and
with `splatSort: 'cpu'`, `x3d_splats_cut` picks the splats in Wasm and the view
uploads them whenever the camera moves.

### Volumes

Volumes march from the near plane to sample 0's depth. An infinite endpoint
gives the ray direction and the volume box bounds the march. For trilinear filtering,
the shader clamps each of the eight texel coordinates to the source texture
before looking it up in a packed 2D texture array. Segment identifiers use
the nearest texel. The array uses 32-bit texel indices and must fit the
device's texture dimensions and layer count. Storage buffers
hold the texture descriptors, styles, flattened style operations, isosurfaces
and lights in scope, including the headlight when enabled. Each buffer must
fit `maxStorageBufferBindingSize`.

For an opacity or blend weight table without decoded pixels, the browser
tries the image URLs in order relative to the texture's base URL.
`texturesReady()` waits for these images. If none decodes, the opacity map
uses the voxel's first component and a `TABLE` weight uses the first opacity.

### Draw visibility

WebGPU reads [placement masks](../c-api/views.md#placement-visibility) for each
layer viewport, RenderedTexture, generated cube face and shadow face.
A generated cube uses one six-view query. With no shadow maps, the renderer
skips invisible items before particle expansion and uniform uploads.
Light fitting, projector tests and transparency sorting see the full input.
Attached tile sessions use host transforms and bypass the parent mask.
Splat LOD selection retains its shared budget across placements.

## Headless rendering

Playwright's Chromium exposes WebGPU in headless mode with
`--enable-unsafe-webgpu --use-webgpu-adapter=swiftshader --enable-features=Vulkan`. A page that
also shows a WebGPU canvas needs `--use-angle=vulkan`, or the first frame it presents ends the GPU
process; [test a page without a GPU](../../how-to/put-a-world-on-your-web-page.md#5-test-it-without-a-gpu)
has the whole recipe. The page must be
served over http (`navigator.gpu` is absent on `about:blank`). The
adapter is SwiftShader, a CPU implementation that compiles a pipeline at its
first draw (about 10 s for the lit pipeline and for the volume pipeline); the
server keeps them for later scenes. `server.mjs` serves
`build-web/site/` (or `X3D_WEB_SITE`) on `127.0.0.1:8790` (or
`X3D_WEBGPU_PORT`), and `/fs/<absolute path>` serves files from disk so a
scene's relative urls resolve. It needs Node and the `playwright` package.

`mise run web-wgsl` compiles the shaders of both hosts and validates each module
with `naga-cli` 31.0.1. Sizes that both a shader and an upload use are constants in
`shaders/surface/data.slang` and `webgpu/layout.js`;
`examples/web/tests/shaders.test.mjs` compares them. `instancing.test.mjs` checks the calls and
instances a frame records, and the planned order against every touching pair in
random scenes.

CPU time of `render()` before submission and draw calls per frame, on a
2026-12-22 run in headless Chromium on a 4-core machine (256 × 256, 1 sample,
200 frames per scene). Timings vary by about 20 % between runs. "One call per
item" is commit `857c4c8`.

| [Benchmark scene](../benchmarks.md#generated-scenes) | Items | Calls, one per item | Calls, instanced | Median ms, one per item | Median ms, instanced |
|---|---|---|---|---|---|
| `city100`, nothing moves | 10,000 | 9,991 | 5 | 12.0 | 6.8 |
| `city100`, moving camera | 10,000 | 9,926 | 5 | 13.0 | 6.5 |
| `city100`, 500 shapes moving | 10,000 | 9,991 | 5 | 15.1 | 8.2 |
| `city100` with one image in each `Appearance` | 10,000 | 9,991 | 5 | 18.8 | 6.7 |
| Same, 500 shapes moving | 10,000 | 9,991 | 5 | 20.2 | 12.0 |
| `animated50`, time stopped | 2,500 | 2,501 | 2 | 5.4 | 3.7 |
| `animated50`, playing | 2,500 | 2,501 | 2 | 5.6 | 3.6 |

10,000 mixed primitives heaped in a 6 m cube, where almost every pair touches,
still take 6,297 calls (15.0 ms before, 8.5 ms after).

## Pixel models

`mise run web-webgpu` runs the [pixel models](../spec-models/pixels.md) the
renderer covers (`X3D_WEBGPU_SEEDS` sets the seeds, default 8). IsoContour
compiles a pipeline per case (about 10 s each on SwiftShader), so it runs on a
second browser on port 8791 beside the others. The gate allows no differing
case in any model below.

| Area | Models |
|---|---|
| Lighting, fog, clipping | LitFace, ShadowedFace, ClipPlanes, ScopedFog, AuthoredFogDepth, CreasePixels, PhysicallyLitFace, EnvironmentLitSquares |
| Curved surfaces | SpherePixels, CylinderPixels, ConePixels |
| Texturing | TexturedFace, LayeredTransparency, MultiTextureStages, MultiTextureBlending, MaterialTextureMapping, VolumeTexture, NamedVolumeTexture, ProjectedCoordinates, GeneratedTextureCoordinates, CubeMapOrientation, PngTextureFormats, ProjectedTexture, ProjectedLight |
| Layout | LayoutRectangles, LayoutViewports, LayerViewports |
| Backgrounds | BackgroundPanorama |
| Volumes | VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals, CartoonBands, EdgeAndSilhouette, BlendedVolumes, ProjectedIntensity, WeightTables, BoundaryOpacity, ComposedStyles, IsoContours, ShadedVoxel |
| Splats | GaussianSplats (filtered footprint and opacity at several viewing distances) |

`off_axis.py`, part of `mise run web-webgpu-suite`, also compares 3,000 splats
with `x3d_cpu_raster` byte for byte. 2,100 of them cover the image, so the
tiles must grow. Two placements of a 2,000-splat capture check splat LOD,
with a cut that the budget ends and one that the threshold ends. Up to four
pixels may differ there by one byte step, the rounding of sums of translucent
splats that also occurs without LOD.

On WebGL2 `X3D_WEB_RENDERER=webgl2 mise run web-webgpu` runs the same models. On
2027-01-02 one seed of each gave no differing case. CI does not run them.

These results hold for
SwiftShader; no hardware adapter has been checked.

## Suite gate

`mise run web-webgpu-suite` renders the [scene suite](../scene-suite.md) with
`x3d_cpu_raster` (`X3D_CPU_RASTER`, default
`build-cpuraster/examples/cpu_raster/x3d_cpu_raster`) and with this renderer at
96 × 96, at 1 sample and at 4, and checks each scene against
`webgpu/suite_baseline.json`. For particle scenes it uses frame zero of
`x3d_cpu_raster --animate`, which runs the particle simulator.

| Per scene | Rule |
|---|---|
| `bad`, `bad0`, `maxd` (pixels more than 2 steps apart, pixels that differ at all, largest channel difference) | Equal to the baseline entry; a scene with no entry is byte-identical. A rise fails, and so does a fall (the baseline is stale) |
| Flat colour (one colour in the CPU image) | Matches the baseline's `blank` list, so a scene that stops or starts drawing fails |
| Render failure (`cpu-fail`, `gpu-fail`, `timeout`, `error`) | Fails unless the baseline's `fail` list names the scene with that status |
| Adapter | SwiftShader (the baseline records the adapter and Chromium version it was taken on) |
| Scene list | A baseline entry for a scene that no longer exists fails |

`mise run web-webgl2-suite` is the same gate on WebGL2, against
`webgpu/suite_baseline_webgl2.json`. Its `off_axis.py` allows one byte step at 4
samples, where the driver resolves.

A failing scene is rendered again; a different image is reported as
`NONDETERMINISTIC`. A change that moves pixels on purpose reruns
`python3 examples/web/webgpu/suite_diff.py tests/scenes OUT CPU [--samples 4] --baseline examples/web/webgpu/suite_baseline.json --update`
at both sample counts and commits the baseline; `--update` keeps the optional
`reason` of each entry. `--shard I/N` renders a stable subset.

On 2026-12-13 (Chromium 158.0.8127.88, after reverse Z), 492 of 523 scenes
were byte-identical at 1 sample and 491 at 4; 503 and 501 were within two
colour steps. The two scenes past two steps on at least 1 % of pixels draw
coplanar surfaces (`NURBS/contour-2d.x3d`, `NURBS/nurbs-trimmed-surface.x3d`).
260 scenes draw one flat colour at 1 sample, most of them behaviour scenes with
nothing to draw. Two runs, one in a fresh browser, gave identical images for
every scene. The whole suite takes under a minute once the pipelines are
compiled.

The gate compares the two renderers, which draw from the same extraction, so
it does not check the spec; the pixel models do. It renders time zero only:
animation, interaction and particles after their first tick are not compared.

## Related

- [Browser viewer](web.md) and [native wgpu host](wgpu-host.md)
- [CPU rasterizer](cpu-raster.md) and [Pixel models](../spec-models/pixels.md)
- [ADR-0113: Reference shadow maps](../../explanation/decisions/0113-reference-shadow-maps.md),
  [ADR-0116: Mip-Splatting](../../explanation/decisions/0116-mip-splatting.md),
  [ADR-0119: Reverse Z](../../explanation/decisions/0119-reverse-z.md),
  [ADR-0120: Linear splat blending](../../explanation/decisions/0120-linear-splat-blending.md) and
  [ADR-0121: Splat LOD](../../explanation/decisions/0121-splat-lod.md)

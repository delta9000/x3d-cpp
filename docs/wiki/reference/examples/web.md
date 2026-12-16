---
title: Browser viewer and WebGPU renderer
summary: The C ABI compiled to WebAssembly, its page-script API, Scripts on QuickJS or the page's engine, the WebGPU renderer and how the pixel models check it.
tags: [reference, examples, rendering, wasm, c-api]
updated: 2026-12-14
related:
  - index.md
  - cpu-raster.md
  - ../spec-models/index.md
  - ../../explanation/decisions/0111-page-engine-scripts.md
  - ../../explanation/decisions/0116-mip-splatting.md
  - ../../explanation/decisions/0119-reverse-z.md
---

# Browser viewer and WebGPU renderer

Source: `examples/web/`. The [C ABI](../../how-to/use-x3d-cpp-from-c.md) compiled to
WebAssembly with Emscripten, a page-script API over it, and a WebGPU renderer
of the render feed that writes WGSL for the X3D lighting model. Every page draws
with it; where the browser has no WebGPU, WebGPU fails to start or its device
is lost, the page shows a "WebGPU required" message with the reason in place of
the world. The renderer is not part of `mise run ci`. CI gates it against
`x3d_cpu_raster` on pull requests in the `webgpu` class, on the schedules and on
dispatch (`examples-webgpu-pixels`, [gates](../gates.md)).

## Files

| File | Role |
|---|---|
| `CMakeLists.txt` | Builds `x3d_viewer.{js,wasm}` from `adapters/c_api` with QuickJS as the Script engine (`-Oz`, LTO, wasm exceptions, no filesystem, 2 MB stack for QuickJS's stack check), and `x3d_viewer_pagejs.{js,wasm}` without QuickJS, for Scripts on the page's engine |
| `gen_bindings.py` | Reads `x3d_c.h` and writes `x3d_c.js` (constants, wasm32 struct layouts, signatures), `x3d_c.exports` and `layout_check.c` (a `_Static_assert` per struct field, compiled into the build so a layout drift fails it) |
| `web/x3d.js` | Page-script API: `loadRuntime`, `X3DBrowser` (load, node, viewpoints, navigation, input, render feed, `resources()`, `viewOffset`/`setViewOffset`, `scriptEngine`, `scriptHost`, `scriptLog()`, `worldURL`, `interactive`; events `load`, `anchor`, `loadurl`, `error`) and `X3DNode` (`get`, `set`, `post`, `on`, `fields`) |
| `web/x3d-script-host.js` | `X3DScriptHosts`: an `x3d_script_host` whose hosts are Workers, one per Script |
| `web/x3d-script-spawner.js` | Starts and terminates Script Workers while the page waits on a call |
| `web/x3d-script-worker.js` | The Script Worker's sandbox shell; staged with `adapters/x3drc/ecmascript/ecmascript_host.js` prepended |
| `tests/` | `mise run web-test`: Node test-runner checks of the page modules against the real runtime (`harness.mjs` stages a no-op WebGPU device, animation frames and the DOM canvas); `interactive_canvas.test.mjs` drives `WebGPUCanvas` load and frames; `webgpu_required.test.mjs` checks the "WebGPU required" messages of `startWebGPUCanvas` and that a lost device stops the canvas; `tiles_frame.test.mjs` checks `tilesetFrame`; `lessons.test.mjs` checks the [Learn X3D](../../tutorials/learn-x3d/index.md) lessons (below) |
| `script-sandbox/` | `mise run web-scripts`: sandbox probes, runaway and memory-bomb Scripts, field traces against the QuickJS build, timings |
| `web/x3d-element.js` | `<x3d-viewer src>` element drawn with `WebGPUCanvas`, with a toolbar; events `x3d-load`, `x3d-anchor`, `x3d-loadurl` |
| `web/index.html`, `web/worlds/` | Demo page and worlds: navigation modes, Anchors, Inline, EXTERNPROTO, Scripts, `createX3DFromString`, `replaceWorld`, `loadURL` |
| `web/x3d-webgpu.js` | WebGPU entry point exporting `requestDevice`, `X3DWebGPUView`, `renderToPixels`, `WGSL` and `BG_WGSL` |
| `web/webgpu/` | Renderer modules for feed synchronization, pipelines, mesh and texture uploads, lighting and shadows, backgrounds, captures, splats and sorting, volumes, WGSL and frame drawing |
| `web/x3d-tiles.js` | `X3DTileset`: an OGC 3D Tiles tileset over the C ABI's `x3d_tileset_*`, selected for the bound camera each frame; each selected content runs in its own session, attached to the world's `X3DWebGPUView` at its placements (`attach`, `detach`) |
| `web/tiles.html`, `web/tiles.js` | `tiles.html?tileset=URL[&world=URL][&error=PIXELS]`: one tileset drawn with WebGPU in a world that frames its root bounding volume, or in the given world |
| `web/x3d-webgpu-canvas.js` | `WebGPUCanvas`: an interactive canvas over `X3DWebGPUView` with 4x MSAA, at most two frames queued on the GPU, pointer, touch, wheel and key input; `startWebGPUCanvas` starts one on a new device and reports a missing WebGPU, a failed start or a lost device as a "WebGPU required." message; `dispose()` stops it |
| `web/x3d-canvas-font.js` | `canvasFont(family, weight)`: a glyph atlas for Text drawn with the page's fonts |
| `web/x3d-view.html`, `web/x3d-view.js` | The page [`x3d view`](../subsystems/cli-suite.md#live-view) serves: one world reloaded on each save, with its validate report and, with `--edit`, the scene editor |
| `web/x3d-edit.js` | `X3DEditDocument`: a world's document edited from page script (`load`, `create`, `find`, `info`, `setDEF`, `fields`, `getText`, `setText`, `children`, `insert`, `remove`, `routes`, `addRoute`, `removeRoute`, `write`, `validate`) over the C ABI [edit calls](../c-api.md#editing-a-document); `encodingOf(name)` |
| `web/playground.html`, `web/playground.js` | The X3D playground: a source editor beside the running world (below) |
| `web/embed.html` | `embed.html?src=URL`: one world of the page's own origin in an `<x3d-viewer>` filling the page, for an iframe |
| `web/x3d-lesson.js` | `loadLesson(url)`, `documentFacts(doc)` and `LessonChecker`: a lesson's exercises checked against a running world |
| `web/render.html` | Offscreen page that renders one scene to RGBA bytes with WebGPU |
| `gen_walker.py` | Writes the [lesson 11](../../tutorials/learn-x3d/11-characters.md) walker, `11-walker.x3d` and `11-walker-floor.png`: a skinned H-Anim figure (a signed distance field polygonized by surface nets, weights diffused over the mesh) with a procedural walk cycle as one HAnimMotion. Needs numpy and Pillow |
| `web/builtin-font.js`, `gen_font8x8.py` | The CPU rasterizer's 8x8 glyph atlas and metrics for the browser glyph handler; `gen_font8x8.py` writes `font8x8.js` from `examples/cpu_raster/cpuraster/font8x8.hpp` |
| `webgpu/server.mjs` | Persistent headless Chromium with `render.html` loaded; answers `POST /render` with a PPM |
| `webgpu/x3d_webgpu_render` | The pixel-model renderer contract, `x3d_webgpu_render scene.x3d -o out.ppm -w W -H H [--samples 1|4]`; starts the server when none is running |
| `webgpu/suite_diff.py` | Renders every scene under a folder with `x3d_cpu_raster` and the WebGPU renderer at 96 × 96 and gates the differences against `webgpu/suite_baseline.json` ([suite gate](#suite-gate)) |
| `webgpu/suite_baseline.json` | Per-scene differences from `x3d_cpu_raster` at 1 and 4 samples, the flat-colour scenes, and the adapter and Chromium version they were taken on |
| `webgpu/scenes/` | Comparison scenes for shared geometry in different skin poses, a weighted morph, DDS cubes on a material and an EnvironmentLight, a composed cube on an EnvironmentLight, projector occlusion and reverse Z at 5 km, 10 km and 50 km |

## Build and run

`mise run web` needs [emsdk](https://emscripten.org/docs/getting_started/downloads.html)
activated (`source emsdk_env.sh`). It generates the bindings into
`build-web/gen/`, builds `build-web/wasm/`, and stages the page in
`build-web/site/`. Serve that folder over http, for example
`python3 -m http.server -d build-web/site`, and open `index.html`.
`x3d view scene.x3d` serves the same folder with a scene and reloads it on save
([how-to](../../how-to/view-a-scene-live.md)).
`mise run web-compile` compiles and links both viewers at `-O0` without LTO in
`build-web/compile/` and stages the page modules with `x3d_viewer` in
`build-web/compile/site/`. `mise run web-test` then runs `examples/web/tests/`
on Node's test runner: the page modules against that runtime, with a WebGPU
device whose calls are no-ops. The `wasm-compile` CI job runs both
([gates](../gates.md)).

The page API answers resource requests from the runtime by fetching Inline,
EXTERNPROTO and Script urls relative to the world. The loader returns
`X3D_PENDING` until the bytes arrive; `loadString` retries, and an Inline
loads on the tick after its bytes arrive. An Inline may name a `.glb` or
`.gltf` model; its buffers are fetched the same way and its images load as
textures. Set `browser.interactive = false`
before loading for a session without user navigation: the session then does
not move the bound Viewpoint for avatar collision.

## Playground and lessons

`playground.html` puts an X3D source editor beside the running world. Each edit
(after 300 ms without typing) is parsed and validated with `X3DEditDocument`;
a document that parses replaces the world through `loadString`, keeping the
bound viewpoint and the user's view, and one that does not leaves the last
world running. The status chip counts errors and warnings, the report lists
them and the margin marks the line a parse error names. A console shows
`scriptLog()`: what Scripts print and the errors they raise. The page runs
`x3d_viewer` (Scripts on QuickJS), so it needs no cross-origin isolation, and
draws with `WebGPUCanvas`. When the browser has no WebGPU, WebGPU fails to
start or the device is lost later, the view shows the reason, the header badge
reads "WebGPU required" with the reason in its tooltip, and the editor and
report keep working.

| Query | Opens |
|---|---|
| none | A scene with one box |
| `?scene=URL` | That scene |
| `?lesson=URL` | A lesson: its title, starting scene, solution and exercises |

Only urls on the page's own origin open. Edits and finished exercises are kept
in the browser's `localStorage` per lesson or scene; Reset restores the
starting scene and clears the exercises.

A lesson is a JSON file: `title`, `scene` and `solution` (urls relative to the
lesson) and `exercises`, each with `task` and `hint` text (backticks mark
code), a `check`, and optional `test` input. `LessonChecker` evaluates checks
against the running world every 200 ms; an exercise stays done once it passes.

| Check | Holds when |
|---|---|
| `{def, type}` | The document has a node with that DEF name of that type (a PROTO name for an instance) |
| `{def, field, equals, tolerance}` | The running node's field holds the value; numbers within `tolerance` (default 0.01) |
| `{def, field, changes: true}` | The field has taken two different values since the world loaded |
| `{route: "A.out B.in"}` | The document routes `A.out` to `B.in`; `set_` and `_changed` are ignored |
| `{source: regex}` | The source text matches |
| `{all: [...]}`, `{any: [...]}`, `{not: check}` | Combinations |

`test` lists the input that completes the exercise on the solution:
`{pointer: {origin, direction, button}}` for the next tick, or `{wait: seconds}`.
`lessons.test.mjs` loads each lesson's starting scene and solution, requires
both to validate without diagnostics, and for each exercise applies its `test`
input to both: the exercise must stay open on the starting scene and pass on
the solution. It also fails on a file under `scenes/` that no lesson uses,
and checks that the lesson 11 walker validates without diagnostics and that
its walk moves the joints and the skin.

The [Learn X3D](../../tutorials/learn-x3d/index.md) lessons live in
`docs/wiki/tutorials/learn-x3d/`: one page per lesson embedding the playground
in an iframe (lesson 11 also embeds `embed.html` with the walker), and
`scenes/` with each lesson's JSON, scenes and assets.
`mise run pages-site` builds the wiki with the viewer from `mise run web` in
`_site/viewer/`, the layout the lesson pages expect; serve `_site` over http
to try them. The `Pages` workflow publishes that site ([gates](../gates.md)).

## Host camera

Pass `hostCamera: { view, projection, width, height }` to `X3DWebGPUView`, or call
`view.setHostCamera(camera)` before ticking and syncing each eye. Pass `null`
to clear the registered views and restore the bound camera. Each call with a
camera replaces the list with one view. `sync()` extracts slot zero. Use the [CPU renderer's matrix convention](cpu-raster.md#host-camera).
The browser gate client accepts the same `--camera FILE` option.
`mise run web-webgpu-suite` also compares off-axis views against the CPU renderer.

## 3D Tiles

`tiles.html` loads a tileset through `X3DTileset` ([3D Tiles](../subsystems/3d-tiles.md)).
Tile, subtree and model bytes come through the world browser's resource fetcher;
the runtime imports glTF and the GLBs inside b3dm, i3dm and cmpt content. On each
frame the bound camera's eye, vertical field of view, viewport height and
world-to-clip matrix select content against `?error=` pixels (default 16).
The perspective frustum uses the renderer's projection with depth mapped to
the tile selector's signed clip range. An unlimited camera keeps the near
and side planes and has no far cutoff. A finite camera culls tiles beyond
`far_plane`. Screen-space error uses the matrix focal scale, viewport height and distance to the tile.

New content becomes a session of its own (`X3DBrowser.loadDocument`) with an
`X3DWebGPUView` that the world's view draws at the content's placements, under the
world's global lights and camera. `tilesetFrame(root)` places an earth-fixed root (a
bounding volume centred far from the earth's centre, as a region always is) at the
origin: its transform's translation when that is earth-fixed, otherwise its
bounding volume's centre (a region whose west bound exceeds its east bound crosses the
antimeridian). Its local east, up and south directions become X3D +X, +Y and +Z; any
other tileset keeps its origin and maps its Z-up tile frame to X3D's Y-up one; the
frame's `local(p)` maps a tileset point (earth-fixed XYZ, e.g. from
`geodeticToEcef(lon, lat, h)`) to X3D coordinates, for placing a Viewpoint. The wasm
build includes the Draco decoder, since streamed tile content is often
Draco-compressed. Particles and volumes inside tile content are not drawn.

## Scripts on the page engine

`x3d_viewer` runs Scripts on QuickJS inside the wasm module. `x3d_viewer_pagejs`
leaves QuickJS out and runs each Script in a Worker on the page's own engine
([ADR-0111](../../explanation/decisions/0111-page-engine-scripts.md)):

```js
const runtime = await loadRuntime({ moduleUrl: './x3d_viewer_pagejs.js' });
const browser = runtime.createBrowser();
browser.scriptHost = await X3DScriptHosts.create(runtime.M); // from x3d-script-host.js
await browser.loadURL('worlds/scripts.x3d');
```

The server must send these headers:

| Response | Header |
|---|---|
| Every response of the page | `Cross-Origin-Opener-Policy: same-origin`, `Cross-Origin-Embedder-Policy: require-corp` (for `SharedArrayBuffer`) |
| `x3d-script-worker.js` | `Content-Security-Policy: default-src 'none'; script-src blob:; worker-src 'none'` |

`X3DScriptHosts.create(M, {callBudgetMs, pool, bootMs})` takes a call budget
(default 2000 ms), a number of Workers kept started ahead of need (default 2)
and a start timeout (default 5000 ms).

| Layer | Holds |
|---|---|
| Worker | Own thread and heap, no DOM; `terminate()` ends a runaway Script while the page waits |
| CSP | No network (fetch, XHR, WebSocket, `import`, `importScripts` of a url), no `eval` or `Function`, no nested Workers |
| Boot check | Refuses to run (`stats.lastRefusal`) when `eval` works, or when a global holding an object or function cannot be removed |
| Stripped global | Only ECMAScript built-ins stay: no storage, `BroadcastChannel`, `postMessage`, timers, `performance`, `Atomics`, `SharedArrayBuffer`, `WebAssembly` or `crypto` |
| Shell | Built-ins it uses are captured before the strip and called through `Reflect.apply`; `Error.prepareStackTrace` is fixed to undefined; the shell and binding are strict code |
| Page side | Lengths a Worker writes are checked against its buffer; a call past its budget kills the Worker and the Script restarts at the next timestamp |

`mise run web-scripts` (Node with playwright, after `mise run web`) checked on
2026-12-10, in Playwright's headless Chromium:

| Check | Result |
|---|---|
| 52 page globals, `eval`, `Function` and the async, generator and function constructors, string timers, globals left on the prototype chain, `Function.caller`, `Error.prepareStackTrace` call sites | All absent or blocked; `Date.now()` is the scene clock |
| Patched `TypedArray`, `Array` iterator, `String.indexOf`, `JSON.stringify` and `Object.prototype` | No shared buffer or loader reached the Script |
| Worker served without its CSP | Refused to run Scripts |
| `for (;;) {}` with a 300 ms budget | Tick returned after 303 ms; the other Script kept counting; the Script restarted at the next timestamp |
| A Script that allocates without bound | The tab crashed: Chromium ends the renderer process when a Worker exhausts its heap, even under `--js-flags=--max-old-space-size=512`. QuickJS caps its heap and contains this |
| Field traces of the suite's 15 Scripting scenes and the `scripts` and `portals` worlds, 41 ticks each | 25,666 values, all bit-identical to the QuickJS build; with Scripts off, 369 of the `scripts` world's values differ |

| Timing (4-core container, headless Chromium; two runs) | QuickJS build | Page engine |
|---|---|---|
| Tick with no Script | 18 to 42 µs | – |
| Tick with one Script event and one output | 40 to 79 µs | 112 to 177 µs |
| Script with a 2-million-iteration math loop | 323 to 354 ms | 59 to 64 ms |
| Load of a one-Script world | 3 to 31 ms | 12 to 69 ms |
| WebGPU `render()` CPU time before submission, median / p95 (separate run on bespin, 2026-12-12, headless Chromium with SwiftShader, 256 × 256, 1 sample, 200 frames per scene) | `city100` 5.72 / 6.81 ms, animated `orrery` 0.145 / 0.190 ms | – |

| Size | Raw | gzip |
|---|---|---|
| `x3d_viewer.wasm` (QuickJS) | 5,371,051 B | 1,879,703 B |
| `x3d_viewer_pagejs.wasm` | 4,959,368 B | 1,686,008 B |

The page engine also loads `x3d-script-worker.js` (36 KB). Not checked:
Firefox and Safari, hardware other than this container, worlds with hundreds
of Scripts (one Worker each), and Scripts that use `Browser.createX3DFromURL`
or `loadURL`, which the traces do not reach.

## WebGPU renderer

`X3DWebGPUView(device, browser, format, options)` pulls the feed with
`sync(full)` and encodes a frame with `render(encoder, colorView, depthView, w, h, resolveView)`;
`depthView` must come from a texture with `TEXTURE_BINDING` usage, because
volumes read it. The option `samples: 4` turns on 4x multisampling as
`x3d_cpu_raster --samples 4` does: `colorView` and `depthView` are then 4x
multisampled and the frame resolves into `resolveView`. The GPU's standard
sample positions, its 1/16 pixel vertex snapping and its top-left rule are the
ones the CPU rasterizer uses. On 8-bit unorm targets, opaque triangles round
half steps up after shading and any hatch overlay. Blended triangles keep
their unrounded source colour. For 4× readback, `renderToPixels` averages the
four stored bytes per channel and rounds half steps up. The shaders evaluate the clauses as
[`x3d_cpu_raster`](cpu-raster.md) does, which stays the reference: colours are
written without a transfer function and clamped at 1.

Camera passes use [reverse Z](../../explanation/decisions/0119-reverse-z.md)
in `depth32float`. The near plane is 1 and each viewport clears to 0.
`greater` keeps the first opaque writer on an equal sample. Each layer and
RenderedTexture reads its own `far_limited` flag. A zero flag selects
infinite perspective depth or a scene-bound orthographic range. A finite
camera clips at `far_plane`. RenderedTexture `depth_map` output remains
linear from black at near to white at far or the scene bound. Untouched
pixels are white. Shadow maps keep the forward test in ADR-0113.

| Feature | Drawn as cpu_raster draws it | Not drawn |
|---|---|---|
| Geometry | Triangle meshes, indexed lines and points. Applied LineProperties set the square stamp width and carry linetype 1–5 along each chain. PointProperties scale and clamp point size by eye distance. Authored normals light lines and points. Each placement’s skin pose supplies positions and normals for colour, with or without shadow lights: a compute pass skins them into the placement’s own vertex buffer from `x3d_session_item_skin` and `x3d_session_item_skin_pose`, and the posed source positions give the pose bounds and shadow fits. Shadow depth uses the same pose. The feed includes morphs from coordinate changes and HAnim displacers. | Authored texture-coordinate streams on lines and non-sprite points. Neither renderer samples these streams. |
| Point sprites | The material’s `point_sprite` flag selects PointSet sprites even at the default point size. Each 2D texture stage applies its TextureTransform to the pixel-centre coordinates and their derivatives. The material’s alpha mode controls coverage and blending. | |
| Particle systems | Each layer expands the live particles with the camera’s world right and up axes. Blended systems sort by the eye depth of their local origin. | |
| Materials | Material (Phong), PhysicalMaterial (GGX), UnlitMaterial, no material; compatible `backMaterial` on non-solid meshes; FillProperties hatching (styles 1–6); Color and ColorRGBA; `alphaMode` OPAQUE, MASK, BLEND and AUTO (blends for transparency, ColorRGBA, or a colour texture with alpha: 2 or 4 components, a grey+alpha or RGBA PNG, a PNG `tRNS` chunk, or any other decoded image with a pixel alpha below 255) | Author shader programs |
| Textures | Every material slot uses texel-exact sampling (wrap, border, filters, mipmaps, anisotropy). Textures include PixelTexture, ImageTexture (decoded by the browser), MultiTexture modes, TextureTransform, TextureCoordinateGenerator, ComposedCubeMapTexture, ImageCubeMapTexture (DDS cube URLs), 3D textures, TextureProjector and TextureProjectorParallel (first 4) | |
| Render targets | RenderedTexture draws nested targets first and stores 1–4 colour channels or linear depth. Without a Background it clears to transparent black. GeneratedCubeMapTexture draws six world-axis views from the EnvironmentLight origin or the first material user’s origin and excludes the map’s material users. It takes the first drawn layer whose EnvironmentLight selects the cube, then falls back to the first material user’s layer or the first drawn layer. Both targets capture at 1 sample, clamp each dimension to 1–4096 pixels and retain the last image between updates. A one-shot capture (`NEXT_FRAME_ONLY`, or a RenderedTexture's first draw) stays requested from the sync that sees it until a `render()` draws it, so a host that ticks and syncs twice before its first frame (`WebGPUCanvas` loads with a tick and a sync) still draws it. `render.html` draws one-shot captures before advancing to the next resource-loading tick. | |
| Lights and fog | Directional, point and spot lights in scope, the headlight, Fog, LocalFog, FogCoordinate, ClipPlane. Positional lights measure distance and cone angle in the light’s falloff frame. | |
| Shadows | [ADR-0113](../../explanation/decisions/0113-reference-shadow-maps.md) shadows for directional, point and spot lights, with a one-texel normal offset and 3 × 3 percentage-closer filtering. Each view uses up to 48 single-sample 1024 × 1024 depth layers. A light whose complete map cannot fit still illuminates the scene. Texture projectors test rays against the layer’s `castShadow` triangles. A hit reduces the projected light by `shadowIntensity`. Phong and physical materials receive shadows at the pixel centre at both sample counts. | |
| EnvironmentLight | Each light in a placement’s scope contributes ambient light, diffuse irradiance and specular reflections. Global lights stay in their own layer or RenderedTexture scene. Irradiance uses nine authored RGB coefficients or a projection of the diffuse cube. Phong samples the specular cube in display space. PhysicalMaterial blends its linear radiance with irradiance by roughness and applies the environment BRDF. ComposedCubeMapTexture and ImageCubeMapTexture use the light’s rotation. Generated cubes use world directions. | |
| Environment | Background sky and ground gradients, panoramas and transparency, per layer | |
| Layers and text | Layer, LayerSet, LayoutLayer, Layout and viewports (with `browser.setSurface`), ScreenGroup; Text through the browser glyph handler with the CPU rasterizer's 8x8 font | |
| Splats and volumes | GaussianSplats (EWA projection, spherical harmonics to degree 3, global back-to-front sort). VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData with every render style, including opacity and blend weight transfer functions from image URLs. | |

With `shadows` enabled, TextureProjector tests the segment from the fragment
to the projector. TextureProjectorParallel tests an unbounded ray opposite
its direction. Both use the same eye-space triangles, including blended
casters. The triangle buffer uses 48 bytes per triangle and must fit
`maxStorageBufferBindingSize`.

For ComposedCubeMapTexture on an EnvironmentLight, the renderer reads each
PixelTexture or ImageTexture face through `x3d_environment_lights_texture_stage`.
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

Set `splatLod: { pixels: 1, budget: 400000 }` in the view options for a
[1 px diameter threshold](../../explanation/decisions/0121-splat-lod.md) and at most 400000 splats per layer.
Use a finite positive threshold and an integer budget from 1 to 4294967295. Omit the option for full detail.
With LOD enabled, `view.splatBuildMs` accumulates hierarchy construction
time in milliseconds during sync. Cache hits leave the total unchanged.
The value is undefined before the first build. `view.splatSelected` reports the last layer’s cut size.

GaussianSplats use [Mip-Splatting](../../explanation/decisions/0116-mip-splatting.md).
The renderer estimates the capture pitch from each splat's smallest local
spread. It uploads smoothed world covariances, compensated opacities, centres
and spherical harmonics in mesh order and reuses them as the camera moves.
The compute shader projects each ellipse, adds 0.3 px² per axis and scales
opacity by the ratio of projected areas before and after filtering. At both
sample counts the fragment shader evaluates the ellipse at the pixel centre.

After surfaces and volumes, the fragment shader reads the scene colour and
depth per sample. It walks the set bits of a tile mask in sorted order,
[blends in linear f32](../../explanation/decisions/0120-linear-splat-blending.md)
and encodes the result to sRGB once. Projected records use 48 bytes per
splat. Each tile uses one bit per splat rounded up to whole 32-bit words.
Tiles start at 16 × 16 pixels and grow to keep the masks within the device
storage binding limit.

Splats share one draw order per layer or capture target.
A WGSL radix sort orders indices by decreasing
squared distance from the eye. Its key is the full binary32 distance from
`SplatProjection.hpp`. Eight four-bit passes use workgroup scans and require
no subgroups. For equal keys, the renderer reproduces the partition order of
the CPU reference build's libstdc++ `std::sort`, including culled entries.
Other C++ standard libraries can order ties differently.

The order stays valid until the eye position, splat data or placements
change. A device without the required compute limits uses a CPU index sort
automatically. The view option `splatSort: 'cpu'` selects that path explicitly.
Each attribute buffer must fit the device's `maxStorageBufferBindingSize`.
`requestDevice()` requests the adapter's buffer limits.

At 1× and 4× MSAA, opaque triangles in a layer with splats interpolate divided
depth at each sample in the same [0, 1] range as the splat's centre.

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

Without a bound Viewpoint, `fitCamera` (default true) frames the scene as
`fitCamera(bounds, fov, (0.45, 0.35, 1), 1.25)`. A finite visibility limit
still applies. `render.html` turns fitting off for a scene with a LayerSet,
as the CPU rasterizer does. Without a Background, `clearColor` (default
0.10 0.12 0.18) clears the frame.

### Draw visibility

WebGPU reads [placement masks](../c-api.md#placement-visibility) for each
layer viewport, RenderedTexture, generated cube face and shadow face.
A generated cube uses one six-view query. With no shadow maps, the renderer
skips invisible items before particle expansion and uniform uploads.
Light fitting, projector tests and transparency sorting see the full input.
Attached tile sessions use host transforms and bypass the parent mask.
Splat LOD selection retains its shared budget across placements.

### Headless rendering

Playwright's Chromium exposes WebGPU in headless mode with
`--enable-unsafe-webgpu --use-webgpu-adapter=swiftshader --enable-features=Vulkan`,
on a page served over http (`navigator.gpu` is absent on `about:blank`). The
adapter is SwiftShader, a CPU implementation that compiles a pipeline at its
first draw (about 10 s for the lit pipeline and for the volume pipeline); the
server keeps them for later scenes. `server.mjs` serves
`build-web/site/` (or `X3D_WEB_SITE`) on `127.0.0.1:8790` (or
`X3D_WEBGPU_PORT`), and `/fs/<absolute path>` serves files from disk so a
scene's relative urls resolve. It needs Node and the `playwright` package.

After `mise run web`, `mise run web-wgsl` captures the WGSL modules submitted to `createShaderModule` in headless Chromium at 1 and 4 samples and validates each distinct source with `naga-cli` 31.0.1.

`mise run web-webgpu` runs the pixel models the renderer covers (`X3D_WEBGPU_SEEDS` sets the seeds, default 8). IsoContour compiles a pipeline per case (about 10 s each on SwiftShader), so it runs on a second browser on port 8791 beside the others. On
2026-12-11, at 8 seeds × 25 cases each, every model below had 0 differing
cases. LitFace, ClipPlanes, ScopedFog, AuthoredFogDepth and CreasePixels also
had 0 differing cases at 20 seeds on 2026-12-10.

| Area | Models |
|---|---|
| Lighting, fog, clipping | LitFace, ShadowedFace, ClipPlanes, ScopedFog, AuthoredFogDepth, CreasePixels, PhysicallyLitFace |
| Curved surfaces | SpherePixels, CylinderPixels, ConePixels |
| Texturing | TexturedFace, LayeredTransparency, MultiTextureStages, GeneratedTextureCoordinates, CubeMapOrientation, PngTextureFormats, ProjectedTexture |
| Layout | LayoutRectangles |
| Volumes | VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals |
| Splats | GaussianSplats (filtered footprint and opacity at several viewing distances) |

ShaderProgramSources fails: it checks author GLSL shaders, which the CPU
rasterizer interprets and this renderer does not run. These results hold for
SwiftShader; no hardware adapter has been checked.

### Suite gate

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

A failing scene is rendered again; a different image is reported as
`NONDETERMINISTIC`. A change that moves pixels on purpose reruns
`python3 examples/web/webgpu/suite_diff.py tests/scenes OUT CPU [--samples 4] --baseline examples/web/webgpu/suite_baseline.json --update`
at both sample counts and commits the baseline; `--update` keeps the optional
`reason` of each entry. `--shard I/N` renders a stable subset.

On 2026-12-13 (Chromium 158.0.8127.88, after reverse Z), 492 of 523 scenes
were byte-identical at 1 sample and 491 at 4; 503 and 501 were within two
colour steps. Two scenes exceeded that on at least 1 % of pixels: they draw
coplanar surfaces in `NURBS/contour-2d.x3d` and `NURBS/nurbs-trimmed-surface.x3d`. 260 scenes draw
one flat colour at 1 sample; most are behaviour scenes with nothing to draw.
Two runs, one in a fresh browser, gave identical images for every scene, and
CI's Chromium 153.0.8010.12 on a GitHub runner matched the pre-reverse-Z baseline on every
scene at both sample counts. The
whole suite takes under a minute once the pipelines are compiled.

The gate compares the two renderers, which draw from the same extraction, so
it does not check the spec; the pixel models do. It renders time zero only:
animation, interaction and particles after their first tick are not compared.

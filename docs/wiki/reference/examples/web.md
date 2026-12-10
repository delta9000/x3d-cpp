---
title: Browser viewer and WebGPU renderer
summary: The C ABI compiled to WebAssembly, its page-script API, the three.js viewer, the WebGPU renderer and how the pixel models check it.
tags: [reference, examples, rendering, wasm, c-api]
updated: 2026-12-10
related:
  - index.md
  - cpu-raster.md
  - ../spec-models.md
---

# Browser viewer and WebGPU renderer

Source: `examples/web/`. The [C ABI](../../how-to/use-x3d-cpp-from-c.md) compiled to
WebAssembly with Emscripten, a page-script API over it, and two renderers of
the render feed: a three.js viewer and a WebGPU renderer that writes WGSL for
the X3D lighting model. Neither is part of `mise run ci`; CI runs the WebGPU
pixel models on `main` and nightly (`examples-webgpu-pixels`, [gates](../gates.md)).

## Files

| File | Role |
|---|---|
| `CMakeLists.txt` | Builds `x3d_viewer.{js,wasm}` from `adapters/c_api` with QuickJS as the Script engine (`-Oz`, LTO, wasm exceptions, no filesystem, 2 MB stack for QuickJS's stack check) |
| `gen_bindings.py` | Reads `x3d_c.h` and writes `x3d_c.js` (constants, wasm32 struct layouts, signatures), `x3d_c.exports` and `layout_check.c` (a `_Static_assert` per struct field, compiled into the build so a layout drift fails it) |
| `web/x3d.js` | Page-script API: `loadRuntime`, `X3DBrowser` (load, node, viewpoints, navigation, input, render feed, `resources()`, `scriptEngine`, `worldURL`, `interactive`; events `load`, `anchor`, `loadurl`, `error`) and `X3DNode` (`get`, `set`, `post`, `on`, `fields`) |
| `web/x3d-three.js` | three.js renderer and input mapping (pointer, touch, wheel, keyboard) |
| `web/x3d-element.js` | `<x3d-viewer src>` element with a toolbar; events `x3d-load`, `x3d-anchor`, `x3d-loadurl` |
| `web/index.html`, `web/worlds/` | Demo page and worlds: navigation modes, Anchors, Inline, EXTERNPROTO, Scripts, `createX3DFromString`, `replaceWorld`, `loadURL` |
| `web/x3d-webgpu.js` | WebGPU renderer: `X3DWebGPUView` and `renderToPixels` |
| `web/render.html` | Offscreen page that renders one scene to RGBA bytes with WebGPU |
| `web/builtin-font.js`, `gen_font8x8.py` | The CPU rasterizer's 8x8 glyph atlas and metrics for the browser glyph handler; `gen_font8x8.py` writes `font8x8.js` from `examples/cpu_raster/cpuraster/font8x8.hpp` |
| `webgpu/server.mjs` | Persistent headless Chromium with `render.html` loaded; answers `POST /render` with a PPM |
| `webgpu/x3d_webgpu_render` | The pixel-model renderer contract, `x3d_webgpu_render scene.x3d -o out.ppm -w W -H H [--samples 1|4]`; starts the server when none is running |
| `webgpu/suite_diff.py` | Renders every scene under a folder with `x3d_cpu_raster` and the WebGPU renderer, at 1 sample or at the sample count given, and counts pixels more than 2 steps apart |

## Build and run

`mise run web` needs [emsdk](https://emscripten.org/docs/getting_started/downloads.html)
activated (`source emsdk_env.sh`). It generates the bindings into
`build-web/gen/`, builds `build-web/wasm/`, and stages the page in
`build-web/site/`. Serve that folder over http, for example
`python3 -m http.server -d build-web/site`, and open `index.html`. The viewer
loads three.js 0.170 from jsDelivr through the page's import map.

The page API answers resource requests from the runtime by fetching Inline,
EXTERNPROTO and Script urls relative to the world. The loader returns
`X3D_PENDING` until the bytes arrive; `loadString` retries, and an Inline
loads on the tick after its bytes arrive. Set `browser.interactive = false`
before loading for a session without user navigation: the session then does
not move the bound Viewpoint for avatar collision.

## WebGPU renderer

`X3DWebGPUView(device, browser, format, options)` pulls the feed with
`sync(full)` and encodes a frame with `render(encoder, colorView, depthView, w, h, resolveView)`;
`depthView` must come from a texture with `TEXTURE_BINDING` usage, because
volumes read it. The option `samples: 4` turns on 4x multisampling as
`x3d_cpu_raster --samples 4` does: `colorView` and `depthView` are then 4x
multisampled and the frame resolves into `resolveView`. The GPU's standard
sample positions, its 1/16 pixel vertex snapping and its top-left rule are the
ones the CPU rasterizer uses, so edges match sample for sample. The shaders evaluate the clauses as
[`x3d_cpu_raster`](cpu-raster.md) does, which stays the reference: colours are
written without a transfer function and clamped at 1.

| Feature | Drawn as cpu_raster draws it | Not drawn |
|---|---|---|
| Geometry | Triangle meshes; indexed lines (DDA, 1 pixel, LineProperties `linetype` 1 to 5 carried along each chain of segments) and points (1 pixel), lit when they carry normals | Line width, point size above 1 pixel, point sprites, textures on lines and points, particles, skinned and morphed meshes |
| Materials | Material (Phong), PhysicalMaterial (GGX), UnlitMaterial, no material; Color and ColorRGBA; `alphaMode` OPAQUE, MASK, BLEND and AUTO (blends for transparency, ColorRGBA, or a colour texture with alpha: 2 or 4 components, a grey+alpha or RGBA PNG, a PNG `tRNS` chunk, or any other decoded image with a pixel alpha below 255) | `backMaterial`, FillProperties hatching, author shader programs |
| Textures | Every material slot, sampled texel-exact (wrap, border, filters, mipmaps, anisotropy); PixelTexture, ImageTexture (decoded by the browser), MultiTexture modes, TextureTransform, TextureCoordinateGenerator, ComposedCubeMapTexture, 3D textures, TextureProjector and TextureProjectorParallel (first 4) | GeneratedCubeMapTexture, RenderedTexture, ImageCubeMapTexture urls |
| Lights and fog | Directional, point and spot lights in scope (first 8), the headlight, Fog, LocalFog, FogCoordinate, ClipPlane | Shadows, EnvironmentLight |
| Environment | Background sky and ground gradients, panoramas and transparency, per layer | |
| Layers and text | Layer, LayerSet, LayoutLayer, Layout and viewports (with `browser.setSurface`), ScreenGroup; Text through the browser glyph handler with the CPU rasterizer's 8x8 font | |
| Splats and volumes | GaussianSplats (EWA projection, spherical harmonics to degree 3, global back-to-front sort); VolumeData, IsoSurfaceVolumeData and SegmentedVolumeData with every render style (ray marched per pixel to the drawn depth) | Volume transfer functions from urls; more than 16 textures, 16 styles, 64 style operations or 9 lights per volume |

Volumes sample a 3D atlas through the GPU's trilinear filter, with coordinates
clamped to the outer texel centres so the result matches `sampleVolume`'s edge
clamping. Composed and blended styles are flattened on the host into a list of
operations, so nesting depth is not limited by the shader.

Two options match the CPU rasterizer's host choices when no Viewpoint or
Background is bound: `fitCamera` (default true) frames the scene as
`fitCamera(bounds, fov, (0.45, 0.35, 1), 1.25)` with `fitClipPlanes`, and
`clearColor` (default 0.10 0.12 0.18) clears the frame. `render.html` turns
`fitCamera` off for a scene with a LayerSet, as the CPU rasterizer does.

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

`mise run web-webgpu` runs the pixel models the renderer covers (`X3D_WEBGPU_SEEDS` sets the seeds, default 8). On
2026-12-10, at 8 seeds × 25 cases each, every model below had 0 differing
cases (LitFace, ClipPlanes, ScopedFog, AuthoredFogDepth and CreasePixels also
at 20 seeds):

| Area | Models |
|---|---|
| Lighting, fog, clipping | LitFace, ClipPlanes, ScopedFog, AuthoredFogDepth, CreasePixels, PhysicallyLitFace |
| Curved surfaces | SpherePixels, CylinderPixels, ConePixels |
| Texturing | TexturedFace, LayeredTransparency, MultiTextureStages, GeneratedTextureCoordinates, CubeMapOrientation, PngTextureFormats, ProjectedTexture |
| Layout | LayoutRectangles |
| Volumes | VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals |

ShaderProgramSources fails: it checks author GLSL shaders, which the CPU
rasterizer interprets and this renderer does not run. These results hold for
SwiftShader; no hardware adapter has been checked.

`python3 examples/web/webgpu/suite_diff.py tests/scenes OUT build-cpuraster/examples/cpu_raster/x3d_cpu_raster [4]`
compares the [scene suite](../scene-suite.md) with the CPU rasterizer at
96 × 96, at 1 sample or at 4, and writes `OUT/results.json`. On 2026-12-10, of
523 scenes, 501 were identical at 1 sample and 498 at 4 samples; 20 and 23
differed only at silhouette and colour edges (under 1 % of pixels). The other two, `NURBS/contour-2d.x3d` and
`NURBS/nurbs-trimmed-surface.x3d`, draw coplanar surfaces, whose visible
order is undefined in both renderers.

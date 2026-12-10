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
the X3D lighting model. Neither is part of `mise run ci`.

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
| `webgpu/server.mjs` | Persistent headless Chromium with `render.html` loaded; answers `POST /render` with a PPM |
| `webgpu/x3d_webgpu_render` | The pixel-model renderer contract, `x3d_webgpu_render scene.x3d -o out.ppm -w W -H H`; starts the server when none is running |
| `webgpu/suite_diff.py` | Renders every scene under a folder with `x3d_cpu_raster` and the WebGPU renderer and counts pixels more than 2 steps apart |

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
`sync(full)` and encodes a frame with `render(encoder, colorView, depthView, w, h)`.
The fragment shader evaluates §17.2.2 as `x3d_cpu_raster` does
([ADR-0027](../../explanation/decisions/0027-reference-lighting-evaluator.md)):
colours are written without a transfer function and clamped at 1.

| Drawn | Ignored |
|---|---|
| Triangle meshes; lines and points unlit in their emissive colour | Line lighting with normals, line width, point size |
| Material (Phong) emissive, ambient, diffuse and specular terms; UnlitMaterial and no material; Color and ColorRGBA | Every texture; PhysicalMaterial (drawn with its base colour as a Phong diffuse); `backMaterial`; FillProperties |
| Directional, point and spot lights in their scope (`x3d_session_item_lights`, first 8), attenuation, radius, spot cone; the NavigationInfo headlight | Shadows, EnvironmentLight, texture projectors |
| Fog and LocalFog (LINEAR, EXPONENTIAL), FogCoordinate depths | Background gradients and panoramas: the first `skyColor` clears the frame |
| ClipPlane (per-pixel), `solid`, `ccw`, two-sided lighting | Layers, layout, viewports, Text glyphs, splats, particles, volumes, skinned and deformed meshes, RenderedTexture |
| Blended items (`BLEND`, or `AUTO` with transparency) drawn after opaque ones, back to front by origin depth, without depth writes | `MASK` cutoff |

Two options match the CPU rasterizer's host choices when no Viewpoint or
Background is bound: `fitCamera` (default true) frames the scene as
`fitCamera(bounds, fov, (0.45, 0.35, 1), 1.25)` with `fitClipPlanes`, and
`clearColor` (default 0.10 0.12 0.18) clears the frame.

### Headless rendering

Playwright's Chromium exposes WebGPU in headless mode with
`--enable-unsafe-webgpu --use-webgpu-adapter=swiftshader --enable-features=Vulkan`,
on a page served over http (`navigator.gpu` is absent on `about:blank`). The
adapter is SwiftShader, a CPU implementation. `server.mjs` serves
`build-web/site/` (or `X3D_WEB_SITE`) on `127.0.0.1:8790` (or
`X3D_WEBGPU_PORT`), and `/fs/<absolute path>` serves files from disk so a
scene's relative urls resolve. It needs Node and the `playwright` package.

`mise run web-webgpu` runs the pixel models the renderer covers:

| Model | Result (20 seeds × 25 cases) |
|---|---|
| LitFace | 0 of 500 cases differ |
| ClipPlanes | 0 of 500 cases differ |
| ScopedFog | 0 of 500 cases differ |
| AuthoredFogDepth | 0 of 500 cases differ |
| CreasePixels | 0 of 500 cases differ |

TexturedFace, LayeredTransparency (texture alpha) and PhysicallyLitFace fail
because of the ignored features above. These results hold for SwiftShader;
no hardware adapter has been checked.

`uv run python examples/web/webgpu/suite_diff.py tests/scenes OUT build-cpuraster/examples/cpu_raster/x3d_cpu_raster`
compares the [scene suite](../scene-suite.md) with the CPU rasterizer at
96 × 96 and writes `OUT/results.json`. On 2026-12-10, 294 of 521 scenes were
identical, 166 differed only at colour edges (1 to 10 pixels each), and 61
differed because they use ignored features.

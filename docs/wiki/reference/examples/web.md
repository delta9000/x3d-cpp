---
title: Browser viewer and WebGPU renderer
summary: The C ABI compiled to WebAssembly, its page-script API, Scripts on QuickJS or the page's engine, the three.js viewer, the WebGPU renderer and how the pixel models check it.
tags: [reference, examples, rendering, wasm, c-api]
updated: 2026-12-10
related:
  - index.md
  - cpu-raster.md
  - ../spec-models.md
  - ../../explanation/decisions/0111-page-engine-scripts.md
---

# Browser viewer and WebGPU renderer

Source: `examples/web/`. The [C ABI](../../how-to/use-x3d-cpp-from-c.md) compiled to
WebAssembly with Emscripten, a page-script API over it, and two renderers of
the render feed: a three.js viewer and a WebGPU renderer that writes WGSL for
the X3D lighting model. Neither is part of `mise run ci`.

## Files

| File | Role |
|---|---|
| `CMakeLists.txt` | Builds `x3d_viewer.{js,wasm}` from `adapters/c_api` with QuickJS as the Script engine (`-Oz`, LTO, wasm exceptions, no filesystem, 2 MB stack for QuickJS's stack check), and `x3d_viewer_pagejs.{js,wasm}` without QuickJS, for Scripts on the page's engine |
| `gen_bindings.py` | Reads `x3d_c.h` and writes `x3d_c.js` (constants, wasm32 struct layouts, signatures), `x3d_c.exports` and `layout_check.c` (a `_Static_assert` per struct field, compiled into the build so a layout drift fails it) |
| `web/x3d.js` | Page-script API: `loadRuntime`, `X3DBrowser` (load, node, viewpoints, navigation, input, render feed, `resources()`, `scriptEngine`, `scriptHost`, `worldURL`, `interactive`; events `load`, `anchor`, `loadurl`, `error`) and `X3DNode` (`get`, `set`, `post`, `on`, `fields`) |
| `web/x3d-script-host.js` | `X3DScriptHosts`: an `x3d_script_host` whose hosts are Workers, one per Script |
| `web/x3d-script-spawner.js` | Starts and terminates Script Workers while the page waits on a call |
| `web/x3d-script-worker.js` | The Script Worker's sandbox shell; staged with `adapters/x3drc/ecmascript/ecmascript_host.js` prepended |
| `script-sandbox/` | `mise run web-scripts`: sandbox probes, runaway and memory-bomb Scripts, field traces against the QuickJS build, timings |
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

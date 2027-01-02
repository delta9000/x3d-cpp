---
title: Browser viewer
summary: The C ABI compiled to WebAssembly, its page-script API, the playground and lesson format, 3D Tiles in the page, and Scripts on QuickJS or the page's engine.
tags: [reference, examples, wasm, c-api]
updated: 2026-12-29
related:
  - index.md
  - webgpu.md
  - ../c-api/index.md
  - ../../how-to/view-a-scene-live.md
  - ../../tutorials/learn-x3d/index.md
  - ../../explanation/decisions/0111-page-engine-scripts.md
---

# Browser viewer

Source: `examples/web/`. The [C ABI](../c-api/index.md) compiled to WebAssembly
with Emscripten and a page-script API over it. Every page draws with the
[WebGPU renderer](webgpu.md), on WebGL2 where the browser has no WebGPU.

## Files

| File | Role |
|---|---|
| `CMakeLists.txt` | Builds `x3d_viewer.{js,wasm}` from `adapters/c_api` with QuickJS as the Script engine and Jolt for [rigid bodies](../subsystems/physics.md) (`-Oz`, LTO, wasm exceptions, no filesystem, 2 MB stack for QuickJS's stack check), and `x3d_viewer_pagejs.{js,wasm}` without QuickJS, for Scripts on the page's engine |
| `gen_bindings.py` | Reads `x3d_c.h` and writes `x3d_c.js` (all enum constants including `X3D_REPLACEMENT_*`, wasm32 struct layouts, signatures), `x3d_c.exports` and `layout_check.c` (a `_Static_assert` per struct field, compiled into the build so a layout drift fails it) |
| `gen_preloads.py` | Adds a preload link for the wasm runtime and every module a staged page imports (`index.html`, `embed.html`, `playground.html`, `tiles.html`) |
| `web/x3d.js` | Page-script API: `loadRuntime`, `X3DBrowser` (load, node, viewpoints, navigation, input, render feed, `resources()`, `viewOffset`/`setViewOffset`, `scriptEngine`, `scriptHost`, `scriptLog()`, `worldURL`, `interactive`, `startTime`, `orbitScene` (on: a view without a `centerOfRotation` turns about the scene's centre), [`browserOptions`](#browser-options), `browserOption`, `setBrowserOption`; events `load`, `worldunload`, `anchor`, `loadurl`, `error`, `resource` when a file the world asked for arrives or fails, and `shader` when a shader program fails to compile). When loads overlap the latest wins and the older one rejects with a `SupersededError`; also `X3DNode` (`get`, `set`, `post`, `on`, `fields`) |
| `web/x3d-script-host.js` | `X3DScriptHosts`: an `x3d_script_host` whose hosts are Workers, one per Script |
| `web/x3d-script-spawner.js` | Starts and terminates Script Workers while the page waits on a call |
| `web/x3d-script-worker.js` | The Script Worker's sandbox shell; staged with `adapters/x3drc/ecmascript/ecmascript_host.js` prepended |
| `tests/` | `mise run web-test`: Node test-runner checks of the page modules against the real runtime (`harness.mjs` stages a no-op WebGPU device, animation frames and the DOM canvas); `interactive_canvas.test.mjs` drives `WebGPUCanvas` load, frames and browser options; `viewer_input.test.mjs` checks keyboard input, overlapping loads, failed files and link targets; `webgpu_required.test.mjs` checks the messages of `startWebGPUCanvas` when nothing can draw and that a lost device stops the canvas; `webgl2.test.mjs` checks the parts of the [WebGL2 device](webgpu.md#webgl2) that need no WebGL; `tileset_frame.test.mjs` checks `tilesetFrame`; `renderer_uploads.test.mjs` counts the textures and buffers the WebGPU view creates and uploads across syncs and frames; `lessons.test.mjs` checks the [Learn X3D](../../tutorials/learn-x3d/index.md) lessons (below) |
| `script-sandbox/` | `mise run web-scripts`: sandbox probes, runaway and memory-bomb Scripts, field traces against the QuickJS build, timings |
| `web/x3d-viewer-ui.js` | Shared by the viewer pages: the viewpoint and navigation pickers, the list of controls, full screen, and where an Anchor leads (`linkOf`: only `http:` and `https:` urls) |
| `web/x3d-element.js` | `<x3d-viewer src>` element drawn with `WebGPUCanvas`, with a toolbar (viewpoint, navigation mode, view all, reset, controls, full screen; `toolbar="none"` hides it) and loading and error messages over the view; events `x3d-load`, `x3d-anchor`, `x3d-loadurl` |
| `web/index.html`, `web/worlds/` | Demo page and worlds: navigation modes, Anchors, Inline, EXTERNPROTO, Scripts, `createX3DFromString`, `replaceWorld`, `loadURL` |
| `web/x3d-tiles.js` | `X3DTileset`: an OGC 3D Tiles tileset over the C ABI's `x3d_tileset_*`, selected for the bound camera each frame; each selected content runs in its own session, attached to the world's `X3DWebGPUView` at its placements (`attach`, `detach`) |
| `web/tiles.html`, `web/tiles.js` | `tiles.html?tileset=URL[&world=URL][&error=PIXELS]`: one tileset drawn in a world that frames its root bounding volume, or in the given world |
| `web/x3d-canvas-font.js` | `canvasFont(family, weight)`: a glyph atlas for Text drawn with the page's fonts |
| `web/x3d-view.html`, `web/x3d-view.js` | The page [`x3d view`](../subsystems/cli-suite.md#live-view) serves: one world reloaded on each save, with its validate report, its Scripts' output and errors and, with `--edit`, the scene editor |
| `web/x3d-edit.js` | `X3DEditDocument`: a world's document edited from page script (`load`, `create`, `find`, `info`, `setDEF`, `fields`, `getText`, `setText`, `children`, `insert`, `remove`, `routes`, `addRoute`, `removeRoute`, `write`, `validate`) over the C ABI [edit calls](../c-api/documents.md#editing-a-document); `encodingOf(name)` |
| `web/playground.html`, `web/playground.js` | The X3D playground: a source editor beside the running world (below) |
| `web/embed.html` | `embed.html?src=URL`: one world of the page's own origin in an `<x3d-viewer>` filling the page, for an iframe |
| `web/x3d-lesson.js` | `loadLesson(url)`, `documentFacts(doc)` and `LessonChecker`: a lesson's exercises checked against a running world |
| `gen_walker.py` | Writes the [lesson 11](../../tutorials/learn-x3d/11-characters.md) walker, `11-walker.x3d` and `11-walker-floor.png`: a skinned H-Anim figure (a signed distance field polygonized by surface nets, weights diffused over the mesh) with a procedural walk cycle as one HAnimMotion. Needs numpy and Pillow |
| `web/builtin-font.js`, `gen_font8x8.py` | The CPU rasterizer's 8x8 glyph atlas and metrics for the browser glyph handler; `gen_font8x8.py` writes `font8x8.js` from `examples/cpu_raster/cpuraster/font8x8.hpp` |

The renderer's files are listed on [WebGPU renderer](webgpu.md#files).

## Build and run

`mise run web` needs:

- [emsdk](https://emscripten.org/docs/getting_started/downloads.html), activated with
  `source emsdk_env.sh` (CI uses 7.0.4);
- Rust with `rustup target add wasm32-unknown-unknown`, for the module that compiles authors'
  GLSL and the tool that writes the renderer's shaders for WebGL2;
- the Slang compiler, which mise installs, for the renderer's shaders.

| Task | Does |
|---|---|
| `mise run web` | Generates the bindings into `build-web/gen/`, builds `build-web/wasm/` and stages the page in `build-web/site/` |
| `mise run web-compile` | Compiles and links both viewers at `-O0` without LTO in `build-web/compile/`, and stages the page modules with `x3d_viewer` in `build-web/compile/site/` |
| `mise run web-test` | Runs `examples/web/tests/` on Node's test runner after `web-compile`: the page modules against that runtime, with a WebGPU device whose calls are no-ops |

The `wasm-compile` CI job runs the last two ([gates](../gates.md)). To open the page, serve
`build-web/site` over http, for example with `python3 -m http.server -d build-web/site`, and
open `index.html`. `x3d view scene.x3d` serves the same folder with a scene and reloads it on
save ([how-to](../../how-to/view-a-scene-live.md)).

The page API answers resource requests from the runtime by fetching Inline,
EXTERNPROTO and Script urls relative to the world. The loader returns
`X3D_PENDING` until the bytes arrive; `loadString` retries, and an Inline
loads on the tick after its bytes arrive. An Inline may name a `.glb` or
`.gltf` model; its buffers are fetched the same way and its images load as
textures. A `#Name` fragment on the world's url opens it at the viewpoint with
that DEF, or at the first viewpoint when there is none. Set `browser.interactive = false`
before loading for a session without user navigation: the session then does
not move the bound Viewpoint for avatar collision.

## Embed a world

[Put a world on your own web page](../../how-to/put-a-world-on-your-web-page.md) is the guide. The
[download page](https://delta9000.github.io/x3d-cpp/download/#viewer) has the viewer as
`x3d-viewer.zip`, which `scripts/package_viewer.py` packs from `build-web/site/` without the demo
pages; a copy of `build-web/site/` works too. Serve it over https, or over http on localhost:

```html
<script type="module" src="viewer/x3d-element.js"></script>
<x3d-viewer src="scene.x3d" style="height: 400px"></x3d-viewer>
```

The server should compress `.wasm` and `.js` responses and send `.wasm` as
`application/wasm`. To skip a round trip per import level, copy the
`<!-- preloads -->` links from the staged `embed.html` into the page's head,
with `viewer/` in front of each `href`, and add
`<link rel="preload" href="scene.x3d" as="fetch" crossorigin>` for the world.

| `<x3d-viewer>` | Effect |
|---|---|
| `src` | The world's url. Changing it loads the new world; when loads overlap the latest wins |
| `toolbar="none"` | Hides the toolbar and its list of controls |
| `scroll="page"` | The wheel and vertical swipes scroll the page around the element; Ctrl with the wheel, or a pinch, zooms. Read once, when the element starts |
| `ready` | A promise of `browser`, once the first `src` has loaded. It rejects when the viewer or that world does not |
| `browser` | The page-script API, an `X3DBrowser` from `x3d.js` |
| `load(url)`, `loadString(text, baseURL)` | Load a world from a url or from text; the promise rejects with the reason when it does not load |
| `capture()` | A promise of a PNG `Blob` of the world as it is now, at the element's size in device pixels. It draws the picture anew instead of reading the canvas. It rejects when nothing can draw or there is no world |
| `drawing` | `false` stops the drawing, not the world: clicks, fields, Scripts and animation go on, and `capture()` still draws. Default `true` |
| `screenPoint([x, y, z])` | Where a world point shows, as `[clientX, clientY]`: a place for a label, or for a test to click. In a world with layers it is a point of the active layer. `null` behind the camera. Other geometry may cover the point, and it can lie outside the element |
| `gpuProblem` | Why there is no picture, when the browser has neither WebGPU nor WebGL2 or the GPU device was lost; otherwise undefined. The world does not run then |
| Event `x3d-load` | A world has loaded; `detail.browser` runs it |
| Events `x3d-anchor`, `x3d-loadurl` | The user followed an Anchor out of the world, or a Script called `Browser.loadURL`. `detail` has `urls` and `parameters`; `preventDefault()` keeps the element from following it |

Read and write the running world through `browser`. What `set` writes takes effect at the next
tick. Vectors, colours and rotations are arrays, and a multiple-value field is an array of those: `[1, 0, 0]`
for an SFColor, `[[1, 0, 0]]` for an MFColor. A field listener returns the function that removes it:

```js
const viewer = document.querySelector('x3d-viewer');
viewer.addEventListener('x3d-load', ({ detail: { browser } }) => {
  browser.node('Paint').set('diffuseColor', [1, 0, 0]);
  const stop = browser.node('Clock').on('fraction_changed', f => console.log(f));
});
```

## Load time

A first visit to `embed.html?src=worlds/lab.x3d` downloads 2.8 MB gzipped in
31 requests: 2.58 MB is `x3d_viewer.wasm` and 0.05 MB
the shaders. The time from opening the page to submitting the first frame:

| Network | Without preloads | With preloads |
|---|---|---|
| Local, no throttling | 0.41 s | 0.37 s |
| 5 Mbit/s, 28 ms latency | 5.03 s | 4.85 s |
| 8.1 Mbit/s, 165 ms latency | 4.72 s | 3.43 s |

Median of three cold loads in headless Chromium over HTTP/2 with gzip,
2026-12-23, on a machine without a GPU. Since then the runtime has grown to 3.27 MB gzipped
(9.3 MB uncompressed), 0.4 MB of it the Jolt physics engine. The GPU's own time for the first frame,
mostly compiling the surface shader, comes on top and is not measured here.
A world with author shader programs downloads another 0.28 MB, `webgpu/glsl.wasm`,
before they draw. On a slow network the wasm download is nearly all of the wait. Its code is
spread over the whole runtime (no function is over 100 kB), so only splitting
the module or leaving components out would shrink it much.

## Controls

`WebGPUCanvas` handles the input; the `?` button of `x3d view` and of
`<x3d-viewer>` lists it.

| Input | Effect |
|---|---|
| Drag | Orbit, look or move, by navigation mode |
| Wheel or pinch | Zoom |
| Right-drag or two fingers | Pan |
| Arrows or W A S D | Move |
| Double-click | Go to the object under the pointer, or view all where there is none |
| Home, End | First or last viewpoint |
| Page Up, Page Down | Previous or next viewpoint |
| Ctrl, Alt or Shift, in EXPLORE | Zoom, pan, or click to set the centre |
| Any key | KeySensor and StringSensor; Enter ends a string and Backspace deletes |

Ctrl, Alt and Command combinations never navigate, so the browser's own
shortcuts keep working. A canvas that loses focus releases the keys it held.
The world runs on every animation frame. Drawing skips frames while two are
queued on the GPU, so a slow GPU delays pictures but not clicks.
In a LayerSet scene the pointer picks in each layer with that layer's camera
and viewport.

## Browser options

`X3DBrowser.browserOptions` names the options of ISO/IEC 19775-1 Table 9.2 that
the page honours, with the values a world starts with. `WebGPUCanvas` sets the
first two and follows what a world's Scripts make of them.

| Option | Values and effect |
|---|---|
| `Antialiased` | `TRUE`: four samples per pixel. `FALSE`: one |
| `TextureQuality` | `Medium`, `Low` or `High`, as in the [desktop browser](../desktop-browser.md#browser-options) |
| `EnableInlineViewpoints`, `PrimitiveQuality` | The runtime honours these on every page |

`Browser.setBrowserOption` returns `false` for the others:

| Option | Why it has no effect |
|---|---|
| `Shading` | WebGPU and WebGL2 do not draw a surface as lines, which `Wireframe` needs |
| `QualityWhenMoving` | The canvas is drawn at its full size in every frame |
| `Dashboard` | The controls belong to the page around the canvas |
| `MotionBlur`, `SplashScreen` | The viewer has neither |

`render.html` offers no option, because its pictures are compared pixel by pixel
with the CPU rasterizer.

## Playground and lessons

`playground.html` puts an X3D source editor beside the running world. It runs
`x3d_viewer` (Scripts on QuickJS), so it needs no cross-origin isolation, and
draws with `WebGPUCanvas`. Each edit is parsed and validated with
`X3DEditDocument` after 300 ms without typing.

| Part | Behaviour |
|---|---|
| World | A document that parses replaces it through `loadString` and keeps the bound viewpoint and the user's view. One that does not leaves the last world running |
| Status chip and report | The number of errors and warnings, and the list of them, with the files that did not load and the shaders the world could not use |
| Margin | Marks each line a message names. Pressing the message goes there |
| Console | `scriptLog()`: what Scripts print and the errors they raise |
| Links | An Anchor out of the world, or a Script's `Browser.loadURL`, opens in a new tab. A world of the page's own origin opens there in the playground |

The header badge says whether WebGPU or WebGL2 draws. When the browser has neither, or the
device is lost, the view shows the reason and the badge reads "WebGPU or WebGL2 required". The
editor and report keep working.

| Query | Opens |
|---|---|
| none | A scene with one box |
| `?scene=URL` | That scene |
| `?lesson=URL` | A lesson: its title, starting scene, solution and exercises |

Only urls on the page's own origin open. Edits and finished exercises are kept
in the browser's `localStorage` per lesson or scene. Solution swaps the
finished scene in and My version swaps the reader's back; the solution is
neither stored nor checked against the exercises. Reset restores the starting
scene and clears the exercises, and can be undone until the next edit. At
720 px or narrower the world stays on top and tabs switch between the code and
the exercises.

A lesson is a JSON file: `title`, `scene` and `solution` (urls relative to the
lesson), `next` (`title` and `page` of the lesson that follows, linked when
every exercise is done; absent in the last lesson) and `exercises`, each with `task` and `hint` text (backticks mark
code), a `check`, and optional `test` input. `LessonChecker` evaluates checks
against the running world every 200 ms; an exercise stays done once it passes.

| Check | Holds when |
|---|---|
| `{def, type}` | The document has a node with that DEF name of that type (a PROTO name for an instance) |
| `{def, field, equals, tolerance}` | The running node's field holds the value; numbers within `tolerance` (default 0.01) |
| `{def, field, changes: true}` | The field has taken two different values since the world loaded |
| `{route: "A.out B.in"}` | The document routes `A.out` to `B.in`; `set_` and `_changed` are ignored |
| `{source: regex}` | The source text, without its comments, matches |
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
world's global lights and camera. `tilesetFrame(browser, text)`
places the tileset with [`x3d_tileset_frame_of`](../c-api/tiles.md#tiles-in-a-running-scene). The wasm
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

`mise run web-scripts` (Node with playwright, after `mise run web`) runs the
sandbox probes, runaway and memory-bomb Scripts, and field traces against the
QuickJS build. The measured results, and what a Worker cannot contain, are in
[ADR-0111](../../explanation/decisions/0111-page-engine-scripts.md#evidence).

## Related

- [WebGPU renderer](webgpu.md) and the [examples overview](index.md)
- [C API](../c-api/index.md)
- [View a scene live](../../how-to/view-a-scene-live.md) and [Learn X3D](../../tutorials/learn-x3d/index.md)
- [ADR-0111: Scripts on the page's engine](../../explanation/decisions/0111-page-engine-scripts.md)

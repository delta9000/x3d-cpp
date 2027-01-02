---
title: Put a world on your own web page
summary: Add the <x3d-viewer> element to a page, connect the world to the page's buttons and text, and test the page on a machine without a GPU.
tags: [how-to, web, wasm, webgpu, embed, testing, agent, getting-started]
updated: 2026-12-30
related:
  - ../reference/examples/web.md
  - ../reference/examples/webgpu.md
  - view-a-scene-live.md
  - ../tutorials/learn-x3d/index.md
---

# Put a world on your own web page

The browser viewer is a folder of static files: a `<x3d-viewer>` element, the runtime as
WebAssembly and a renderer for WebGPU and WebGL2. It needs no build step and no server code.

## 1. Get the viewer

Unpack it beside your page:

```sh
curl -fLO https://delta9000.github.io/x3d-cpp/download/x3d-viewer.zip
unzip x3d-viewer.zip
```

It is a development build of the newest source. `x3d-viewer/README.txt` names its commit, and
`x3d-viewer/licences/` has the licences to ship with it. Keep the copy you tested: the next
download can differ.

## 2. Add a world

Save this as `index.html`:

```html
<!doctype html>
<meta charset="utf-8">
<title>Crate</title>
<x3d-viewer src="crate.x3d" style="height: 300px"></x3d-viewer>
<button id="paint">Paint it blue</button> <span id="count">0 clicks</span>
<script type="module" src="page.js"></script>
<script type="module" src="x3d-viewer/x3d-element.js"></script>
```

and this as `crate.x3d`:

```xml
<X3D version="4.0" profile="Immersive"><Scene>
  <Viewpoint position="0 0 6"/>
  <Group>
    <TouchSensor DEF="Touch" description="The crate"/>
    <Shape><Appearance><Material DEF="Paint" diffuseColor="0.8 0.4 0.1"/></Appearance><Box/></Shape>
  </Group>
</Scene></X3D>
```

Rigid bodies, PointProperties and some other nodes are not in the Immersive profile:
[`x3d validate`](get-the-tools.md) names them, and `profile="Full"` has them all.

## 3. Connect the page and the world

Give each node the page uses a `DEF` name. The page loads `page.js` before the viewer, so that it is
listening when the world arrives:

```js
const viewer = document.querySelector('x3d-viewer');
let clicks = 0;
viewer.addEventListener('x3d-load', ({ detail: { browser } }) => {
  browser.node('Touch').on('touchTime', () => {
    document.querySelector('#count').textContent = `${++clicks} clicks`;
  });
  document.querySelector('#paint').onclick = () => browser.node('Paint').set('diffuseColor', [0.1, 0.3, 0.9]);
});
```

- `x3d-load` fires for each world that loads. Add listeners there, since a new world has new nodes.
- What `set` writes takes effect at the next tick, which is the next animation frame. `get` returns
  the old value until then. The first ticks wait until the world's images and shaders are ready.
- A TouchSensor senses all geometry of the group it is in, also in groups below that.
- To start an animation, set its TimeSensor's `startTime` to `browser.time`.
- To move the camera yourself, put `<NavigationInfo type='"NONE"'/>` in the world and set the
  Viewpoint's `position` and `orientation`.

[Browser viewer](../reference/examples/web.md#embed-a-world) lists the element's attributes, methods
and events.

## 4. Serve it

```sh
python3 -m http.server 8000
```

Open <http://localhost:8000/>. Pages opened from disk (`file://`) do not work. On any other host,
serve the page over **https**: browsers offer WebGPU only to secure pages and to `localhost`. Without
it the viewer draws with WebGL2, which looks the same.

A visitor whose browser has neither sees the reason in place of the world. To show something of your
own, add this to `page.js`:

```js
await customElements.whenDefined('x3d-viewer');
await viewer.ready.catch(() => {});   // it rejects when the first world does not load
if (viewer.gpuProblem) document.querySelector('#count').textContent = 'This page needs WebGPU or WebGL2.';
```

On a page that scrolls, add `scroll="page"` to the element: the wheel and vertical swipes then scroll
the page, and Ctrl with the wheel or a pinch zooms.

## 5. Test it without a GPU

Playwright's Chromium draws WebGPU on the CPU with these arguments. All four are needed: without
`--use-angle=vulkan` the GPU process fails with "A valid external Instance reference no longer
exists".

Install Playwright, unless you have it:

```sh
npm install playwright
npx playwright install chromium
```

Save this as `check.mjs`:

```js
import { writeFile } from 'node:fs/promises';
import { chromium } from 'playwright';

const browser = await chromium.launch({ args: ['--enable-unsafe-webgpu', '--use-webgpu-adapter=swiftshader',
  '--enable-features=Vulkan', '--use-angle=vulkan'] });
const page = await browser.newPage({ viewport: { width: 480, height: 360 } });
await page.goto('http://localhost:8000/');
await page.evaluate(async () => { await document.querySelector('x3d-viewer').ready; });

const box = await page.locator('x3d-viewer').boundingBox();
await page.mouse.click(box.x + box.width / 2, box.y + box.height / 2);
await page.waitForFunction(() => document.querySelector('#count').textContent === '1 clicks');
await page.click('#paint');
await page.waitForFunction(() => document.querySelector('x3d-viewer').browser.node('Paint').get('diffuseColor')[2] > 0.8);

const picture = await page.evaluate(async () => {
  const png = await document.querySelector('x3d-viewer').capture();
  return [...new Uint8Array(await png.arrayBuffer())];
});
await writeFile('crate.png', Buffer.from(picture));
await browser.close();
```

Run `node check.mjs` with the server of step 4 running. It ends without output, and `crate.png` shows
a blue box.

- Take pictures of the world with `capture()`. A screenshot of the page shows the canvas black or
  white here.
- The first picture takes about 10 seconds, and a world with many materials a minute, because the
  CPU compiles each shader. Later ones take seconds, and on a busy machine as long as the first. Use a
  small window and one browser at a time.
- Set `viewer.drawing = false` in `page.js`, or as soon as `ready` resolves. The world runs on and
  takes clicks at full speed, and `capture()` still draws the pictures you ask for.
- `viewer.screenPoint([x, y, z])` gives the place to click for a point of the world.
- Wait for what a click should change, with `waitForFunction`, not for a fixed time. Check behaviour
  through `browser.node(...).get(...)` and the page's own text.

## Related

- [Learn X3D in the browser](../tutorials/learn-x3d/index.md) for the scene itself
- [View a scene while you edit it](view-a-scene-live.md)
- [Browser viewer](../reference/examples/web.md) and [WebGPU renderer](../reference/examples/webgpu.md)

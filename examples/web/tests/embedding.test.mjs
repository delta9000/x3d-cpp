// What a page that embeds a world relies on: the world runs while the GPU is behind, a picture on
// request, a page that scrolls past the canvas, the reason when a page is not secure, and physics.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, page, pumpFrame, standIn } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { WebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const { requestDevice } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();
const world = body => `<X3D profile='Full' version='4.0'><Scene>${body}</Scene></X3D>`;
const BUTTON = `<Viewpoint position='0 0 5'/><Group><TouchSensor DEF='T'/><Shape><Box/></Shape></Group>`;

async function running(body, { device = fakeDevice(), ...options } = {}) {
  const listeners = new Map();
  const canvas = { ...fakeCanvas(), addEventListener: (type, fn) => listeners.set(type, [...listeners.get(type) || [], fn]) };
  const browser = runtime.createBrowser(), view = new WebGPUCanvas(canvas, device, browser, options);
  await browser.loadString(world(body), 'http://localhost/', 'http://localhost/world.x3d');
  await view.ready;
  const fire = (type, init = {}) => {
    const ev = { pointerId: 1, button: 0, clientX: 32, clientY: 32, ctrlKey: false, prevented: false, preventDefault() { this.prevented = true; }, type, ...init };
    for (const fn of listeners.get(type) || []) fn(ev);
    return ev;
  };
  return { browser, canvas, view, fire, done() { view.dispose(); browser.dispose(); } };
}

test('the world runs and takes clicks while the GPU has not finished its frames', async () => {
  let submitted = 0;
  const queue = new Proxy({}, { get: (_, key) => key === 'onSubmittedWorkDone' ? () => new Promise(() => {})
    : key === 'submit' ? () => { submitted++; } : standIn() });
  const { browser, fire, done } = await running(BUTTON, { device: fakeDevice({ queue }) });
  try {
    for (let i = 0; i < 4; i++) pumpFrame();
    const drawn = submitted;
    let touches = 0;
    browser.node('T').on('touchTime', () => touches++);
    fire('pointerdown'); pumpFrame(); fire('pointerup'); pumpFrame();
    assert.equal(touches, 1);
    assert.equal(submitted, drawn, 'no more frames were queued');
  } finally { done(); }
});

test('with drawing off the world runs and takes clicks, and no frame is drawn', async () => {
  let submitted = 0;
  const queue = new Proxy({}, { get: (_, key) => key === 'submit' ? () => { submitted++; } : standIn() });
  const { browser, view, fire, done } = await running(BUTTON, { device: fakeDevice({ queue }) });
  try {
    pumpFrame();
    const drawn = submitted, from = browser.time;
    view.drawing = false;
    let touches = 0;
    browser.node('T').on('touchTime', () => touches++);
    fire('pointerdown'); pumpFrame(); fire('pointerup'); pumpFrame();
    assert.deepEqual([touches, submitted], [1, drawn]);
    assert.ok(browser.time > from);
    view.drawing = true; await new Promise(setImmediate); pumpFrame();
    assert.ok(submitted > drawn);
  } finally { done(); }
});

test('screenPoint gives the place where a pointer meets the world point', async () => {
  const views = [`<Viewpoint position='1 2 9' orientation='0 1 0 0.3' fieldOfView='0.6'/>`,
    `<OrthoViewpoint position='1 2 9' orientation='0 1 0 0.3' fieldOfView='-3 -2 5 4'/>`];
  const layer = `<LayerSet activeLayer='1' order='1'><Layer><Viewport clipBoundary='0.5 1 0 0.5'/>${views[0]}<Shape><Box/></Shape></Layer></LayerSet>`;
  for (const body of [...views, layer]) for (const [width, height] of [[640, 300], [200, 500]]) {
    const { browser, canvas, view, done } = await running(`${body}<Shape><Box/></Shape>`);
    try {
      Object.assign(canvas, { clientWidth: width, clientHeight: height, getBoundingClientRect: () => ({ left: 10, top: 20, width, height }) });
      pumpFrame();
      const c = browser.camera(), [l, r, b, t] = body === layer ? [0.5, 1, 0, 0.5] : [0, 1, 0, 1];
      const ray = view._ray(c, 0.2, 0.7, width * (r - l) / (height * (t - b)));
      const [x, y] = view.screenPoint(ray.origin.map((o, i) => o + 7 * ray.direction[i]));
      assert.ok(Math.abs(x - (10 + width * (l + 0.2 * (r - l)))) < 0.01 && Math.abs(y - (20 + height * (1 - t + 0.7 * (t - b)))) < 0.01, `${x} ${y}`);
      assert.equal(view.screenPoint(ray.origin.map((o, i) => o - 7 * ray.direction[i])), null);
    } finally { done(); }
  }
});

test('with drawing off, clicks and screenPoint follow layers, a new size and a stretched canvas', async () => {
  const { browser, canvas, view, fire, done } = await running(`<LayerSet activeLayer='1' order='0 1'><Layer DEF='L'>
    <Viewport DEF='P' clipBoundary='0 1 0 1'/><Viewpoint DEF='V' position='0 0 10'/>
    <Group><TouchSensor DEF='T'/><Shape><Box/></Shape></Group></Layer></LayerSet>`);
  try {
    pumpFrame();
    view.drawing = false;
    let touches = 0;
    browser.node('T').on('touchTime', () => touches++);
    const click = () => { const [clientX, clientY] = view.screenPoint([0, 0, 0]); fire('pointerdown', { clientX, clientY }); pumpFrame(); fire('pointerup', { clientX, clientY }); pumpFrame(); return clientX; };
    assert.equal(Math.round(click()), 32);
    browser.node('V').set('position', [3, 0, 10]); pumpFrame();
    assert.ok(click() < 32);
    browser.node('P').set('clipBoundary', [0.5, 1, 0, 1]); browser.node('V').set('position', [0, 0, 10]); pumpFrame();
    assert.equal(Math.round(click()), 48);
    browser.node('P').set('clipBoundary', [0, 1, 0, 1]); browser.node('V').set('position', [3, 0, 10]);
    const sizes = [], { setSurface } = browser;
    browser.setSurface = function (...a) { sizes.push(a); return setSurface.apply(this, a); };
    canvas.clientWidth = 128; pumpFrame(); pumpFrame();
    assert.deepEqual(sizes, [[128, 64]]);
    canvas.getBoundingClientRect = () => ({ left: 0, top: 0, width: 64, height: 64 });   // squeezed to half
    click();
    assert.equal(touches, 4);
    browser.unload();
    assert.ok(view.view === null, 'an unloaded world is dropped');
    assert.equal(view.screenPoint([0, 0, 0]), null);
  } finally { done(); }
});

// A canvas whose GPU finishes frames only when told to.
async function behind(body) {
  let waiting = [];
  const queue = new Proxy({}, { get: (_, key) => key === 'onSubmittedWorkDone' ? () => new Promise(r => waiting.push(r)) : standIn() });
  const made = await running(body, { device: fakeDevice({ queue }) });
  const catchUp = async () => { waiting.splice(0).forEach(r => r()); await new Promise(r => setTimeout(r)); pumpFrame(); };
  for (let i = 0; i < 3; i++) pumpFrame();
  return { ...made, catchUp };
}

test('while the GPU is behind, a one-shot capture is remembered and the canvas keeps its picture', async () => {
  for (const [node, faces] of [["RenderedTexture singleFrame='true'", 1], ["GeneratedCubeMapTexture size='16'", 6]])
    for (const hidden of [false, true]) {
      const { browser, canvas, view, catchUp, done } = await behind(`<Switch DEF='S' whichChoice='${hidden ? -1 : 0}'>
        <Shape><Appearance><${node} DEF='R' update='NONE'/></Appearance><Box/></Shape></Switch><Shape><Box/></Shape>`);
      try {
        let stored = 0;
        const store = view.view._storeCapture;
        view.view._storeCapture = function (...a) { stored++; return store.apply(this, a); };
        canvas.clientWidth = 80;
        browser.node('S').set('whichChoice', 0);
        browser.node('R').set('update', 'NEXT_FRAME_ONLY');
        pumpFrame(); pumpFrame(); pumpFrame();
        assert.equal(browser.node('R').get('update'), 'NONE');
        assert.equal(stored, 0);
        assert.equal(canvas.width, 64, 'the size waits for a frame that draws');
        await catchUp(); await catchUp();
        assert.equal(stored, faces, `${node}, ${hidden ? 'hidden' : 'shown'} before`);
        assert.equal(canvas.width, 80);
      } finally { done(); }
    }
});

test('ticks that were not drawn reach the view as changes, and the view ends as if each had been drawn', async () => {
  const shape = i => `<Transform DEF='T${i}'><Switch DEF='S${i}' whichChoice='0'><Shape><Appearance><Material DEF='M${i}'/></Appearance>
    <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate DEF='C${i}' point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape></Switch></Transform>`;
  const body = Array.from({ length: 6 }, (_, i) => shape(i)).join('') + "<Shape><Sphere/></Shape>";
  const views = [0, 1].map(() => runtime.createBrowser());
  const { X3DWebGPUView } = await page('x3d-webgpu.js');
  for (const b of views) await b.loadString(world(body), 'http://localhost/');
  const [each, some] = views.map(b => { b.tick(1); const v = new X3DWebGPUView(fakeDevice(), b, 'rgba8unorm', {});
    const upload = v._uploadMesh;
    v._uploadMesh = function (m, ...rest) { const mesh = upload.call(this, m, ...rest); mesh.uploaded = [...m.vertices]; return mesh; };
    v.sync(true); return v;
  });
  const state = v => [...v.items.values()].map(it => [it.id, [...it.model], Array.from(it.material.diffuse), it.mesh.uploaded]);
  let seed = 7, time = 1, added = 0;
  const random = n => (seed = (seed * 1103515245 + 12345) & 0x7fffffff, (seed >> 8) % n);
  try {
    for (let round = 0; round < 120; round++) {
      const ticks = 1 + random(4);
      for (let t = 0; t < ticks; t++) {
        time++;
        const edits = Array.from({ length: 1 + random(3) }, () => [random(4), random(6), random(9)]);
        for (const b of views) {
          for (const [kind, i, v] of edits) {
            if (kind === 0) b.node(`T${i}`).set('translation', [v, 0, 0]);
            if (kind === 1) b.node(`S${i}`).set('whichChoice', v < 4 ? -1 : 0);
            if (kind === 2) b.node(`M${i}`).set('diffuseColor', [v / 9, 0, 0]);
            if (kind === 3) b.node(`C${i}`).set('point', [[0, 0, 0], [1 + v, 0, 0], [0, 1, 0]]);
          }
          b.tick(time);
        }
        each.sync(false);
        if (t < ticks - 1) some.skip(); else some.sync(false);
      }
      assert.deepEqual(state(some), state(each), `round ${round}`);
    }
    // One moving shape re-reads nothing else.
    const readMesh = some._mesh;
    some._mesh = function (...a) { added++; return readMesh.apply(this, a); };
    for (let i = 0; i < 6; i++) { views[1].node('T0').set('translation', [i, 1, 0]); views[1].tick(++time); if (i % 3 === 2) some.sync(false); else some.skip(); }
    assert.equal(added, 0);
  } finally { each.destroy(); some.destroy(); views.forEach(b => b.dispose()); }
});

test('a press and release between two frames is still a click', async () => {
  const { browser, fire, done } = await running(BUTTON);
  try {
    pumpFrame();
    let touches = 0;
    browser.node('T').on('touchTime', () => touches++);
    fire('pointerdown'); fire('pointerup'); pumpFrame(); pumpFrame();   // one tick for each
    assert.equal(touches, 1);
  } finally { done(); }
});

test('with pageScroll the wheel and vertical swipes stay with the page', async () => {
  for (const [pageScroll, touchAction] of [[false, 'none'], [true, 'pan-y']]) {
    const { canvas, fire, done } = await running(BUTTON, { pageScroll });
    try {
      assert.equal(canvas.style.touchAction, touchAction);
      assert.equal(fire('wheel', { deltaY: 10, deltaMode: 0 }).prevented, !pageScroll);
      assert.ok(fire('wheel', { deltaY: 10, deltaMode: 0, ctrlKey: true }).prevented, 'Ctrl and the wheel zoom');
    } finally { done(); }
  }
});

test('capture draws an opaque picture at the canvas size, with red and blue in their places', async () => {
  const saved = { OffscreenCanvas: globalThis.OffscreenCanvas, ImageData: globalThis.ImageData };
  let image;
  globalThis.ImageData = class { constructor(data, width, height) { Object.assign(this, { data, width, height }); } };
  globalThis.OffscreenCanvas = class {
    getContext() { return { putImageData: d => { image = d; } }; }
    async convertToBlob({ type }) { return new Blob([], { type }); }
  };
  const base = fakeDevice(), createBuffer = d => {
    const buffer = base.createBuffer(d);
    new Uint32Array(buffer.getMappedRange()).fill(0x00102030);   // b 0x30, g 0x20, r 0x10, a 0 in memory order
    return buffer;
  };
  const { view, done } = await running(BUTTON, { device: fakeDevice({ createBuffer }) });
  try {
    assert.equal((await view.capture()).type, 'image/png');
    assert.deepEqual([image.width, image.height, ...image.data.slice(0, 4)], [64, 64, 0x10, 0x20, 0x30, 255]);
    view.canvas.clientWidth = 9000;
    await assert.rejects(view.capture(), /9000 x 64 .* at most 8192/);
  } finally { done(); Object.assign(globalThis, saved); }
});

test('a page on plain http is told to use https', async () => {
  const { gpu } = globalThis.navigator;
  try {
    Object.defineProperty(globalThis.navigator, 'gpu', { configurable: true, value: undefined });
    globalThis.isSecureContext = false;
    await assert.rejects(requestDevice({ renderer: 'webgpu' }), /https/);
    globalThis.isSecureContext = true;
    await assert.rejects(requestDevice({ renderer: 'webgpu' }), /recent Chrome, Edge or Safari/);
  } finally {
    delete globalThis.isSecureContext;
    Object.defineProperty(globalThis.navigator, 'gpu', { configurable: true, value: gpu });
  }
});

test('a RigidBody falls and comes to rest on a fixed one', async () => {
  const browser = runtime.createBrowser();
  const box = (def, size, fixed, y) => `<RigidBody DEF='${def}' containerField='bodies' fixed='${fixed}' position='0 ${y} 0'>
    <CollidableShape containerField='geometry'><Shape containerField='shape'><Box size='${size}'/></Shape></CollidableShape></RigidBody>`;
  try {
    await browser.loadString(world(`<RigidBodyCollection>${box('Floor', '10 1 10', true, 0)}${box('Crate', '1 1 1', false, 4)}
      <CollisionCollection containerField='collider'/></RigidBodyCollection>`), 'http://localhost/');
    const height = () => browser.node('Crate').get('position')[1], start = browser.time;
    for (let i = 1; i <= 15; i++) browser.tick(start + i / 30);
    assert.ok(height() < 3.5, `fell to ${height()}`);
    for (let i = 16; i <= 150; i++) browser.tick(start + i / 30);
    assert.ok(Math.abs(height() - 1) < 0.1, `rests at ${height()}`);
  } finally { browser.dispose(); }
});

test('an enumerated field is set by its token', async () => {
  const { browser, done } = await running(`<Shape><Appearance><RenderedTexture DEF='R' update='NONE'/></Appearance><Box/></Shape>`);
  try {
    browser.node('R').set('update', 'ALWAYS'); pumpFrame();
    assert.equal(browser.node('R').get('update'), 'ALWAYS');
  } finally { done(); }
});

test('<x3d-viewer> captures the world it has, whatever became of the first one', async () => {
  globalThis.HTMLElement ??= class {};
  globalThis.customElements ??= { define() {}, get() {} };
  const { X3DViewerElement } = await page('x3d-element.js');
  const capture = element => X3DViewerElement.prototype.capture.call(element);
  const failed = why => { const ready = Promise.reject(new Error(why)); ready.catch(() => {}); return ready; };
  assert.equal(await capture({ ready: failed('no such world'), view: { capture: async () => 'picture' } }), 'picture');
  await assert.rejects(capture({ ready: failed('no runtime') }), /no runtime/);
  await assert.rejects(capture({ ready: Promise.resolve(), gpuProblem: 'WebGPU or WebGL2 required.' }), /WebGL2 required/);
  const lost = { ready: Promise.resolve(), view: { async capture() { lost.gpuProblem = 'The GPU device was lost.'; throw new Error('mapAsync'); } } };
  await assert.rejects(capture(lost), /device was lost/);
});

test('<x3d-viewer> passes drawing and screenPoint on to its canvas', async () => {
  const { X3DViewerElement } = await page('x3d-element.js');
  const element = Object.create(X3DViewerElement.prototype);
  assert.equal(element.drawing, true);
  assert.equal(element.screenPoint([0, 0, 0]), null);
  element.drawing = false;   // before the viewer has started
  assert.equal(element.drawing, false);
  Object.assign(element, { browser: { session: 1 }, view: { screenPoint: p => p.slice(0, 2) } });
  element.drawing = true;
  assert.equal(element.view.drawing, true);
  assert.deepEqual(element.screenPoint([1, 2, 3]), [1, 2]);
});

test('each world is told the size of the canvas, and skipped frames are reported', async () => {
  let skipped = 0;
  const { browser, view, done } = await running(BUTTON, { onSkip: () => skipped++ });
  try {
    const sizes = [], { setSurface } = browser;
    browser.setSurface = function (...a) { sizes.push(a); return setSurface.apply(this, a); };
    await browser.loadString(world(BUTTON), 'http://localhost/', 'http://localhost/next.x3d');
    await view.ready;
    view.drawing = false; pumpFrame(); pumpFrame();
    assert.deepEqual([sizes, skipped], [[[64, 64]], 2]);
  } finally { done(); }
});

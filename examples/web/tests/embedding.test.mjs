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
  } finally { done(); Object.assign(globalThis, saved); }
});

test('a page on plain http is told to use https', async () => {
  const { gpu } = globalThis.navigator;
  try {
    Object.defineProperty(globalThis.navigator, 'gpu', { configurable: true, value: undefined });
    globalThis.isSecureContext = false;
    await assert.rejects(requestDevice(), /https/);
    globalThis.isSecureContext = true;
    await assert.rejects(requestDevice(), /recent Chrome, Edge or Safari/);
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

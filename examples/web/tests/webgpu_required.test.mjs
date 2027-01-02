// startWebGPUCanvas draws with WebGPU or, where the browser has none, WebGL2. Without both, and when
// the canvas will not start or its device is lost, the message begins "WebGPU or WebGL2 required."
// and gives the reason. A lost device stops the canvas.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { startWebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const runtime = await loadRuntime();

// Serve one adapter for the duration of fn; device() makes what requestDevice resolves to.
async function withAdapter(device, fn) {
  const gpu = globalThis.navigator.gpu, saved = gpu.requestAdapter;
  gpu.requestAdapter = async () => ({ limits: { maxStorageBufferBindingSize: 1 << 27, maxBufferSize: 1 << 28 },
    requestDevice: async () => device() });
  try { return await fn(); } finally { gpu.requestAdapter = saved; }
}

test('without an adapter and without WebGL2 the message has both reasons', async () => {
  const browser = runtime.createBrowser();
  await assert.rejects(startWebGPUCanvas({ ...fakeCanvas(), getContext: () => null }, browser),
    e => e.message.startsWith('WebGPU or WebGL2 required. ') && e.message.includes('gave no GPU adapter') && e.message.includes('no WebGL2 either') && !e.message.includes('..'));
});

test('a canvas that will not start is reported and destroys the device', async () => {
  const browser = runtime.createBrowser();
  let destroyed = false;
  const canvas = { ...fakeCanvas(), getContext: () => null };
  await withAdapter(() => ({ destroy() { destroyed = true; } }), () =>
    assert.rejects(startWebGPUCanvas(canvas, browser), e => e.message.startsWith('WebGPU or WebGL2 required. ')));
  assert.ok(destroyed);
});

test('a lost device stops the canvas and reports why; a destroyed one is silent', async () => {
  for (const [reason, expectMessage] of [['unknown', true], ['destroyed', false]]) {
    const browser = runtime.createBrowser();
    let lose;
    const lost = new Promise(r => { lose = r; });
    const base = fakeDevice();
    const device = new Proxy({}, { get: (_, k) => (k === 'lost' ? lost : base[k]) });
    let message = null;
    const view = await withAdapter(() => device, () =>
      startWebGPUCanvas(fakeCanvas(), browser, { onLost: why => { message = why; } }));
    assert.ok(!view.disposed);
    lose({ reason, message: 'driver reset' });
    await lost; await null;
    if (expectMessage) {
      assert.ok(view.disposed);
      assert.match(message, /^WebGPU or WebGL2 required\. The GPU device was lost \(driver reset\)/);
    } else assert.equal(message, null);
  }
});

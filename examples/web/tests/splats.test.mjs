// Gaussian splats on a no-op device: what a still view, a camera move and a moved placement
// upload, and when the LOD cut is taken again.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeDevice, standIn, page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();
const COMPUTE = { maxComputeInvocationsPerWorkgroup: 256, maxComputeWorkgroupSizeX: 256,
  maxComputeWorkgroupStorageSize: 16384, maxComputeWorkgroupsPerDimension: 65535 };

const cloud = (def, n) => {
  const each = f => Array.from({ length: n }, (_, i) => f(i)).join(' ');
  return `<Transform DEF='${def}'><GaussianSplats positions='${each(i => `${i / n - 0.5} ${i % 3} 0`)}'
    orientations='${each(() => '0 0 0 1')}' scales='${each(() => '.1 .2 .3')}' opacities='${each(() => '.5')}'
    sphericalHarmonicsDegree0Coef0='${each(() => '1 0 0')}'/></Transform>`;
};

async function open(limits, options = {}) {
  const browser = runtime.createBrowser();
  await browser.loadString(`<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 10'/>
    ${cloud('A', 40)}${cloud('B', 7)}</Scene></X3D>`, 'http://localhost/', 'http://localhost/world.x3d');
  const base = fakeDevice(), writes = [];
  const queue = new Proxy({ writeBuffer: (buffer, offset, data) => writes.push([buffer.size, offset, data.byteLength]) },
    { get: (t, k) => t[k] ?? standIn() });
  const device = new Proxy(base, { get: (t, k) => k === 'queue' ? queue
    : k === 'limits' ? new Proxy(t.limits, { get: (l, name) => limits[name] ?? l[name] }) : t[k] });
  const view = new X3DWebGPUView(device, browser, 'rgba8unorm', options);
  browser.tick(0);
  view.sync(true);
  const render = () => {
    writes.length = 0;
    view.render(new Proxy({}, { get: (_, key) => standIn()[key] }), standIn(), standIn(), 64, 64);
    return writes.slice();
  };
  const look = x => { for (const L of view.layers) {
    const matrix = L.camera.view.slice();
    matrix[12] = x;
    L.camera = { ...L.camera, view: matrix };
  } };
  return { browser, view, render, look, close: () => { view.destroy(); browser.unload(); } };
}

for (const [name, limits] of Object.entries({ compute: COMPUTE, CPU: {} }))
  test(`with the ${name} sort, only a moved placement uploads splat attributes`, async () => {
    const s = await open(limits);
    const attributes = writes => writes.filter(([size]) => [47 * 16, 47 * 32, 47 * 12].includes(size));
    try {
      assert.equal(attributes(s.render()).length, 6, 'centres, shapes and coefficients of two placements');
      assert.deepEqual(s.render(), [], 'a still view');
      s.look(1);
      const moved = s.render();
      assert.ok(moved.length > 0);
      assert.deepEqual(attributes(moved), [], 'a new eye only sorts');
      s.browser.node('B').set('translation', [0, 1, 0]);
      s.browser.tick(1);
      s.view.sync();
      assert.deepEqual(attributes(s.render()), [[47 * 16, 40 * 16, 7 * 16], [47 * 32, 40 * 32, 7 * 32]]);
    } finally { s.close(); }
  });

test('the LOD cut is kept until the camera, a placement or the options change', async () => {
  const s = await open(COMPUTE, { splatLod: { pixels: 1e-3, budget: 10 } });
  try {
    s.render();
    assert.equal(s.view.splatSelected, 10);
    assert.deepEqual(s.render(), []);
    s.look(1);
    assert.ok(s.render().length > 0);
    s.browser.node('A').set('translation', [0, 0, 1]);
    s.browser.tick(1);
    s.view.sync();
    assert.ok(s.render().length > 0);
    s.view.options.splatLod = { pixels: 1e-3, budget: 100 };
    s.render();
    assert.equal(s.view.splatSelected, 47, 'every authored splat fits');
    assert.deepEqual(s.render(), []);
  } finally { s.close(); }
});

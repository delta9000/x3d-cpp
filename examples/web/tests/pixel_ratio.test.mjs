// The sizes a view gives the shaders at a pixel ratio, read from the item buffer on a no-op device.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, standIn, page, pumpFrame } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const { WebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const { ITEM_BYTES } = await page('webgpu/layout.js');
const runtime = await loadRuntime();

const line = appearance => `<Shape><Appearance>${appearance}</Appearance>
  <IndexedLineSet coordIndex='0 1'><Coordinate point='-1 0 0 1 0 0'/></IndexedLineSet></Shape>`;
const WORLD = `<X3D profile='Full' version='4.1'><Scene>
  ${line('')}
  ${line("<LineProperties linewidthScaleFactor='3'/>")}
  ${line("<LineProperties linetype='2'/>")}
  <Shape><Appearance><PointProperties pointSizeScaleFactor='5' pointSizeMinValue='2' pointSizeMaxValue='9'/></Appearance>
    <PointSet><Coordinate point='0 0 0'/></PointSet></Shape>
</Scene></X3D>`;

test('line widths, patterns and point sizes follow the pixel ratio', async () => {
  const browser = runtime.createBrowser();
  await browser.loadString(WORLD, 'http://localhost/', 'http://localhost/world.x3d');
  const view = new X3DWebGPUView(fakeDevice(), browser, 'rgba8unorm');
  try {
    browser.tick(0);
    view.sync(true);
    const units = [], group = view._dashGroup;
    view._dashGroup = function (...args) { units.push(args.at(-1)); return group.apply(this, args); };
    const sizes = () => {
      view.render(standIn(), standIn(), standIn(), 64, 64);
      return Array.from({ length: 4 }, (_, i) => [...new Float32Array(view.itemData, i * ITEM_BYTES + 115 * 4, 4)])
        .map(([width, ...point], i) => i < 3 ? width : point);
    };
    assert.deepEqual(sizes(), [1, 3, 1, [5, 2, 9]]);
    view.pixelRatio = 2;
    assert.deepEqual(sizes(), [2, 6, 2, [10, 4, 18]]);
    assert.ok(units.includes(1) && units.at(-1) === 2);
    view.pixelRatio = 1;
    assert.deepEqual(sizes(), [1, 3, 1, [5, 2, 9]]);
  } finally { view.destroy(); browser.unload(); }
});

test('a canvas draws lines at the device pixel ratio, at most 2', async () => {
  const browser = runtime.createBrowser(), canvas = new WebGPUCanvas(fakeCanvas(), fakeDevice(), browser, {});
  try {
    await browser.loadString(WORLD, 'http://localhost/', 'http://localhost/world.x3d');
    await canvas.ready;
    for (const [ratio, drawn] of [[1, 1], [1.5, 1.5], [3, 2]]) {
      globalThis.devicePixelRatio = ratio;
      pumpFrame();
      await new Promise(done => setTimeout(done));
      assert.equal(canvas.view.pixelRatio, drawn);
    }
  } finally { globalThis.devicePixelRatio = 1; canvas.dispose(); browser.unload(); }
});

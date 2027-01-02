// Run with X3D_WEB_SITE pointing to each staged site. Measures CPU work only.
import { fakeDevice, standIn, page } from './harness.mjs';
import assert from 'node:assert/strict';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();

for (const count of [10000, 32]) {
  const geometry = count === 32
    ? `<ElevationGrid xDimension="129" zDimension="129" xSpacing=".006" zSpacing=".006" height="${'0 '.repeat(129 ** 2)}"/>`
    : '<Box size=".8 .8 .8"/>';
  const browser = runtime.createBrowser();
  const shapes = Array.from({ length: count }, (_, i) =>
    `<Transform ${i ? '' : 'DEF="First"'} translation="${i % 100} ${Math.floor(i / 100)} 0">
      ${i ? '<Shape USE="S"/>' : `<Shape DEF="S"><Appearance><Material/></Appearance>${geometry}</Shape>`}
    </Transform>`).join('');
  await browser.loadString(`<X3D profile="Full" version="4.1"><Scene>
    <Viewpoint DEF="Eye" position="50 50 150"/>
    <DirectionalLight DEF="Sun" global="true" shadows="true" direction="0 -1 -1"/>
    ${shapes}</Scene></X3D>`, 'http://localhost/', 'http://localhost/world.x3d');
  const limits = Object.create(fakeDevice().limits, { maxStorageBuffersInVertexStage: { value: 8 } });
  const view = new X3DWebGPUView(fakeDevice({ limits }), browser, 'rgba8unorm');
  browser.tick(0);
  view.sync(true);
  assert.equal(view.items.size, count);
  const triangles = [...view.items.values()].reduce((sum, it) => sum + it.mesh.count, 0) / 3;
  let now = 0, reads = 0, queries = 0;
  const lights = view._itemLights.bind(view), visibility = view._visibility.bind(view);
  view._itemLights = id => { reads++; return lights(id); };
  view._visibility = (m, w, h) => { if (w === 1024) queries++; return visibility(m, w, h); };
  for (const [name, edit] of Object.entries({
    still: () => {},
    intensity: i => browser.node('Sun').set('intensity', i ? 1 : 0.5),
    caster: i => browser.node('First').set('translation', [0, 0, i]),
    eye: i => browser.node('Eye').set('position', [50 + i, 50, 150]),
  })) {
    const samples = [];
    for (let i = 0; i < 30; ++i) {
      if (i === 9) reads = queries = 0;
      edit(i % 2);
      const start = performance.now();
      browser.tick(++now);
      view.sync();
      view.render(standIn(), standIn(), standIn(), 640, 360);
      if (i >= 9) samples.push(performance.now() - start);
    }
    console.log(count, triangles, name, samples.sort((a, b) => a - b)[10].toFixed(3), 'ms', reads / 21, 'reads', queries / 21, 'queries',
      view.drawStats.surfaceDraws, 'surface draws', view.drawStats.shadowDraws, 'shadow draws');
  }
  view.destroy();
  browser.unload();
}

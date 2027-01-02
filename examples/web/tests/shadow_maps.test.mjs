// Which shadow maps a frame draws, counted on a no-op device: a map is drawn again only when
// its light, or a caster in it, changed.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeDevice, standIn, page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();

const box = (def, at, appearance = '<Material/>') => `<Transform DEF='${def}' translation='${at}'><Shape DEF='${def}Shape'>
  <Appearance>${appearance}</Appearance><Box size='0.5 0.5 0.5'/></Shape></Transform>`;
const WORLD = `<X3D profile='Full' version='4.1'><Scene>
  <Viewpoint DEF='View' position='0 0 10'/>
  <PointLight DEF='Lamp' global='true' shadows='true' location='0 0 3' radius='50'/>
  <DirectionalLight DEF='Sun' global='true' shadows='true' direction='0 -1 -1'/>
  <Transform translation='0 0 -3'><Shape castShadow='false'><Appearance><Material DEF='Wall'/></Appearance><Box size='9 9 0.1'/></Shape></Transform>
  ${box('Left', '-2 0 0')}${box('Right', '2 0 0')}
  ${box('Leaf', '0 1 0', "<Material DEF='LeafMaterial'/><PixelTexture image='2 1 4 0xffffffff 0xffffff00'/><TextureTransform DEF='Holes'/>")
    .replace('<Appearance>', "<Appearance DEF='LeafLook' alphaMode='MASK' alphaCutoff='0.5'>")}
</Scene></X3D>`;

async function open() {
  const browser = runtime.createBrowser();
  await browser.loadString(WORLD, 'http://localhost/', 'http://localhost/world.x3d');
  const view = new X3DWebGPUView(fakeDevice(), browser, 'rgba8unorm');
  browser.tick(0);
  view.sync(true);
  let now = 0;
  const encoder = passes => new Proxy({}, { get: (_, key) => key !== 'beginRenderPass' ? standIn()[key] : d => {
    if (!d.colorAttachments.length) passes.push(d);
    return standIn();
  } });
  return {
    browser, view,
    /** The shadow maps drawn in one frame, after an optional change to the world. */
    frame(change) {
      change?.();
      browser.tick(++now);
      view.sync();
      const passes = [];
      view.render(encoder(passes), standIn(), standIn(), 64, 64);
      return passes.length;
    },
    close() { view.destroy(); browser.unload(); },
  };
}
// Six faces of the point light's cube and one map of the directional light.
const ALL = 7;

test('a still world draws its shadow maps once', async () => {
  const s = await open();
  try {
    assert.equal(s.frame(), ALL);
    assert.equal(s.frame(), 0);
    assert.equal(s.frame(() => s.browser.node('View').set('position', [1, 0, 9])), 0, 'the camera is not in the maps');
    assert.equal(s.frame(() => s.browser.node('Wall').set('diffuseColor', [1, 0, 0])), 0, 'nor is a colour');
  } finally { s.close(); }
});

test('a moved caster redraws the maps it is in', async () => {
  const s = await open();
  try {
    s.frame();
    const moved = s.frame(() => s.browser.node('Left').set('translation', [-2, 0.5, 0]));
    assert.ok(moved >= 2 && moved < ALL, `${moved} maps: the sun's and the cube faces that see it`);
    assert.equal(s.frame(), 0);
  } finally { s.close(); }
});

test('a light redraws only its own maps', async () => {
  const s = await open();
  try {
    s.frame();
    assert.equal(s.frame(() => s.browser.node('Sun').set('direction', [0, -1, -2])), 1);
    assert.equal(s.frame(() => s.browser.node('Lamp').set('location', [0, 0.5, 3])), 6);
    assert.equal(s.frame(() => s.browser.node('Lamp').set('color', [1, 0, 0])), 0, 'a colour is not in the map');
  } finally { s.close(); }
});

test('a mask with other holes redraws the maps it is in', async () => {
  const s = await open();
  try {
    s.frame();
    assert.ok(s.frame(() => s.browser.node('Holes').set('translation', [0.5, 0])) >= 2);
    assert.ok(s.frame(() => s.browser.node('LeafLook').set('alphaCutoff', 0.2)) >= 2);
    assert.equal(s.frame(), 0);
  } finally { s.close(); }
});

test('a frame that failed leaves no shadow map behind', async () => {
  const s = await open();
  try {
    const sweep = s.view._sweepTextures;
    s.view._sweepTextures = () => { throw new Error('lost'); };
    assert.throws(() => s.frame(), /lost/);
    s.view._sweepTextures = sweep;
    assert.equal(s.frame(), ALL);
  } finally { s.close(); }
});

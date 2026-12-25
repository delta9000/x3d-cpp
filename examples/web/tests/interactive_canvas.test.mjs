// The live WebGPUCanvas loop: load ticks and syncs once, then every frame ticks, syncs and
// renders. One-shot captures scheduled by the load tick must be drawn by the first frame.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, page, pumpFrame } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { WebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();

const SCENE = `<X3D profile='Full' version='4.1'><Scene>
<Shape><Appearance><RenderedTexture DEF='Once' update='NEXT_FRAME_ONLY'>
  <Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape>
<Transform translation='-3 0 0'><Shape><Appearance><RenderedTexture DEF='Default'>
  <Shape><Sphere/></Shape></RenderedTexture></Appearance><Box/></Shape></Transform>
<Transform translation='3 0 0'><Shape><Appearance>
  <GeneratedCubeMapTexture DEF='Cube' update='NEXT_FRAME_ONLY' size='8'/></Appearance><Sphere/></Shape></Transform>
</Scene></X3D>`;

// Record the capture targets each render() stores: 'cube' or 'rendered:<target>'.
function spyCaptures(view) {
  const stored = [];
  const store = view._storeCapture.bind(view);
  const render = view.render.bind(view);
  view.render = (...args) => {
    const frame = new Set();
    view._storeCapture = (encoder, image, face, ...rest) => {
      const cube = view.cubes.find(c => view.captureTargets.get(c.target)?.output === image);
      const rendered = view.rendered.find(t => view.captureTargets.get(t.target)?.output === image);
      frame.add(cube ? 'cube' : `rendered:${rendered?.target}`);
      return store(encoder, image, face, ...rest);
    };
    render(...args);
    stored.push(frame);
  };
  return stored;
}

test('first frame draws one-shot and default RenderedTexture and GeneratedCubeMapTexture captures', async () => {
  const browser = runtime.createBrowser();
  const canvas = new WebGPUCanvas(fakeCanvas(), fakeDevice(), browser, {});
  try {
    await browser.loadString(SCENE, 'http://localhost/', 'http://localhost/world.x3d');
    const view = canvas.view;
    assert.ok(view instanceof X3DWebGPUView, 'load created the view');
    await canvas.ready;
    const stored = spyCaptures(view);
    pumpFrame();   // tick, sync, render: the second tick reset both update fields to NONE
    pumpFrame();
    assert.equal(stored.length, 2, 'two frames rendered');
    const rendered = view.rendered.map(t => `rendered:${t.target}`);
    assert.equal(rendered.length, 2);
    assert.deepEqual([...stored[0]].sort(), ['cube', ...rendered].sort(), 'the first frame drew every capture');
    assert.equal(stored[1].size, 0, 'the second frame draws none again');
  } finally {
    browser.unload();
  }
});

test('the world runs on the time of day, from its first tick', async () => {
  const browser = runtime.createBrowser();
  const canvas = new WebGPUCanvas(fakeCanvas(), fakeDevice(), browser, {});
  try {
    const from = Date.now() / 1000 - 1;
    await browser.loadString("<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>",
      'http://localhost/', 'http://localhost/world.x3d');
    const loaded = browser.time;
    assert.ok(loaded >= from && loaded <= Date.now() / 1000 + 1, `loaded at ${loaded}`);
    await canvas.ready;
    pumpFrame();
    assert.ok(browser.time >= loaded, 'and goes forward');
  } finally {
    browser.unload();
  }
});

test('Scripts set the browser options Antialiased and TextureQuality', async () => {
  const browser = runtime.createBrowser();
  const canvas = new WebGPUCanvas(fakeCanvas(), fakeDevice(), browser, {});
  const texture = (def, properties = '') => `<Shape><Appearance><PixelTexture DEF='${def}' image='2 2 1 0 255 255 0'>${properties}</PixelTexture>
    </Appearance><Box/></Shape>`;
  try {
    await browser.loadString(`<X3D profile='Full' version='4.1'><Scene>${texture('Free')}
      ${texture('Named', "<TextureProperties magnificationFilter='AVG_PIXEL' minificationFilter='AVG_PIXEL'/>")}
      </Scene></X3D>`, 'http://localhost/', 'http://localhost/world.x3d');
    await canvas.ready;
    // A frame, and the end of its work on the GPU: the canvas draws at most two ahead.
    const frame = async () => { pumpFrame(); await new Promise(setImmediate); };
    const { view } = canvas, targets = [], filters = async () => {
      const read = [], itemTextures = view._itemTextures;
      view._itemTextures = function (surface, ...rest) {
        read.push(surface.list.map(t => [t.mag, t.min, t.mipmaps, t.aniso]).flat());
        return itemTextures.call(this, surface, ...rest);
      };
      await frame();
      delete view._itemTextures;
      return read;
    };
    const render = view.render.bind(view);
    view.render = (...args) => { targets.push([view.samples, canvas.depth.sampleCount, args[5] !== undefined]); render(...args); };
    const DEFAULT = 1, AVG = 2, NEAREST = { mag: 3, min: 5 }, MIPMAP = 3;   // x3d_mag_filter and x3d_min_filter
    const named = [AVG, AVG, false, 1];

    assert.equal(browser.browserOption('Antialiased'), 'TRUE');
    assert.equal(browser.browserOption('TextureQuality'), 'Medium');
    assert.equal(browser.browserOption('PrimitiveQuality'), 'Medium');
    for (const name of ['Dashboard', 'MotionBlur', 'QualityWhenMoving', 'Shading', 'SplashScreen'])
      assert.equal(browser.browserOption(name), null, name);

    assert.deepEqual(await filters(), [], 'nothing is read again');
    browser.setBrowserOption('TextureQuality', 'Low');
    assert.deepEqual(await filters(), [[NEAREST.mag, NEAREST.min, false, 1], named]);
    browser.setBrowserOption('TextureQuality', 'High');
    assert.deepEqual(await filters(), [[DEFAULT, MIPMAP, true, 16], named]);
    browser.setBrowserOption('TextureQuality', 'Medium');
    assert.deepEqual(await filters(), [[DEFAULT, DEFAULT, false, 1], named]);

    browser.setBrowserOption('Antialiased', 'FALSE');
    await frame();
    browser.setBrowserOption('Antialiased', 'TRUE');
    await frame();
    // Samples of the pipelines and the targets, and whether they resolve into the canvas.
    assert.deepEqual(targets.slice(-3), [[4, 4, true], [1, 1, false], [4, 4, true]]);

    // Another world starts with the options of the page.
    browser.setBrowserOption('Antialiased', 'FALSE');
    await browser.loadString("<X3D profile='Full' version='4.1'><Scene/></X3D>", 'http://localhost/', 'http://localhost/next.x3d');
    assert.equal(browser.browserOption('Antialiased'), 'TRUE');
    assert.equal(canvas.view.samples, 4);
  } finally {
    browser.unload();
  }
});

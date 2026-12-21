// What the WebGPU renderer creates and uploads, counted on a no-op device: textures
// shared between items, and what a sync or a repeated frame leaves alone.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeDevice, standIn, page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const runtime = await loadRuntime();

// fakeDevice() that records textures, buffer writes and texture writes.
function countingDevice() {
  const device = fakeDevice(), log = { textures: [], destroyed: 0, texWrites: [], bufWrites: [] };
  const queue = new Proxy({
    writeTexture: (_, data) => log.texWrites.push(data.byteLength),
    writeBuffer: (buffer, offset, data, start = 0, size) =>
      log.bufWrites.push({ buffer, offset, bytes: size ?? data.byteLength - start }),
  }, { get: (t, k) => t[k] ?? standIn() });
  const counted = new Proxy({}, { get: (_, key) => {
    if (key === 'queue') return queue;
    if (key === 'createTexture') return d => {
      const t = device.createTexture(d), destroy = t.destroy;
      t.destroy = () => { log.destroyed++; destroy(); };
      log.textures.push(t);
      return t;
    };
    return device[key];
  } });
  log.clear = () => { log.textures.length = log.texWrites.length = log.bufWrites.length = 0; log.destroyed = 0; };
  return { device: counted, log };
}

const scene = body => `<X3D profile='Full' version='4.1'><Scene>${body}</Scene></X3D>`;

async function open(xml) {
  const browser = runtime.createBrowser();
  await browser.loadString(xml, 'http://localhost/', 'http://localhost/world.x3d');
  const { device, log } = countingDevice();
  const view = new X3DWebGPUView(device, browser, 'rgba8unorm');
  browser.tick(0);
  log.clear();
  view.sync(true);
  const render = () => view.render(standIn(), standIn(), standIn(), 64, 64);
  const tick = t => { browser.tick(t); view.sync(); };
  return { browser, view, log, render, tick, close: () => { view.destroy(); browser.unload(); } };
}

const PIXELS = "<PixelTexture image='2 2 4 0xff0000ff 0x00ff00ff 0x0000ffff 0xffffffff'/>";
const textured = (x, def = 'M', texture = PIXELS) => `<Transform translation='${x} 0 0'><Shape><Appearance>
  <Material DEF='${def}'/>${texture}</Appearance><Box/></Shape></Transform>`;

test('items with the same image share one texture', async () => {
  const s = await open(scene(textured(0, 'A') + textured(3, 'B') + textured(-3, 'C')));
  try {
    assert.equal(s.log.textures.length, 1, 'three items, one upload');
    s.log.clear();
    s.view.sync(true);
    assert.equal(s.log.textures.length, 0, 'a full sync keeps it');
    assert.equal(s.log.destroyed, 0);
  } finally { s.close(); }
});

test('a material change keeps the texture', async () => {
  const s = await open(scene(textured(0)));
  try {
    s.log.clear();
    s.browser.node('M').set('diffuseColor', [1, 0, 0]);
    s.tick(1);
    assert.equal(s.log.textures.length, 0);
    assert.equal(s.log.texWrites.length, 0);
    assert.equal(s.log.destroyed, 0);
    assert.equal(s.view.texCache.size, 1);
  } finally { s.close(); }
});

// Spies the full item reads a sync makes.
function spyReads(view) {
  const reads = { material: 0, volume: 0 };
  for (const [key, name] of [['material', '_readMaterial'], ['volume', '_readVolume']]) {
    const read = view[name].bind(view);
    view[name] = (...args) => { reads[key]++; return read(...args); };
  }
  return reads;
}

const VOLUME = `<VolumeData dimensions='1 1 1'><ComposedTexture3D containerField='voxels'>
  <PixelTexture image='2 2 1 0 64 128 255'/><PixelTexture image='2 2 1 0 64 128 255'/>
  </ComposedTexture3D><OpacityMapVolumeStyle/></VolumeData>`;

test('a light change re-reads only the light lists', async () => {
  const s = await open(scene(`<DirectionalLight DEF='L' global='true'/>${textured(0, 'A')}${textured(3, 'B')}
    <Transform translation='-3 0 0'>${VOLUME}</Transform>`));
  try {
    s.render();
    const reads = spyReads(s.view);
    s.log.clear();
    s.browser.node('L').set('intensity', 0.5);
    s.tick(1);
    assert.deepEqual(reads, { material: 0, volume: 0 });
    assert.equal(s.log.textures.length + s.log.texWrites.length, 0);
    assert.ok([...s.view.items.values()].every(it => it.lights.length === 1));
    s.browser.node('L').set('on', false);
    s.tick(2);
    assert.ok([...s.view.items.values()].every(it => it.lights.length === 0));
  } finally { s.close(); }
});

test('moving a clipped item or a volume re-reads only its placement', async () => {
  const s = await open(scene(`<Group><ClipPlane plane='1 0 0 0'/><Transform DEF='T'>${textured(0)}</Transform></Group>
    <Transform DEF='V' translation='-3 0 0'>${VOLUME}</Transform>`));
  try {
    const item = () => [...s.view.items.values()].find(it => it.material);
    const reads = spyReads(s.view);
    s.log.clear();
    s.browser.node('T').set('translation', [2, 0, 0]);
    s.browser.node('V').set('translation', [-4, 0, 0]);
    s.tick(1);
    assert.deepEqual(reads, { material: 0, volume: 0 });
    assert.equal(s.log.textures.length + s.log.texWrites.length, 0);
    assert.equal(item().model[12], 2);
    assert.equal(item().clipCount, 1);
    assert.equal([...s.view.items.values()].find(it => it.volume).model[12], -4);
  } finally { s.close(); }
});

test('a re-read volume keeps its voxel atlas', async () => {
  const s = await open(scene(VOLUME));
  try {
    s.render();
    assert.ok([...s.view.items.values()][0].tex.atlas, 'the frame built the atlas');
    s.log.clear();
    s.view.sync(true);
    s.render();
    assert.equal(s.log.texWrites.length, 0, 'no voxels uploaded again');
    assert.equal(s.log.destroyed, 0);
  } finally { s.close(); }
});

// A 4 x 4 image for every URL, decoded after a turn of the event loop.
function stubImages(view) {
  view._fetchImage = async () => ({ width: 4, height: 4, rgba: new Uint8Array(64), alpha: false });
}

test('animated fog keeps a URL panorama drawn without uploading it again', async () => {
  const faces = ['front', 'back', 'left', 'right', 'top', 'bottom'].map(f => `${f}Url='"${f}.png"'`).join(' ');
  const s = await open(scene(`<Background ${faces}/><Fog DEF='F' visibilityRange='100'/>`));
  try {
    stubImages(s.view);
    s.view.decoded.clear();
    s.view.sync(true);
    await s.view.texturesReady();
    const atlas = s.view.layers[0].bgAtlas;
    assert.notEqual(atlas, s.view.white);
    s.render();
    s.log.clear();
    for (const [t, range] of [[1, 90], [2, 80], [3, 70]]) {
      s.browser.node('F').set('visibilityRange', range);
      s.tick(t);
      assert.equal(s.view.layers[0].bgAtlas, atlas, 'the atlas is there before the frame draws');
      s.render();
    }
    assert.equal(s.log.texWrites.length, 0);
    assert.equal(s.log.destroyed, 0);
  } finally { s.close(); }
});

test('a light change keeps the projector atlas', async () => {
  const s = await open(scene(`<TextureProjector DEF='P' global='true'>${PIXELS}</TextureProjector>${textured(0)}`));
  try {
    const atlas = s.view.projectorAtlas;
    assert.notEqual(atlas, s.view.white);
    s.render();
    s.log.clear();
    s.browser.node('P').set('intensity', 0.5);
    s.tick(1);
    assert.equal(s.view.projectorAtlas, atlas);
    assert.equal(s.log.texWrites.length, 0);
  } finally { s.close(); }
});

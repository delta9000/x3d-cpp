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
      log.bufWrites.push({ buffer, offset, data, bytes: size ?? data.byteLength - start }),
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

// Counts what a frame's command encoder is asked to do.
function countingEncoder() {
  const counts = { compute: 0, copyTexture: 0 };
  const encoder = new Proxy({}, { get: (_, key) => {
    if (key === 'beginComputePass') return () => { counts.compute++; return standIn(); };
    if (key === 'copyTextureToTexture') return () => { counts.copyTexture++; };
    return standIn()[key];
  } });
  return { encoder, counts };
}

const cube = color => `<ComposedCubeMapTexture containerField='CUBE'>${['front', 'back', 'left', 'right', 'top', 'bottom']
  .map(face => `<PixelTexture containerField='${face}Texture' image='1 1 3 ${color}'/>`).join('')}</ComposedCubeMapTexture>`;
const envLight = (def, color) => `<EnvironmentLight DEF='${def}' global='true'>
  ${cube(color).replace('CUBE', 'diffuseTexture')}${cube(color).replace('CUBE', 'specularTexture')}</EnvironmentLight>`;

test('a static EnvironmentLight is prepared once', async () => {
  const s = await open(scene(`${envLight('E', '0xff0000')}${envLight('F', '0x00ff00')}
    <Shape><Appearance><PhysicalMaterial/></Appearance><Box/></Shape>`));
  try {
    const { encoder, counts } = countingEncoder();
    const draw = () => s.view.render(encoder, standIn(), standIn(), 64, 64);
    draw();
    assert.deepEqual(counts, { compute: 4, copyTexture: 2 }, 'two projections, two cubes into the atlas');
    const data = s.view.envData, indices = s.view.envIndices;
    s.log.clear();
    for (const t of [1, 2]) { s.tick(t); draw(); }
    assert.deepEqual(counts, { compute: 4, copyTexture: 2 });
    assert.equal(s.view.envData, data);
    assert.equal(s.view.envIndices, indices);
    assert.equal(s.log.textures.length + s.log.texWrites.length, 0);
    s.browser.node('E').set('intensity', 0.5);
    s.tick(3);
    draw();
    assert.notEqual(s.view.envData, data, 'the light records are rebuilt');
    assert.deepEqual(counts, { compute: 4, copyTexture: 2 }, 'the images are not');
  } finally { s.close(); }
});

test('a generated cube map that redraws is projected again', async () => {
  const s = await open(scene(`<EnvironmentLight global='true'>
      <GeneratedCubeMapTexture containerField='diffuseTexture' update='ALWAYS' size='8'/></EnvironmentLight>
    <Shape><Appearance><PhysicalMaterial/></Appearance><Box/></Shape>`));
  try {
    const { encoder, counts } = countingEncoder();
    const draw = () => s.view.render(encoder, standIn(), standIn(), 64, 64);
    draw();
    const first = counts.compute;
    assert.ok(first > 0);
    s.tick(1);
    draw();
    assert.equal(counts.compute, first + 2);
  } finally { s.close(); }
});

test('an item leaving the frustum leaves the others\' uniforms alone', async () => {
  const box = (def, x) => `<Transform DEF='${def}' translation='${x} 0 0'>${textured(0, `${def}m`)}</Transform>`;
  const s = await open(scene(`<Viewpoint position='0 0 20'/>${box('A', -3)}${box('B', 0)}${box('C', 3)}`));
  try {
    const itemBytes = () => s.log.bufWrites.filter(w => w.buffer === s.view.itemBuf).reduce((n, w) => n + w.bytes, 0);
    s.render();
    const slot = itemBytes() / 3;
    assert.ok(slot > 0);
    s.log.clear();
    s.browser.node('A').set('translation', [-500, 0, 0]);
    s.tick(1);
    s.render();
    assert.equal(itemBytes(), 0, 'the culled item is not drawn and nothing moves slot');
    s.browser.node('A').set('translation', [-3, 0, 0]);
    s.tick(2);
    s.render();
    assert.equal(itemBytes(), slot, 'only the returning item is written');
  } finally { s.close(); }
});

test('Fog and Background edits outside the active layer reach the view', async () => {
  const layer = i => `<Layer><Fog DEF='F${i}' visibilityRange='10'/><Background DEF='B${i}'/>${textured(0, `M${i}`)}</Layer>`;
  const s = await open(scene(`<LayerSet activeLayer='1' order='1 2'>${layer(1)}${layer(2)}</LayerSet>`));
  try {
    s.browser.node('F2').set('visibilityRange', 20);
    s.tick(1);
    assert.deepEqual(s.view.layers.map(L => L.env.fogVisibilityRange), [10, 20]);
    s.browser.node('B2').set('transparency', 0.5);
    s.tick(2);
    assert.deepEqual(s.view.layers.map(L => L.env.transparency), [0, 0.5]);
    const kept = s.view.layers.map(L => L.env);
    s.tick(3);
    assert.ok(s.view.layers.every((L, i) => L.env === kept[i]), 'an unchanged environment is kept');
  } finally { s.close(); }
});

test('a TextureProjector edit alone reaches the view', async () => {
  const s = await open(scene(`<TextureProjector DEF='P' location='0 0 6' direction='0 0 -1'>${PIXELS}</TextureProjector>` + textured(0)));
  try {
    s.browser.node('P').set('location', [1, 0, 6]);
    s.tick(1);
    assert.deepEqual(Array.from(s.view.projectors[0].location), [1, 0, 6]);
    const [projector] = s.view.projectors, { img } = projector;
    s.browser.node('P').set('intensity', 0.5);
    s.tick(1.5);
    assert.equal(s.view.projectors[0], projector);
    assert.deepEqual([projector.intensity, projector.img === img], [0.5, true]);
    s.browser.node('P').set('on', false);
    s.tick(2);
    assert.equal(s.view.projectors.length, 0);
    assert.ok([...s.view.items.values()].every(it => !it.projectorMask));
  } finally { s.close(); }
});

test('a line pattern carries on along a polyline and starts afresh on the next one', async () => {
  const s = await open(scene(`<Shape><Appearance><UnlitMaterial/><LineProperties linetype='2'/></Appearance>
    <LineSet vertexCount='3 2'><Coordinate point='-1 0 0 0 0 0 1 0 0 -1 1 0 1 1 0'/></LineSet></Shape>`));
  try {
    s.render();
    const { data } = s.log.bufWrites.find(w => w.buffer === s.view.dashPool[0]);
    const [type, unit, follow, ...offsets] = data;
    assert.deepEqual([type, unit, follow, offsets.length], [2, 1, 1, 3]);
    assert.equal(offsets[0], 0);
    assert.ok(offsets[1] > 1, `the second segment starts ${offsets[1]} pixels in`);
    assert.equal(offsets[2], 0);
  } finally { s.close(); }
});

test('a view that drew a dashed line after another item can be destroyed', async () => {
  const s = await open(scene(textured(0) + `<Shape><Appearance><UnlitMaterial/><LineProperties linetype='2'/></Appearance>
    <IndexedLineSet coordIndex='0 1 -1'><Coordinate point='0 0 0 1 0 0'/></IndexedLineSet></Shape>`));
  s.render();
  s.close();
  assert.ok(s.view.destroyed);
});

// The mesh, texture words and texture of the only item.
const drawn = s => {
  const [it] = s.view.items.values(), words = it.tex.texRecord.words;
  return { mesh: it.mesh, texture: it.tex.texViews[0], volume: Array.from(new Float32Array(words.buffer, words.byteOffset + 240, 4)) };
};
const quad = (coordinates, texture = "<PixelTexture3D image='1 1 1 2 0 255'/>") => scene(`<Shape><Appearance><UnlitMaterial/>${texture}</Appearance>
  <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>${coordinates}</IndexedFaceSet></Shape>`);
const MULTI = children => `<MultiTextureCoordinate>${children}</MultiTextureCoordinate>`;
const COORD2 = "<TextureCoordinate point='0 0 1 0 0 1'/>", COORD3 = r => `<TextureCoordinate3D point='0 0 ${r} 1 0 ${r} 0 1 ${r}'/>`;
const COORD4 = (a, b, c) => `<TextureCoordinate4D point='0 0 0 ${a} 1 0 0 ${b} 0 1 0 ${c}'/>`;

test('a mesh carries each set of 3D coordinates that a channel can name', async () => {
  const cases = [
    ['', 0, 22], [COORD2, 0, 22], [COORD3(0.5), 0b1111, 22],
    [MULTI(COORD2 + COORD3(0.5)), 0b1110, 22],
    [MULTI(COORD3(0.25) + COORD2 + COORD3(0.75)), 0b1101, 35],
    [MULTI(COORD3(0.25) + COORD3(0.75)), 0b1111, 35],
    [COORD4(2, 2, 2), 0b1111, 22], [COORD4(1, 1, 2), 0b101111, 35], [MULTI(COORD2 + COORD4(1, 1, 2)), 0b101110, 35],
  ];
  for (const [coordinates, coords3, stride] of cases) {
    const s = await open(quad(coordinates));
    try {
      const { mesh } = drawn(s);
      assert.deepEqual([mesh.coords3, mesh.stride, mesh.vb.size], [coords3, stride, 3 * stride * 4], coordinates);
      s.render();
    } finally { s.close(); }
  }
});

const nrrd = (w, h, d) => new Uint8Array(Buffer.concat([
  Buffer.from(`NRRD0004\ntype: uchar\ndimension: 3\nsizes: ${w} ${h} ${d}\nencoding: raw\n\n`), Buffer.alloc(w * h * d, 7)]));
async function withFiles(files, run) {
  const { fetch } = globalThis;
  globalThis.fetch = async url => files[new URL(url).pathname.slice(1)] ? new Response(files[new URL(url).pathname.slice(1)]) : new Response('', { status: 404 });
  try { await run(); } finally { globalThis.fetch = fetch; }
}

test('an ImageTexture3D file fills as many layers as its slices need', () =>
  withFiles({ 'small.nrrd': nrrd(4, 3, 2), 'tall.nrrd': nrrd(2, 100, 90), 'wide.nrrd': nrrd(8193, 1, 1) }, async () => {
    for (const [name, size, volume] of [['small', [4, 6, 1], [4, 3, 2, 2]], ['tall', [2, 8100, 2], [2, 100, 90, 81]]]) {
      const s = await open(quad('', `<ImageTexture3D url='"missing.nrrd" "${name}.nrrd"'/>`));
      try {
        assert.equal(drawn(s).texture, s.view.white, 'white until the file is there');
        await s.view.texturesReady();
        const { texture, volume: words } = drawn(s);
        assert.deepEqual([texture.width, texture.height, texture.depthOrArrayLayers], size);
        assert.deepEqual(words, volume);
        assert.equal(s.log.texWrites.reduce((a, b) => a + b), volume[0] * volume[1] * volume[2] * 4);
        s.log.clear();
        s.view.sync(true);
        assert.equal(drawn(s).texture, texture);
        assert.equal(s.log.textures.length, 0, 'a full sync keeps it');
      } finally { s.close(); }
    }
    const s = await open(quad('', "<ImageTexture3D url='wide.nrrd'/>"));
    try {
      await s.view.texturesReady();
      assert.equal(drawn(s).texture, s.view.white, 'a volume that the device cannot hold stays white');
    } finally { s.close(); }
  }));

test('a volume item loads its voxel files', () =>
  withFiles({ 'voxels.nrrd': nrrd(4, 3, 2) }, async () => {
    const s = await open(scene("<VolumeData><ImageTexture3D containerField='voxels' url='voxels.nrrd'/></VolumeData>"));
    try {
      const [it] = s.view.items.values();
      s.render();
      assert.equal(it.vres, null, 'nothing to draw yet');
      await s.view.texturesReady();
      const { w, h, d, comps } = it.volume.textures[it.volume.voxels];
      assert.deepEqual([w, h, d, comps], [4, 3, 2, 1]);
      s.render();
      assert.ok(it.vres);
    } finally { s.close(); }
  }));

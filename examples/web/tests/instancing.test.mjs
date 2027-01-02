// Instanced drawing on a no-op device: the draw calls a frame records, the item slot each
// instance reads, and the batch planner's drawing order against every pair that can tie.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeDevice, standIn, page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { X3DWebGPUView } = await page('x3d-webgpu.js');
const { BatchPlan } = await page('webgpu/batches.js');
const { C } = await page('x3d_c.js');
const { ITEM_BYTES } = await page('webgpu/layout.js');
const runtime = await loadRuntime();

const scene = body => `<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 100'/>${body}</Scene></X3D>`;
const shape = (x, { geometry = "<Box/>", def = `T${x}`, y = 0, scale = '1 1 1', material = "diffuseColor='1 0 0'", more = '' } = {}) =>
  `<Transform DEF='${def}' translation='${x} ${y} 0' scale='${scale}'><Shape><Appearance>
  <Material DEF='${def}m' ${material}/>${more}</Appearance>${geometry}</Shape></Transform>`;
const optional = (def, body) => `<Switch DEF='${def}' whichChoice='0'>${body}</Switch>`;
const row = (n, options = {}) => Array.from({ length: n }, (_, i) => shape(4 * (i - (n >> 1)), options)).join('');

async function open(xml, limits = {}) {
  const browser = runtime.createBrowser();
  await browser.loadString(xml, 'http://localhost/', 'http://localhost/world.x3d');
  const device = fakeDevice(), writes = [], data = new Map();
  const queue = new Proxy({ writeBuffer(buffer, offset, source, start = 0, size) {
    // writeBuffer counts elements of a typed array and bytes of an ArrayBuffer.
    const unit = source.BYTES_PER_ELEMENT ?? 1, bytes = new Uint8Array(source.buffer ?? source,
      (source.byteOffset ?? 0) + start * unit, size === undefined ? undefined : size * unit);
    if (!data.has(buffer)) data.set(buffer, new Uint8Array(buffer.size));
    data.get(buffer).set(bytes, offset);
    writes.push({ buffer, offset, bytes: bytes.length });
  } }, { get: (t, k) => t[k] ?? standIn() });
  const view = new X3DWebGPUView(new Proxy(device, { get: (t, k) => k === 'queue' ? queue
    : k === 'limits' ? new Proxy(device.limits, { get: (l, name) => limits[name] ?? l[name] }) : t[k] }), browser, 'rgba8unorm');
  browser.tick(0);
  view.sync(true);
  // The surface draws of one frame, with the item each instance reads.
  const render = () => {
    writes.length = 0;
    const draws = [];
    const encoder = new Proxy({}, { get: (_, key) => key !== 'beginRenderPass' ? standIn()[key] : () => {
      const vertex = [];
      let item = null;
      const record = (count, instances, first) => {
        if (item === null) return;        // the depth clear and Background
        const floats = slot => new Float32Array(data.get(view.itemBuf).buffer, slot * ITEM_BYTES, ITEM_BYTES / 4);
        const slots = item === 'array' ? [...new Uint32Array(data.get(vertex[1]).buffer, 4 * first, instances)] : [item];
        draws.push({ count, instanced: item === 'array', slots, x: slots.map(s => floats(s)[12]), red: slots.map(s => floats(s)[32]) });
      };
      return new Proxy({
        setVertexBuffer(i, buffer) { vertex[i] = buffer; },
        setBindGroup(i, group, offsets, start) { if (i === 1) item = offsets ? offsets[start] / ITEM_BYTES : 'array'; },
        draw: (count, instances = 1, _v, first = 0) => record(count, instances, first),
        drawIndexed: (count, instances = 1, _i, _v, first = 0) => record(count, instances, first),
      }, { get: (t, k) => t[k] ?? standIn() });
    } });
    view.render(encoder, standIn(), standIn(), 64, 64);
    return draws;
  };
  return { browser, view, writes, render, tick: t => { browser.tick(t); view.sync(); },
    close: () => { view.destroy(); browser.unload(); } };
}
async function using(xml, run, limits) {
  const s = await open(xml, limits);
  try { await run(s); } finally { s.close(); }
}
const instances = draws => draws.map(d => d.slots.length);

test('repeated meshes draw once per mesh', () => using(
  scene(Array.from({ length: 12 }, (_, i) => shape(4 * (i - 6), { geometry: i % 2 ? '<Box/>' : '<Sphere/>' })).join('')), s => {
    const draws = s.render();
    assert.deepEqual(instances(draws), [6, 6]);
    assert.ok(draws.every(d => d.instanced));
    assert.deepEqual(draws.map(d => d.x), [[-24, -16, -8, 0, 8, 16], [-20, -12, -4, 4, 12, 20]], 'scene order inside a batch');
  }));

test('an unchanged frame uploads neither items nor slots', () => using(scene(row(5)), s => {
  s.render();
  s.render();
  assert.equal(s.writes.length, 0);
  s.tick(1);
  s.render();
  assert.equal(s.writes.length, 0);
}));

test('moving, recolouring, removing and adding one instance reaches the draw', () => using(
  scene(optional('S', shape(-8)) + shape(-4) + shape(0) + shape(4)), s => {
    assert.deepEqual(s.render()[0].x, [-8, -4, 0, 4]);
    s.browser.node('T-4').set('translation', [-5, 0, 0]);
    s.browser.node('T0m').set('diffuseColor', [0.5, 0, 0]);
    s.tick(1);
    let draws = s.render();
    assert.equal(draws.length, 1);
    assert.deepEqual(draws[0].x, [-8, -5, 0, 4]);
    assert.deepEqual(draws[0].red, [1, 1, 0.5, 1]);
    assert.deepEqual(s.writes.map(w => [w.buffer === s.view.itemBuf, w.bytes]), [[true, 2 * ITEM_BYTES]], 'two slots, no slot list');
    s.browser.node('T-8').set('scale', [-1, 1, 1]);
    s.browser.node('T4').set('translation', [500, 0, 0]);
    s.tick(2);
    draws = s.render();
    assert.deepEqual(draws.flatMap(d => d.x), [-8, -5, 0], 'the culled instance is not drawn');
    s.browser.node('T4').set('translation', [4, 0, 0]);
    s.browser.node('S').set('whichChoice', -1);
    s.tick(3);
    assert.deepEqual(s.render().flatMap(d => d.x), [-5, 0, 4]);
    s.browser.node('S').set('whichChoice', 0);
    s.tick(4);
    assert.deepEqual(s.render().flatMap(d => d.x), [-8, -5, 0, 4], 'the shape returns to its place in the scene');
  }));

test('surfaces that enter the scene draw where a fresh load draws them', async () => {
  const clear = { material: "diffuseColor='1 0 0' transparency='0.5'" };
  const world = choice => scene(shape(-20) + `<Switch DEF='S' whichChoice='${choice}'>` +
    `<Group>${shape(-12, { geometry: '<Sphere/>' })}${shape(-8, clear)}</Group></Switch>` + shape(-4, clear) + shape(0, { geometry: '<Cone/>' }));
  let loaded;
  await using(world(0), s => { loaded = s.render().flatMap(d => d.x); });
  assert.deepEqual(loaded, [-20, -12, 0, -8, -4], 'blended surfaces at one depth keep the scene order');
  await using(world(-1), s => {
    s.render();
    s.browser.node('S').set('whichChoice', 0);
    s.tick(1);
    assert.deepEqual(s.render().flatMap(d => d.x), loaded);
  });
});

test('a mirrored instance keeps its front faces', () => using(scene(shape(-4) + shape(0) + shape(4, { scale: '-1 1 1' })), s => {
  const windings = [], pipeline = s.view._pipeline;
  s.view._pipeline = function (topology, solid, ccw, ...rest) { windings.push(ccw); return pipeline.call(this, topology, solid, ccw, ...rest); };
  assert.deepEqual(s.render().map(d => d.x), [[-4, 0], [4]]);
  assert.deepEqual(windings, [true, false]);
  windings.length = 0;
  s.browser.node('T0').set('scale', [1, -1, 1]);
  s.tick(1);
  assert.deepEqual(s.render().map(d => d.x), [[-4], [0, 4]], 'a kept plan notices');
  assert.deepEqual(windings, [true, false]);
}));

const PIXELS = "<PixelTexture image='1 2 3 0xff0000 0x00ff00'/>";
test('blended, differently textured, lit-by-capture-path, line and point items keep their own draws', () => using(scene(
  shape(-20) + shape(-16) + shape(-12, { material: "transparency='0.5'" }) + shape(-8, { material: "transparency='0.5'" }) +
  shape(-4, { more: PIXELS }) + shape(0, { more: PIXELS.replace('0xff0000', '0x0000ff') }) +
  shape(4, { more: "<FillProperties hatchStyle='3'/>" }) + shape(8, { more: "<FillProperties hatchStyle='3'/>" }) +
  shape(12, { geometry: "<IndexedLineSet coordIndex='0 1 -1'><Coordinate point='0 0 0 1 0 0'/></IndexedLineSet>" }) +
  shape(16, { geometry: "<PointSet><Coordinate point='0 0 0'/></PointSet>" }) + shape(20)), s => {
    const draws = s.render(), at = x => draws.find(d => d.x.includes(x));
    assert.deepEqual(at(-20).x, [-20, -16, 4, 8], 'materials and hatching are item data');
    for (const x of [-12, -8]) { assert.deepEqual(at(x).x, [x]); assert.ok(!at(x).instanced); }
    for (const x of [-4, 0]) assert.deepEqual(at(x).x, [x], 'different images');
    assert.ok(!at(12).instanced);
    assert.deepEqual(at(20).x, [20], 'opaque lines and points are not crossed');
  }));

test('items with equal images and sampling share a call and a texture group', () => using(scene(
  shape(-8, { more: PIXELS }) + shape(-4, { more: PIXELS }) + shape(0, { more: PIXELS }) +
  optional('S', shape(4, { more: PIXELS.replace('<PixelTexture', "<PixelTexture repeatS='false'") }))), s => {
    assert.deepEqual(s.render().map(d => d.x), [[-8, -4, 0], [4]]);
    assert.equal(s.view.texGroups.size, 2);
    s.browser.node('S').set('whichChoice', -1);
    s.tick(1);
    assert.deepEqual(s.render().map(d => d.x), [[-8, -4, 0]]);
    assert.equal(s.view.texGroups.size, 1, 'the unused group is freed');
  }));

test('touching boxes of different meshes keep scene order', () => using(scene(
  shape(0, { def: 'A' }) + shape(0, { def: 'B', y: 0.5, geometry: "<Box size='1 1 2'/>" }) + shape(0, { def: 'C', y: 1 }) +
  shape(10, { def: 'D' })), s => {
    const draws = s.render();
    assert.deepEqual(draws.map(d => d.x), [[0], [0], [0, 10]]);
  }));

for (const [name, limits] of Object.entries({
  'a small storage binding': { maxStorageBufferBindingSize: 1024 },
  'too few storage buffers': { maxStorageBuffersPerShaderStage: 5 },
})) test(`${name} falls back to a draw per item`, () => using(scene(row(4)), s => {
  const draws = s.render();
  assert.deepEqual(instances(draws), [1, 1, 1, 1]);
  assert.ok(draws.every(d => !d.instanced));
}, limits));

test('planned order keeps every pair of touching boxes in scene order', () => {
  let seed = 1;
  const random = () => (seed = Math.imul(seed, 48271) >>> 0) / 2 ** 32;
  const eye = [0, 0, 0], margin = { scale: 0, constant: 0.01 }, rect = { x: 0, y: 0, width: 1, height: 1 };
  let merged = 0, kept = 0, rebuilt = 0;
  for (let round = 0; round < 200; round++) {
    const span = 2 + 60 * random(), n = 2 + Math.floor(120 * random());
    const regions = [rect, { ...rect, x: 1 }];
    const meshes = Array.from({ length: 4 }, (_, i) => {
      const size = i === 3 ? 20 : 0.2 + random();
      return { topology: C.X3D_TOPOLOGY_TRIANGLES, lo: [-size, -size, -size], hi: [size, size, size] };
    });
    const line = { topology: C.X3D_TOPOLOGY_LINES, lo: [0, 0, 0], hi: [1, 1, 1] };
    const place = () => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, ...Array.from({ length: 3 }, () => Math.round(4 * span * random()) / 4)];
    const all = Array.from({ length: n }, (_, slot) => {
      const kind = random(), mesh = kind < 0.02 ? line : meshes[kind < 0.05 ? 3 : Math.floor(3 * random())];
      return { slot, texGroup: random() < 0.3 ? 'a' : 'b', scissor: { ...rect }, region: regions[round % 5 === 0 && slot > n / 2 ? 1 : 0],
        instanced: mesh !== line && random() < 0.95, it: { mesh, model: place() } };
    });
    const touch = (a, b) => [0, 1, 2].every(r => a.it.model[12 + r] + a.it.mesh.lo[r] <= b.it.model[12 + r] + b.it.mesh.hi[r] + 0.02 &&
      b.it.model[12 + r] + b.it.mesh.lo[r] <= a.it.model[12 + r] + a.it.mesh.hi[r] + 0.02);
    const plan = new BatchPlan(), out = new Uint32Array(n);
    for (let frame = 0; frame < 6; frame++) {
      // Cull some, move a few, then plan or keep the plan as the renderer does.
      const draws = all.filter(() => frame === 0 || random() < 0.8);
      if (frame) for (const d of draws) if (random() < 0.05) d.it = { ...d.it, model: place() };
      let built = false;
      const calls = plan.calls(draws, draws.length, () => { built = true; return all; }, eye, margin, out), position = new Map();
      for (const { draw, first, count } of calls) for (let k = 0; k < (count || 1); k++) {
        const d = count ? all[out[first + k]] : draw;
        assert.ok(!position.has(d.slot));
        if (count) assert.ok(d.instanced && d.it.mesh === draw.it.mesh && d.texGroup === draw.texGroup && d.region === draw.region);
        position.set(d.slot, position.size);
      }
      assert.equal(position.size, draws.length);
      if (built) rebuilt++; else kept++;
      merged += draws.length - calls.length;
      for (let i = 0; i < draws.length; i++) for (let j = i + 1; j < draws.length; j++) {
        const a = draws[i], b = draws[j];
        if (a.it.mesh === line || b.it.mesh === line || a.region !== b.region || touch(a, b))
          assert.ok(position.get(a.slot) < position.get(b.slot), `round ${round} frame ${frame}: ${a.slot} and ${b.slot}`);
      }
    }
  }
  assert.ok(merged > 1000 && kept > 500 && rebuilt > 200, `${merged} merged, ${kept} kept, ${rebuilt} rebuilt`);
});

test('equal meshes of different nodes share an upload until the last item goes', () => using(
  scene(optional('A', shape(-8)) + optional('B', shape(-4)) + optional('C', shape(4, { geometry: "<Box size='2 2 3'/>" }))), s => {
    const uploads = () => new Set(Array.from(s.view.items.values(), it => it.mesh)).size;
    assert.equal(uploads(), 2);
    assert.equal(s.view.meshes.size, 2);
    const hide = def => s.browser.node(def).set('whichChoice', -1);
    hide('A');                                     // the node the shared upload was read from
    s.tick(1);
    assert.deepEqual(s.render().map(d => d.x), [[-4], [4]]);
    hide('B');
    s.tick(2);
    assert.equal(s.view.meshes.size, 1);
    assert.equal(s.view.sharedMeshes.size, 1);
    hide('C');
    s.tick(3);
    assert.equal(s.view.meshes.size, 0);
    assert.equal(s.view.sharedMeshes.size, 0);
    assert.equal(s.view.sharedMeshBytes, 0);
  }));

const spot = (x = 0) => `<SpotLight DEF="Lamp" global="true" shadows="true" location="${x} 0 30" direction="0 0 -1"
  radius="80" beamWidth="0.7" cutOffAngle="1"/>`;
const storage = { maxStorageBuffersInVertexStage: 8 };

for (const samples of [1, 4]) {
  test(`shadowed rows retain placements and sample order at ${samples}x`, () => using(scene(spot() +
    row(4) + shape(16, { geometry: '<Sphere/>' }) + shape(20, { geometry: '<Sphere/>' })), s => {
    s.view.samples = samples;
    const draws = s.render();
    const positions = [[-8, -4, 0, 4], [16, 20]];
    assert.deepEqual(draws.map(d => d.x), [...positions, ...positions.map(xs => xs.flatMap(x => Array(samples).fill(x)))]);
    assert.deepEqual(s.view.drawStats, { shadowFaces: 1, emptyFacesSkipped: 0, shadowDraws: 2, surfaceDraws: 2, captureDraws: 2 });
    s.browser.node('T0').set('translation', [2, 0, 0]);
    s.tick(1);
    const moved = s.render();
    assert.deepEqual(moved[0].x, [-8, -4, 2, 4]);
    assert.deepEqual(moved[2].x, moved[0].x.flatMap(x => Array(samples).fill(x)));
  }, storage));
}

test('a spotlight leaves the scene and returns without stale faces or a change in sample evaluation', () =>
  using(scene(spot() + row(6)), s => {
    for (const [t, x] of [0, 200, 0].entries()) {
      s.browser.node('Lamp').set('location', [x, 0, 30]);
      s.tick(t);
      s.render();
      // Returning to the original pose can reuse the untouched depth layer.
      const faces = t === 0 ? 1 : 0;
      assert.deepEqual(s.view.drawStats, { shadowFaces: faces, emptyFacesSkipped: x ? 1 : 0, shadowDraws: faces, surfaceDraws: 1, captureDraws: 1 });
    }
  }, storage));

test('a point light keeps all six faces and batches only the visible casters of each', () =>
  using(scene('<PointLight global="true" shadows="true" location="0 0 30" radius="80"/>' + row(4)), s => {
    const draws = s.render();
    assert.equal(s.view.drawStats.shadowFaces, 6);
    assert.equal(s.view.drawStats.shadowDraws, 1);
    assert.deepEqual(draws[0].x, [-8, -4, 0, 4]);
  }, storage));

test('masked casters stay separate and mirrored placements split only the colour batch', () => using(scene(spot() +
  row(3) + shape(8, { scale: '-1 1 1' }) + row(2).replaceAll('<Appearance>', '<Appearance alphaMode="MASK">').replaceAll("DEF='T", "DEF='M")), s => {
  s.render();
  assert.equal(s.view.drawStats.shadowDraws, 3);
  assert.equal(s.view.drawStats.surfaceDraws, 2);
}, storage));

test('low storage limits retain individual shadow and capture bindings', () => using(scene(spot() + row(4)), s => {
  assert.ok(s.render().every(d => !d.instanced));
  assert.equal(s.view.drawStats.shadowDraws, 4);
  assert.equal(s.view.drawStats.captureDraws, 4);
}, { maxStorageBuffersPerShaderStage: 5 }));

test('1,024 repeated boxes cost one surface call and one call for a populated spotlight', () => {
  const boxes = Array.from({ length: 1024 }, (_, i) =>
    shape((i % 32 - 15.5) * 2.2, { def: 'Box' + i, y: ((i >> 5) - 15.5) * 2.2 })).join('');
  return using(scene(spot() + boxes), s => {
    s.view.samples = 4;
    const draws = s.render();
    assert.equal(draws.length, 2);
    assert.equal(draws[1].slots.length, 4096);
    assert.equal(new Set(draws[0].slots).size, 1024);
    assert.equal(s.view.drawStats.shadowDraws, 1);
    s.browser.node('Lamp').set('location', [200, 0, 30]);
    s.tick(1);
    assert.equal(s.render().length, 1);
    assert.equal(s.view.drawStats.emptyFacesSkipped, 1);
  }, storage);
});

test('the capture path can fall back independently of the depth pass', () => using(scene(spot() + row(4)), s => {
  const draws = s.render();
  assert.deepEqual(instances(draws), [4, 1, 1, 1, 1]);
  assert.equal(s.view.drawStats.captureDraws, 4);
}, { maxStorageBuffersInVertexStage: 3 }));

test('a second light and animated placements get distinct shadow slot ranges', () =>
  using(scene(spot() + spot(4).replace('Lamp', 'Lamp2') + row(4)), s => {
    const draws = s.render();
    assert.equal(s.view.drawStats.shadowFaces, 2);
    assert.deepEqual(s.render().map(d => d.x), [[-8, -4, 0, 4]]);
    assert.equal(s.view.drawStats.shadowFaces, 0);
    assert.equal(s.view.drawStats.shadowDraws, 0);
    assert.deepEqual(draws.map(d => d.x), Array(3).fill([-8, -4, 0, 4]));
    s.browser.node('Lamp').set('location', [200, 0, 30]);
    s.browser.node('T0').set('translation', [1, 0, 0]);
    s.tick(1);
    assert.deepEqual(s.render().map(d => d.x), Array(2).fill([-8, -4, 1, 4]));
    assert.equal(s.view.drawStats.shadowFaces, 1);
    assert.equal(s.view.drawStats.emptyFacesSkipped, 1);
  }, storage));

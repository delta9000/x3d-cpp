// Exercise the generated binding and real sync path with a material-only delta.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

const site = resolve(process.env.X3D_WEB_SITE || 'build-web/compile/site');
const { bind, C } = await import(pathToFileURL(resolve(site, 'x3d_c.js')));
const { X3DWebGPUView: View } = await import(pathToFileURL(resolve(site, 'webgpu/view.js')));
globalThis.GPUBufferUsage ??= { STORAGE: 128, COPY_DST: 8 };
const base = () => ({ topology: C.X3D_TOPOLOGY_TRIANGLES, count: 3 });

test('optional frames require both ABI minor 32 and the export', () => {
  for (const [minor, accessor] of [[31, undefined], [31, assert.fail], [32, undefined]]) {
    const b = bind({ _malloc: () => 8, _free() {}, HEAPU32: new Uint32Array(8), _x3d_abi_minor: () => minor, _x3d_session_item_normal_frames: accessor });
    const mesh = base();
    assert.equal(Object.assign(Object.create(View.prototype), { browser: { b } })._normalMesh(1, mesh), mesh);
  }
});

test('material edits release superseded frames after the last user', () => {
  const heap = new ArrayBuffer(1024);
  const mesh = base(), items = new Map([[1, { mesh }], [2, { mesh }]]);
  let ptr = 32, active = 0, sweeps = 0, mapping = 1, material = [1, 2];
  const M = {
    HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
    _malloc: n => (ptr += n), _free() {}, _x3d_abi_minor: () => 32,
    _x3d_session_item_normal_frame_key(_, id, out) { M.HEAPU32[out >> 2] = mapping; return 0; },
    _x3d_session_item_normal_frames(_, id, out, len) {
      if (!mapping) return 0;
      M.HEAPU32[out >> 2] = 8;
      M.HEAPU32[len >> 2] = 1;
      M.HEAPF32.set([1, mapping / 4, 1, 0], 2);
      return 0;
    },
  };
  const browser = {
    M, b: bind(M), _check: code => assert.equal(code, 0),
    delta: () => ({ added: [], removed: [], geometry: [], material, skin: [], transform: [] }),
    itemInfo: () => ({ role: C.X3D_ITEM_ROLE_VISUAL, clip_planes: [], kind: C.X3D_ITEM_KIND_MESH }),
    browserOption() {}, itemTransform() {}, layers: () => [], _read: () => ({}),
  };
  const view = Object.assign(Object.create(View.prototype), {
    browser, items, layers: [], meshAliases: new Map(), meshes: new Map([[0, mesh]]),
    device: {
      limits: { maxStorageBufferBindingSize: 1024 }, queue: { writeBuffer() {} },
      createBuffer() { active++; return { destroy() { active--; } }; },
    },
    _sweepMeshes() { sweeps++; View.prototype._sweepMeshes.call(this); },
    _primGroup() {}, _sweepTextures() {}, _releaseItem() {}, _itemLights() {},
    _readMaterial: () => ({ material: {} }), _readProgram() {}, _itemTextures() {},
    _readBoxes() {}, _readCaptures() {}, _readEnvironmentLights() {}, _readProjectors() {},
  });
  view.sync();
  assert.equal(active, 1);
  material = [1];
  for (mapping of [2, 3, 4]) {
    view.sync();
    assert.equal(active, 2, 'second item keeps only the original mapping');
  }
  const before = sweeps;
  view.sync();
  assert.equal(sweeps, before, 'unchanged mapping needs no sweep');
  mapping = 0;
  view.sync();
  assert.equal(active, 1);
  material = [2];
  view.sync();
  assert.equal(active, 0);
});

test('an uncached frame stream uses bounded scratch and the correct last upload offset', () => {
  const heap = new ArrayBuffer(300000), sizes = [], writes = [];
  const M = {
    HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
    _malloc(n) { sizes.push(n); return sizes.length * 8; }, _free() {}, _x3d_abi_minor: () => 32,
    _x3d_session_item_normal_frame_key(_, id, out) { M.HEAPU32[out >> 2] = 1; return 0; },
    _x3d_session_item_normal_frames(_, id, out, len) {
      M.HEAPU32[len >> 2] = 16385;
      return 0;
    },
    _x3d_session_item_normal_frame_range(_, id, first, count, ptr) {
      M.HEAPF32[ptr >> 2] = first;
      return 0;
    },
  };
  const view = Object.assign(Object.create(View.prototype), {
    browser: { M, b: bind(M), _check: code => assert.equal(code, 0) },
    device: {
      limits: { maxStorageBufferBindingSize: 300000 }, createBuffer: d => d,
      queue: { writeBuffer: (_, offset, data) => writes.push([offset, data[0], data.length]) },
    },
    _primGroup() {},
  });
  const mapped = view._normalMesh(1, { ...base(), count: 3 * 16385 });
  assert.equal(mapped.frameBuffer.size, 16 * 16385);
  assert.equal(Math.max(...sizes), 16 * 16384);
  assert.deepEqual(writes, [[0, 0, 65536], [262144, 16384, 4]]);
});

test('uncached USE shares one upload and range failures preserve the last committed frame', () => {
  const heap = new ArrayBuffer(270000), bytes = 65536 * 16;
  const mesh = { ...base(), count: 65536 * 3 };
  const ids = Array.from({ length: 32 }, (_, i) => i + 1);
  let live = 0, peak = 0, reads = 0, fail = false, revision = 1, removed = [];
  const M = {
    HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
    _x3d_session_local_fog_count() { return 0; },
    _malloc(n) { return n === 8 ? (this.ptr += n) : 256; }, _free() {}, _x3d_abi_minor: () => 32,
    _x3d_session_item_normal_frames(_, id, out, len) {
      M.HEAPU32[len >> 2] = bytes / 16;
      return 0;
    },
    _x3d_session_item_normal_frame_key(_, id, out) {
      M.HEAPU32[out >> 2] = 1;
      M.HEAPU32[(out >> 2) + 1] = revision + (fail && id === 2 ? 1 : 0);
      return 0;
    },
    _x3d_session_item_normal_frame_range(_, id, first, n, ptr) {
      reads++;
      if (fail && id === 2 && first) return 1;
      M.HEAPF32[ptr >> 2] = revision;
      return 0;
    },
  };
  const b = bind(M), scope = b.scoped;
  b.scoped = f => { M.ptr = 8; return scope(f); };
  const browser = {
    M, b, _check(code) { if (code) throw new Error('range failure'); },
    delta: full => ({ added: full ? ids : [], removed, geometry: [], material: ids.filter(i => !removed.includes(i)),
      skin: [], transform: [] }),
    itemInfo: () => ({ role: C.X3D_ITEM_ROLE_VISUAL, clip_planes: [], kind: C.X3D_ITEM_KIND_MESH }),
    browserOption() {}, itemTransform() {}, layers: () => [], lights: () => [], viewpoints: () => [],
    _read: () => ({}),
  };
  const view = Object.assign(Object.create(View.prototype), {
    browser, items: new Map(ids.map(id => [id, { mesh }])), layers: [], meshAliases: new Map(),
    meshes: new Map([[0, mesh]]), _mesh: () => mesh, _destroyMesh() {},
    device: {
      limits: { maxStorageBufferBindingSize: bytes }, queue: { writeBuffer() {} },
      createBuffer({ size }) {
        live += size;
        peak = Math.max(peak, live);
        return { destroy() { live -= size; } };
      },
    },
    _primGroup() {}, _sweepTextures() {}, _releaseItem() {}, _itemLights() {},
    _readMaterial: () => ({ material: {} }), _readProgram() {}, _itemTextures() {},
    _readBoxes() {}, _readCaptures() {}, _readEnvironmentLights() {}, _readProjectors() {},
  });
  view.sync();
  assert.equal(live, bytes);
  const committed = view.items.get(1);
  view.sync();
  assert.equal(peak, bytes);
  assert.equal(reads, 4);
  assert.equal(view.items.get(2).mesh, committed.mesh);
  revision++;
  fail = true;
  const previous = view.items.get(1);
  for (let i = 0; i < 64; ++i) {
    assert.throws(() => view.sync(), /range failure/);
    assert.equal(live, bytes);
    assert.equal(view.items.get(1), previous);
  }
  fail = false;
  view.sync();
  assert.notEqual(view.items.get(1).mesh, committed.mesh);
  assert.equal(live, bytes);
  removed = ids.slice(1);
  view.sync();
  assert.equal(live, bytes);
  removed = ids;
  view.sync();
  assert.equal(live, 0);
});

test('frame storage is shared across large placement batches, even without a borrowed address', () => {
  for (const [placements, triangles] of [[10000, 2], [128, 16385]]) {
    const heap = new ArrayBuffer(270000);
    let live = 0, writes = 0, revision = 0;
    const M = {
      HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
      _malloc(n) { return n === 8 ? (this.ptr += n) : 256; }, _free() {}, _x3d_abi_minor: () => 32,
      _x3d_session_item_normal_frames(_, id, out, len) {
        M.HEAPU32[len >> 2] = triangles;
        return 0;
      },
      _x3d_session_item_normal_frame_key(_, id, out) {
        M.HEAPU32[out >> 2] = 7;
        M.HEAPU32[(out >> 2) + 1] = revision;
        return 0;
      },
      _x3d_session_item_normal_frame_range() { return 0; },
    };
    const b = bind(M), scope = b.scoped;
    b.scoped = f => { M.ptr = 8; return scope(f); };
    const view = Object.assign(Object.create(View.prototype), {
      browser: { b, M, _check: code => assert.equal(code, 0) }, _primGroup() {},
      meshes: new Map(), items: new Map(),
      device: {
        limits: { maxStorageBufferBindingSize: 1 << 27 },
        createBuffer({ size }) { live += size; return { size, destroy() { live -= size; } }; },
        queue: { writeBuffer() { writes++; } },
      },
    });
    const ids = new Set(Array.from({ length: placements }, (_, i) => i));
    const geometry = { ...base(), count: triangles * 3 };
    for (revision of [1, 1, 2]) {
      const batch = view._prepareNormalFrames(ids);
      for (const id of ids) view.items.set(id, { mesh: view._normalMesh(id, geometry, batch) });
      view._sweepMeshes();
      assert.equal(live, triangles * 16);
      assert.equal(writes, revision * Math.ceil(triangles / 16384));
      assert.equal(geometry.mappings.length, 1);
    }
    view.items.clear();
    view._sweepMeshes();
    assert.equal(live, 0);
  }
});

test('storage partitions preserve triangle order, offsets and nonlocal indices', () => {
  const limit = 134217728, align = 256, writes = [];
  let live = 0;
  const view = Object.assign(Object.create(View.prototype), {
    shared: {}, solidDash: { size: 16 },
    device: {
      limits: { maxStorageBufferBindingSize: limit, minStorageBufferOffsetAlignment: align },
      createBuffer({ size }) { live++; return { size, destroy() { live--; } }; },
      queue: { writeBuffer(_, offset, data) { writes.push(data); } },
      createBindGroup({ entries }) {
        for (const { resource: r } of entries) {
          assert.ok((r.size ?? r.buffer.size) <= this.limits.maxStorageBufferBindingSize);
          assert.equal((r.offset ?? 0) % this.limits.minStorageBufferOffsetAlignment, 0);
          assert.ok((r.offset ?? 0) + (r.size ?? r.buffer.size) <= r.buffer.size);
        }
        return entries.map(e => e.resource);
      },
    },
  });
  for (const [triangles, split] of [[500000, false], [520000, true]]) {
    const bytes = triangles * 3 * 88;
    const mesh = { stride: 22, vb: { size: bytes }, ib: { size: triangles * 12 } };
    const stream = { count: triangles, buffer: { size: triangles * 16 } };
    const result = view._frameParts(mesh, stream);
    assert.equal(!!result, split);
    if (!split) continue;
    assert.equal(result.indexed, false);
    let corners = 0;
    for (const part of result.parts) {
      assert.equal(part.group[0].offset, corners * 88);
      assert.equal(part.group[2].offset, corners / 3 * 16);
      corners += part.count;
    }
    assert.equal(corners, triangles * 3);
  }
  view.device.limits = { maxStorageBufferBindingSize: 48, minStorageBufferOffsetAlignment: 4 };
  const nonlocal = { vertices: Float32Array.from({ length: 16 }, (_, i) => i), indices: [7, 1, 2, 4, 3, 5, 1, 0, 6] };
  const mesh = { stride: 2, vb: { size: 64 }, ib: { size: 36 }, nonlocal };
  const frameParts = view._frameParts(mesh, { count: 3, buffer: { size: 48 } });
  assert.deepEqual(writes.flatMap(v => [...v]), nonlocal.indices.flatMap(i => [i * 2, i * 2 + 1]));
  view._releaseParts({ frameParts });
  assert.equal(live, 0);
});

for (const cached of [false, true]) for (const change of ['material', 'geometry']) {
  test(`subdivision rollback on ${change} changes with ${cached ? 'borrowed' : 'streamed'} frames`, () => {
    const triangles = 128, count = triangles * 3, stride = 22, ids = [1, 2];
    const heap = new ArrayBuffer(4096), live = new Set();
    let fault = '', revision = 1, fullRequested, released = 0;
    const fail = where => { if (fault === where) throw new Error(where); };
    const M = {
      HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
      _malloc(n) { return n === 8 ? (this.ptr += n) : 256; }, _free() {}, _x3d_abi_minor: () => 32,
      _x3d_session_local_fog_count() { return 0; },
      _x3d_session_item_normal_frames(_, id, out, len) {
        M.HEAPU32[len >> 2] = triangles;
        if (cached) M.HEAPU32[out >> 2] = 256;
        return 0;
      },
      _x3d_session_item_normal_frame_key(_, id, out) { M.HEAPU32[out >> 2] = revision; return 0; },
      _x3d_session_item_normal_frame_range() { fail('range'); return 0; },
    };
    const b = bind(M), scope = b.scoped;
    b.scoped = f => { M.ptr = 8; return scope(f); };
    const browser = {
      M, b, _check: code => assert.equal(code, 0),
      delta(full) {
        fullRequested = full;
        const d = { added: [], removed: [], geometry: [], material: [], skin: [], transform: [] };
        d[full ? 'added' : change] = ids;
        return d;
      },
      itemInfo: () => ({ role: C.X3D_ITEM_ROLE_VISUAL, clip_planes: [], kind: C.X3D_ITEM_KIND_MESH }),
      itemMesh: () => ({ positions: [0, 0, 0] }), itemMeshKey: id => id,
      browserOption() {}, itemTransform() {}, layers: () => [], lights: () => [], viewpoints: () => [],
      _read: () => ({}),
    };
    const device = {
      limits: { maxStorageBufferBindingSize: 32768, minStorageBufferOffsetAlignment: 256 },
      createBuffer({ size }) {
        const role = size === triangles * 16 ? 'stream' : size === count * stride * 2 ? 'gather' : 'geometry';
        fail('allocate ' + role);
        const buffer = { size, role, destroy() { assert.ok(live.delete(buffer), 'destroyed twice'); } };
        live.add(buffer);
        return buffer;
      },
      queue: { writeBuffer(buffer) { fail('upload ' + buffer.role); } },
      createBindGroup({ entries }) {
        const { offset } = entries[2].resource;
        fail(offset == null ? 'unsplit binding' : offset ? 'second binding' : 'first binding');
        return entries;
      },
    };
    const view = Object.assign(Object.create(View.prototype), {
      device, browser, shared: {}, items: new Map(), layers: [], meshAliases: new Map(),
      meshes: new Map(), sharedMeshes: new Map(), _readSkin: () => null,
      _readMesh(id) {
        // Fail the unsplit binding after both gathered parts are complete.
        const n = id === 1 ? count : 3;
        return { ...base(), count, stride, vertices: new Float32Array(n * stride),
          indices: Uint32Array.from({ length: count }, (_, i) => (i + 1) % n) };
      },
      _sweepTextures() {}, _releaseItem() { released++; }, _itemLights() {},
      _readMaterial: () => ({ material: {} }), _readProgram() {}, _itemTextures() {},
      _readBoxes() {}, _readCaptures() {}, _readEnvironmentLights() {}, _readProjectors() {},
    });
    view.sync(true);
    const phases = ['upload gather', 'allocate gather', 'allocate stream', 'upload stream',
      'unsplit binding', 'first binding', 'second binding'];
    if (!cached) phases.push('range');
    if (change === 'geometry') phases.push('allocate geometry', 'upload geometry');
    for (const phase of phases) {
      const previous = [...view.items.values()], buffers = new Set(live), before = released;
      fault = phase;
      for (let attempt = 0; attempt < 64; attempt++) {
        revision++;
        assert.throws(() => view.sync(), new RegExp(phase));
        assert.equal(!!fullRequested, attempt > 0);
        assert.equal(view.normalStreams.size, 1);
        assert.equal(released, before);
        assert.equal(live.size, buffers.size);
        for (const buffer of buffers) assert.ok(live.has(buffer));
        for (const id of ids) {
          assert.equal(view.items.get(id), previous[id - 1]);
          assert.equal(view.items.get(id).mesh.baseMesh.mappings.length, 1);
        }
      }
      fault = '';
      view.sync();
      assert.equal(fullRequested, true);
      assert.equal(view.normalStreams.size, 1);
      assert.equal(view.items.get(2).mesh.stream.key, '0/' + revision);
      assert.equal(live.size, buffers.size);
      assert.equal(released, before + 2);
    }
  });
}

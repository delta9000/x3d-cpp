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
    assert.equal(View.prototype._normalMesh.call({ browser: { b } }, 1, mesh), mesh);
  }
});

test('material edits release superseded frames after the last user', () => {
  const heap = new ArrayBuffer(1024);
  const mesh = base(), items = new Map([[1, { mesh }], [2, { mesh }]]);
  let ptr = 32, active = 0, sweeps = 0, mapping = 1, material = [1, 2];
  const M = {
    HEAPU32: new Uint32Array(heap), HEAPF32: new Float32Array(heap),
    _malloc: n => (ptr += n), _free() {}, _x3d_abi_minor: () => 32,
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

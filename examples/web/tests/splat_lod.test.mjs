// Exercise the per-view cut at the point where the frame planner counts quads.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { splatMethods } from '../web/webgpu/splats.js';

const identity = () => new Float32Array([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]);

// Two flat, equally sized splats. The last degree-one coefficient differs.
function fixture(options, placements = 1) {
  const heap = new Float32Array(64);
  heap.set([1, 1, 0, 1, 1, 0], 1);
  heap.set([0, 0, 0, 1, 0, 0, 0, 1], 7);
  heap.set([0.25, 0.75], 15);
  heap[17+9] = 1; heap[17+22] = 1;
  const data = { count: 2, scales: 4, rotations: 28, opacities: 60, sh: 68, sh_degree: 1 };
  const browser = {
    itemMeshKey: () => 'node:1', itemTransform: identity,
    itemMesh: () => ({ positions: new Float32Array([-1, -1, 0, 1, 1, 0]) }),
    M: { HEAPF32: heap }, _check() {},
    b: { scoped: f => f({ out() {}, struct() {} }), u32: () => 1, read: () => data,
      fn: { x3d_session_item_splats() {}, x3d_splats_view() {}, x3d_splats_free() {} } }
  };
  const view = identity(), proj = identity();
  const renderer = { ...splatMethods, browser, options, items: new Map(), splatPool: new Map(),
    _projection: () => proj,
    _drawLayers(encoder, [layer]) {
      this.splatPool.set(layer.ordinal, { items: layer.items });
      return layer.items.map(it => it.splats);
    } };
  for (let i = 0; i < placements; ++i)
    renderer.items.set(i, renderer._readSplats(i, { layer: 0, viewport: [0, 1, 0, 1] }));
  const draw = (width = 2) => renderer._drawLayers({}, [{ ordinal: 0, camera: { view },
    region: { width, height: width }, items: [...renderer.items.values()] }]);
  return { draw, renderer, view, proj };
}

test('off preserves mesh order and allocates no hierarchy', () => {
  const { draw, renderer } = fixture({});
  const [s] = draw();
  assert.equal(s, renderer.items.get(0).splats);
  assert.equal(s.count, 2);
  assert.equal(s.tree, undefined);
});

test('mass, centre, covariance and directional SH match the CPU pair', () => {
  const { draw, renderer } = fixture({ splatLod: 3.2 });
  const [cut] = draw(), { tree } = cut, p = tree.root;
  assert.deepEqual(cut.ids, [p]);
  assert.deepEqual([...tree.centres.slice(3*p, 3*p+3)], [0.5, 0.5, 0]);
  assert.deepEqual([...tree.cov.slice(6*p, 6*p+6)], [1.75, 0.75, 0, 1.75, 0, 0]);
  assert.equal(tree.opacities[p], Math.fround(1 / Math.sqrt(2.5)));
  assert.deepEqual([...tree.sh.slice(12*p+9, 12*p+12)], [0.25, 0.75, 0]);
  assert.equal(draw()[0], cut);
  assert.equal(draw(4)[0].count, 2);
  renderer.options.splatLod = 3.1;
  assert.equal(draw()[0].count, 2);
  renderer.options.splatLod = 3.2;
  assert.equal(draw()[0].tree, tree);
  renderer.items.get(0).model[0] = 2;
  assert.equal(draw()[0].count, 2);
});

test('perspective uses camera distance and a repeatable cut', () => {
  const { draw, view, proj } = fixture({ splatLod: 1 });
  proj[11] = -1; proj[15] = 0;
  view[14] = -4;
  const [far] = draw();
  assert.equal(far.count, 1);
  view[14] = -2;
  assert.equal(draw()[0].count, 2);
  view[14] = -4;
  assert.deepEqual(draw()[0].ids, far.ids);
});

test('coincident splats keep their combined peak until pixel filtering', () => {
  const { draw, renderer } = fixture({ splatLod: 2 });
  const { splats, mesh } = renderer.items.get(0);
  splats.centres.fill(0);
  mesh.lo.fill(0); mesh.hi.fill(0);
  splats.opacities.fill(0.75);
  const [cut] = draw();
  assert.equal(cut.count, 1);
  assert.equal(cut.tree.opacities[cut.tree.root], 1.5);
  assert.deepEqual(draw()[0].ids, cut.ids);
});

test('placements share the tree and divide one budget in layer order', () => {
  const options = { splatBudget: 3 };
  const { draw, renderer } = fixture(options, 2);
  const cuts = draw();
  assert.deepEqual(cuts.map(s => s.count), [2, 1]);
  assert.equal(cuts[0].tree, cuts[1].tree);
  options.splatBudget = 1;
  assert.deepEqual(draw().map(s => s.count), [1, 0]);
  options.splatBudget = 3;
  assert.deepEqual(draw().map(s => s.count), [2, 1]);
  assert.equal(renderer.items.get(1).splats.count, 2);
  assert.throws(() => fixture({ splatBudget: -1 }), RangeError);
  assert.throws(() => fixture({ splatLod: Infinity }), RangeError);
});

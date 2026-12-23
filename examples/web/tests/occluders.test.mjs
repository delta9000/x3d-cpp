// The tree of projector casters: every ray the shader tests against the whole
// list of triangles hits the same through the boxes.
import test from 'node:test';
import assert from 'node:assert/strict';
import { buildOccluders, occluderCount, triangleOrder } from '../web/webgpu/occluders.js';

const f = Math.fround, sub = (a, b) => a.map((v, k) => f(v - b[k]));
const dot = (a, b) => a.reduce((sum, v, k) => f(sum + f(v * b[k])), 0);
const cross = (a, b) => [0, 1, 2].map(k => f(f(a[(k + 1) % 3] * b[(k + 2) % 3]) - f(a[(k + 2) % 3] * b[(k + 1) % 3])));

// projectorVisibility in shaders/surface/lighting.slang.
function occluded(words, origin, dir, limit, boxes) {
  const skips = new Uint32Array(words.buffer), count = words.length / 12;
  const at = o => Array.from(words.subarray(o, o + 3));
  const inverse = dir.map(d => f(1 / (Math.abs(d) < 1e-20 ? 1e-20 : d)));
  let tests = 0;
  for (let i = 0; i < count;) {
    const o = 12 * i++, a = at(o), b = at(o + 4), c = at(o + 8), skip = skips[o + 3];
    if (skip) {
      assert.ok(skip > i);
      const t0 = sub(a, origin).map((v, k) => f(v * inverse[k])), t1 = sub(b, origin).map((v, k) => f(v * inverse[k]));
      const near = Math.max(...t0.map((v, k) => Math.min(v, t1[k]))), far = Math.min(...t0.map((v, k) => Math.max(v, t1[k])));
      if (boxes && !(near <= far && far >= 0 && near <= limit)) i = skip;
      continue;
    }
    tests++;
    const e1 = sub(b, a), e2 = sub(c, a), p = cross(dir, e2), det = dot(e1, p);
    if (Math.abs(det) <= 2 ** -50 * dot(e1.map(Math.abs), p.map(Math.abs))) continue;
    const tv = sub(origin, a), q = cross(tv, e1);
    const u = f(dot(tv, p) / det), v = f(dot(dir, q) / det), hit = f(dot(e2, q) / det);
    if (u >= 0 && v >= 0 && f(u + v) <= 1 && hit > 1e-5 && hit < limit) return { hit: true, tests };
  }
  return { hit: false, tests };
}

test('the occluder tree keeps every hit', () => {
  let state = 1;
  const random = () => (state = (Math.imul(state, 1664525) + 1013904223) >>> 0) / 2 ** 32;
  const point = size => Array.from({ length: 3 }, () => (random() - 0.5) * size);
  const casters = Array.from({ length: 41 }, (_, n) => {
    const at = point(1), positions = [], indices = [];
    for (let i = 0; i < 3 * n; i++) {
      const p = point(0.3).map((v, k) => v + at[k]);
      if (n === 7) p[1] = 0.25;                  // a flat mesh
      if (n === 9 && i === 13 || n === 2) p[1] = NaN;
      positions.push(...p); indices.push(i);
    }
    const order = triangleOrder(positions, indices);
    assert.deepEqual([...order].sort((a, b) => a - b), Array.from({ length: n }, (_, i) => i));
    return { positions, indices, order, center: at, transform: [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1] };
  });
  const words = buildOccluders(casters, 0.5), count = occluderCount(casters.map(c => c.order.length));
  assert.equal(words.length, 12 * count);
  assert.equal(new Uint32Array(words.buffer)[3], count);
  let hits = 0, walked = 0, listed = 0;
  for (let k = 0; k < 1000; k++) {
    const origin = point(0.75).map(f), v = point(1), length = Math.hypot(...v);
    const dir = k % 4 ? v.map(x => f(x / length)) : [0, 1, 2].map(i => i === (k / 4) % 3 ? 1 : 0);
    const limit = k % 2 ? 0.25 : Infinity;
    const tree = occluded(words, origin, dir, limit, true), list = occluded(words, origin, dir, limit, false);
    assert.equal(tree.hit, list.hit, `${origin} ${dir}`);
    hits += tree.hit; walked += tree.tests; listed += list.tests;
  }
  assert.ok(hits > 50 && hits < 950, `${hits} hits`);
  assert.ok(walked * 10 < listed, `${walked} of ${listed}`);
  assert.deepEqual([buildOccluders([], 1).length, occluderCount([0, 0])], [0, 0]);
});

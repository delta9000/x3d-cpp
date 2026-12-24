// tilesetFrame() of x3d-tiles.js hands the page the runtime's frame, or its error.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { page } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { tilesetFrame } = await page('x3d-tiles.js');
const browser = (await loadRuntime()).createBrowser();

test('a tileset around the origin turns Z-up into Y-up', () => {
  const root = { boundingVolume: { box: [1, 2, 3, 10, 0, 0, 0, 10, 0, 0, 0, 10] }, geometricError: 1 };
  const { origin, basis, center, radius } = tilesetFrame(browser, JSON.stringify({ asset: { version: '1.1' }, root }));
  assert.deepEqual([[...origin], [...basis], [...center]], [[0, 0, 0], [1, 0, 0, 0, 0, 1, 0, -1, 0], [1, 3, -2]]);
  assert.ok(Math.abs(radius - Math.hypot(10, 10, 10)) < 1e-4);
});

test('text that is no tileset throws', () => assert.throws(() => tilesetFrame(browser, '{}'), /root/));

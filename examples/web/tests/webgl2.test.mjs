// webgl2.test.mjs — the parts of the WebGL2 device that need no WebGL: where storage buffers go in
// the texture that holds them, the text of a program, and which device a page gets. The pictures
// are compared by `mise run web-webgl2-suite`.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFile } from 'node:fs/promises';
import { page } from './harness.mjs';

const { Ranges, rectangles } = await page('webgl/storage.js');
const { ProgramCache } = await page('webgl/programs.js');
const { SHADERS: GLSL } = await page('webgl/shaders.js');
const { loadGlsl } = await page('webgpu/glsl.js');
const { cubeIrradiance } = await page('webgpu/irradiance.js');

test('ranges are taken, given back and joined with their neighbours', () => {
  const r = new Ranges(100), [a, b, c] = [r.take(10), r.take(20), r.take(70)];
  assert.deepEqual([a, b, c, r.take(1)], [0, 10, 30, -1]);
  r.give(a, 10); r.give(c, 70);
  assert.deepEqual(r.free, [[0, 10], [30, 70]]);
  r.give(b, 20);
  assert.deepEqual(r.free, [[0, 100]]);
});

test('rectangles cover a range of texels once, whatever row it starts in', () => {
  for (const [start, count] of [[0, 1], [0, 2048], [5, 2043], [5, 2044], [2047, 2], [100, 9000], [4096, 4096]]) {
    let next = 0;
    for (const [x, y, width, height, at] of rectangles(start, count)) {
      assert.equal(at, next);
      assert.equal(y * 2048 + x, start + at);
      assert.ok(x + width <= 2048 && (height === 1 || (x === 0 && width === 2048)));
      next += width * height;
    }
    assert.equal(next, count);
  }
});

test('every way out of a vertex shader keeps the depth range of the context', () => {
  const text = GLSL.surface.vsLine, returns = text => text.match(/gl_Position\.\w+ = [^;]*;/g);
  const cache = zeroToOne => new ProgramCache({ getExtension: () => null }, zeroToOne);
  assert.ok(returns(text).length > 1);
  assert.deepEqual(new Set(returns(cache(true).text(text))), new Set(['gl_Position.y = -gl_Position.y;']));
  assert.ok(returns(cache(false).text(text)).every(line => line.includes('gl_Position.z * 2.0')));
});

test('a pipeline sets the constants of a program', () => {
  const cache = new ProgramCache({ getExtension: () => null }, true);
  const text = cache.text(GLSL.surface.fs, { classicSurface: true, msaa: true });
  assert.match(text, /spec_classicSurface_value = true;/);
  assert.match(text, /spec_fullCoverage_value = false;/);
});

test('an author shader becomes GLSL ES', async () => {
  const { fetch } = globalThis;
  globalThis.fetch = async url => ({ ok: true, arrayBuffer: () => readFile(new URL(url)) });
  try {
    const translate = await loadGlsl({ webgl2: true });
    assert.match(translate('#version 450\nlayout(location = 0) out vec4 c;\nvoid main() { c = vec4(1.0); }', true), /^#version 300 es/);
  } finally { globalThis.fetch = fetch; }
});

test('one colour all around is the same light from every side', () => {
  const faces = Array.from({ length: 6 }, () => ({ w: 4, h: 4, rgba: new Uint8Array(64).fill(255) })), sh = cubeIrradiance(faces);
  const [first, ...rest] = Array.from({ length: 9 }, (_, k) => sh[4 * k]);
  assert.ok(first > 0.1);
  for (const v of rest) assert.ok(Math.abs(v) < 1e-5, `${v}`);
});

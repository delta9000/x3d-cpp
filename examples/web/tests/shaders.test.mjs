// shaders.test.mjs — numbers written both in examples/web/shaders and in the page modules agree.
import assert from 'node:assert/strict';
import { resolve } from 'node:path';
import { test } from 'node:test';
import { pathToFileURL } from 'node:url';
import { site } from './harness.mjs';

const load = file => import(pathToFileURL(resolve(site, 'webgpu', file)));
const { SHADERS } = await load('shaders.js');
const layout = await load('layout.js');

test('the surface shader and the uploads share their sizes', () => {
  const constants = Object.fromEntries([...SHADERS.surface.matchAll(/^const ([A-Z_]+) = (\d+)u?;/gm)]
    .map(([, name, value]) => [name, Number(value)]));
  for (const name of ['STRIDE', 'SLOTS', 'SHADOW_SIDE', 'MAX_SHADOW_FACES', 'MAX_PROJECTORS'])
    assert.equal(constants[name], layout[name], name);
  const textures = SHADERS.surface.match(/^@group\(2\) .*texture_2d_array/gm);
  assert.equal(textures.length, layout.SLOTS);
  assert.equal(SHADERS.surface.match(/^ +case \d+u: \{ return textureLoad\(t\d+,/gm).length, layout.SLOTS);
});

test('the splat LOD encoder table holds the sRGB half-byte boundaries', () => {
  const table = SHADERS['splat-composite-lod'].match(/const boundaries = array<f32, 255>\(([^)]*)\)/)[1];
  const expected = Array.from({ length: 255 }, (_, i) => {
    const c = (i + 0.5) / 255;
    return Math.fround(c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
  });
  assert.deepEqual(table.split(',').map(Number), expected);
});

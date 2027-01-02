// shaders.test.mjs — numbers written both in examples/web/shaders and in the page modules agree.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { test } from 'node:test';
import { pathToFileURL } from 'node:url';
import { site } from './harness.mjs';

const load = file => import(pathToFileURL(resolve(site, 'webgpu', file)));
const { SHADERS } = await load('shaders.js');
const { SHADERS: WEBGL } = await load('../webgl/shaders.js');
const layout = await load('layout.js');
const source = file => readFileSync(new URL(`../shaders/${file}.slang`, import.meta.url), 'utf8');

test('the surface shader and the uploads share their sizes', () => {
  const constants = Object.fromEntries([...source('surface/data').matchAll(/^static const u?int ([A-Z0-9_]+) = (\d+)u?;/gm)]
    .map(([, name, value]) => [name, Number(value)]));
  for (const name of ['STRIDE', 'WIDE_STRIDE', 'TC3', 'TC_WEIGHTS', 'BOX_COORDS', 'WEIGHTED_COORDS', 'SLOTS', 'SHADOW_SIDE', 'MAX_SHADOW_FACES', 'MAX_PROJECTORS'])
    assert.equal(constants[name], layout[name], name);
  assert.equal(SHADERS.surface.match(/^@binding\(\d+\) @group\(2\) .*texture_2d_array/gm).length, layout.SLOTS);
  assert.equal(source('surface/textures').match(/^ +case \d+u: \{ return t\d+\.Load\(/gm).length, layout.SLOTS);
});

test('the constants that pipelines set keep their names', () => {
  const names = [...SHADERS.surface.matchAll(/^override (\w+) : bool/gm)].map(m => m[1]).sort();
  assert.deepEqual(names, ['byteTarget', 'classicSurface', 'environmentLighting', 'fullCoverage', 'msaa', 'plainTextures', 'shadowPass', 'wideLine', 'wideVertex']);
  // WebGL2 has one text for each entry point, with the constants it uses.
  const glsl = [...WEBGL.surface.fs.matchAll(/^const bool spec_(\w+)_value = false|^const bool spec_(byteTarget)_value = true/gm)].map(m => m[1] ?? m[2]).sort();
  assert.deepEqual(glsl, ['byteTarget', 'classicSurface', 'environmentLighting', 'fullCoverage', 'plainTextures', 'shadowPass']);
});

test('the splat LOD encoder table holds the sRGB half-byte boundaries', () => {
  const table = source('splats/lod_encode').match(/halfBytes\[255\] = \{([^}]*)\}/)[1];
  const expected = Array.from({ length: 255 }, (_, i) => {
    const c = (i + 0.5) / 255;
    return Math.fround(c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4);
  });
  assert.deepEqual(table.split(',').map(Number), expected);
});

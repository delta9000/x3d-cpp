// tilesetFrame(): the browser's frame for a tileset root (x3d-tiles.js).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { page } from './harness.mjs';

const { tilesetFrame, geodeticToEcef } = await page('x3d-tiles.js');
const IDENTITY = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const deg = d => d * Math.PI / 180;
const len = v => Math.hypot(...v);
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const axes = f => [f.basis.slice(0, 3), f.basis.slice(3, 6), f.basis.slice(6, 9)];
const near = (a, b, tol, what) => assert.ok(Math.abs(a - b) <= tol, `${what}: ${a} vs ${b}`);

function assertOrthonormal(f) {
  const [x, y, z] = axes(f);
  for (const [v, name] of [[x, 'east'], [y, 'up'], [z, 'south']]) near(len(v), 1, 1e-9, `${name} length`);
  near(dot(x, y), 0, 1e-9, 'east.up'); near(dot(y, z), 0, 1e-9, 'up.south'); near(dot(x, z), 0, 1e-9, 'east.south');
}

// Zermatt, about 7.75 E 46.02 N.
const REGION = [deg(7.7), deg(46.0), deg(7.8), deg(46.05), 1500, 4500];

test('a region frame is the same with no transform and with an identity transform', () => {
  const bare = tilesetFrame({ boundingVolume: { region: REGION } });
  const identity = tilesetFrame({ transform: IDENTITY, boundingVolume: { region: REGION } });
  assertOrthonormal(bare);
  assertOrthonormal(identity);
  near(len(identity.origin), len(bare.origin), 1e-6, 'origin distance from the earth centre');
  assert.ok(len(identity.origin) > 6e6, 'the origin is on the earth surface, not its centre');
  for (let i = 0; i < 9; i++) near(identity.basis[i], bare.basis[i], 1e-12, `basis[${i}]`);
  near(len(identity.center), 0, 1e-6, 'the region centre is the frame origin');
});

test('the region frame is centred on the region, up along the surface normal', () => {
  const f = tilesetFrame({ boundingVolume: { region: REGION } });
  const mid = geodeticToEcef(deg(7.75), deg(46.025), 3000);
  for (let i = 0; i < 3; i++) near(f.origin[i], mid[i], 1e-6, `origin[${i}]`);
  const up = axes(f)[1], radial = mid.map(v => v / len(mid));
  assert.ok(dot(up, radial) > 0.99, 'up points away from the earth');
});

test('an earth-fixed transform translation is the origin', () => {
  const p = geodeticToEcef(deg(-75.6), deg(40.0), 100);
  const t = [...IDENTITY.slice(0, 12), ...p, 1];
  const f = tilesetFrame({ transform: t, boundingVolume: { box: [0, 0, 0, 50, 0, 0, 0, 50, 0, 0, 0, 20] } });
  assertOrthonormal(f);
  for (let i = 0; i < 3; i++) near(f.origin[i], p[i], 1e-9, `origin[${i}]`);
  near(len(f.center), 0, 1e-6, 'box centre at the origin');
});

test('a region crossing the antimeridian is centred on 180 degrees', () => {
  // 179.9 E to 179.9 W: 0.2 degrees wide.
  const region = [deg(179.9), deg(-17.0), deg(-179.9), deg(-16.9), 0, 100];
  const f = tilesetFrame({ boundingVolume: { region } });
  assertOrthonormal(f);
  const mid = geodeticToEcef(Math.PI, deg(-16.95), 50);
  for (let i = 0; i < 3; i++) near(f.origin[i], mid[i], 1e-3, `origin[${i}]`);
  // 0.2 degrees of longitude and 0.1 of latitude at 17 S, about 21.3 km by 11.1 km.
  const width = deg(0.2) * 6378137 * Math.cos(deg(-16.95)), height = deg(0.1) * 6378137;
  near(f.radius, Math.hypot(width, height, 100) / 2, 1, 'radius');
});

test('a local root keeps its origin and maps Z-up to Y-up', () => {
  const f = tilesetFrame({ boundingVolume: { box: [1, 2, 3, 10, 0, 0, 0, 10, 0, 0, 0, 10] } });
  assert.deepEqual(f.origin, [0, 0, 0]);
  assert.deepEqual(f.basis, [1, 0, 0, 0, 0, 1, 0, -1, 0]);
  assert.deepEqual(f.center.map(v => Math.round(v * 1e9) / 1e9), [1, 3, -2]);
});

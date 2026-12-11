// tiles.js — tiles.html: one tileset (?tileset=) in a world (?world=, optional), drawn with WebGPU.
import { loadRuntime } from './x3d.js';
import { requestDevice } from './x3d-webgpu.js';
import { WebGPUCanvas } from './x3d-webgpu-canvas.js';
import { X3DTileset, eastUpSouth } from './x3d-tiles.js';

const params = new URLSearchParams(location.search);
const tilesetURL = params.get('tileset'), worldURL = params.get('world');
const status = document.getElementById('status');
if (!tilesetURL) throw new Error((status.textContent = 'Add ?tileset=URL to the page address.'));
if (!navigator.gpu) throw new Error((status.textContent = 'This page needs WebGPU.'));

const runtime = await loadRuntime({ moduleUrl: './x3d_viewer_pagejs.js' });
const browser = runtime.createBrowser();
const canvas = document.getElementById('view');
const view = new WebGPUCanvas(canvas, await requestDevice(), browser);
let tiles = null;

// A world framing the root bounding volume (box or sphere) in the tileset's east/up/south frame.
function frameWorld(root, origin, basis) {
  const t = root.transform || [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
  const bv = root.boundingVolume || {};
  const local = bv.box ? bv.box.slice(0, 3) : bv.sphere ? bv.sphere.slice(0, 3) : [0, 0, 0];
  const scale = Math.max(...[0, 1, 2].map(c => Math.hypot(t[c * 4], t[c * 4 + 1], t[c * 4 + 2])));
  const radius = scale * (bv.box ? [3, 6, 9].reduce((s, i) => s + Math.hypot(bv.box[i], bv.box[i + 1], bv.box[i + 2]), 0)
    : bv.sphere ? bv.sphere[3] : 1000);
  const p = [0, 1, 2].map(r => t[r] * local[0] + t[4 + r] * local[1] + t[8 + r] * local[2] + t[12 + r]);
  const d = p.map((v, i) => v - origin[i]);
  const c = basis ? [0, 1, 2].map(k => basis[k * 3] * d[0] + basis[k * 3 + 1] * d[1] + basis[k * 3 + 2] * d[2]) : d;
  const f = v => v.map(x => +x.toFixed(4)).join(' ');
  return `<X3D profile='Interchange' version='4.0'><Scene>
<NavigationInfo type='"EXAMINE" "ANY"' headlight='false' visibilityLimit='${(radius * 50).toFixed(1)}'/>
<Background skyColor='0.18 0.24 0.34 0.55 0.66 0.80' skyAngle='1.4' groundColor='0.16 0.15 0.14 0.30 0.28 0.26' groundAngle='1.5'/>
<DirectionalLight global='true' direction='-0.4 -0.8 -0.45' intensity='0.9' ambientIntensity='0.3'/>
<DirectionalLight global='true' direction='0.6 -0.2 0.7' intensity='0.35'/>
<Viewpoint description='Tileset' position='${f([c[0], c[1] + radius * 0.6, c[2] + radius * 2.2])}'
  orientation='1 0 0 -0.27' centerOfRotation='${f(c)}' fieldOfView='0.8'/>
</Scene></X3D>`;
}

const absolute = new URL(tilesetURL, document.baseURI).href;
const json = await (await fetch(absolute)).json();
document.getElementById('name').textContent = absolute.split('/').slice(-2, -1)[0] || '3D Tiles';
const t = json.root?.transform;
const origin = t ? [t[12], t[13], t[14]] : [0, 0, 0];
const basis = Math.hypot(...origin) > 1e6 ? (f => [...f.east, ...f.up, ...f.south])(eastUpSouth(origin)) : null;

browser.addEventListener('load', async () => {
  tiles?.dispose();
  tiles = new X3DTileset(browser, null, { origin, basis, maximumError: +(params.get('error') || 16) });
  await view.ready;
  tiles.view = view.view;
  await tiles.load(absolute);
  tiles.addEventListener('change', e => {
    const { contents, pending, errors } = e.detail;
    status.textContent = `${contents.length} tile content(s)${pending ? ' · loading' : ''}${errors.length ? ` · ${errors.length} error(s)` : ''}`;
    if (errors.length) console.warn(errors.join('\n'));
  });
});
view.onFrame = c => tiles?.view && tiles.update(c.size[1], c.size[0] / c.size[1]);
if (worldURL) await browser.loadURL(worldURL);
else await browser.loadString(frameWorld(json.root || {}, origin, basis), document.baseURI);
window.x3dTiles = { view, browser, get tiles() { return tiles; } };   // for page automation

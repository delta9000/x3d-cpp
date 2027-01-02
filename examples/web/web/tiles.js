// tiles.js — tiles.html: one tileset (?tileset=) in a world (?world=, optional), drawn with WebGPU or WebGL2.
import { loadRuntime } from './x3d.js';
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';
import { plural } from './x3d-viewer-ui.js';
import { X3DTileset, tilesetFrame } from './x3d-tiles.js';

const status = document.getElementById('status');
// Say what stopped the page: a rejected top-level await would leave "Loading…" up.
addEventListener('unhandledrejection', ev => { status.textContent = String(ev.reason?.message || ev.reason); });
addEventListener('error', ev => { status.textContent = ev.error?.message || ev.message; });
const params = new URLSearchParams(location.search);
const tilesetURL = params.get('tileset'), worldURL = params.get('world');
if (!tilesetURL) throw new Error((status.textContent = 'Add ?tileset=URL to the page address.'));

const runtime = await loadRuntime({ moduleUrl: './x3d_viewer_pagejs.js' });
const browser = runtime.createBrowser();
const canvas = document.getElementById('view');
let gpuLost = '';
const view = await startWebGPUCanvas(canvas, browser, { onLost: why => { status.textContent = gpuLost = why; } })
  .catch(e => { throw new Error((status.textContent = e.message)); });
let tiles = null;

// A world framing the root bounding volume.
function frameWorld({ center: c, radius }) {
  const f = v => v.map(x => +x.toFixed(4)).join(' ');
  return `<X3D profile='Interchange' version='4.0'><Scene>
<NavigationInfo type='"EXAMINE" "ANY"' headlight='false' visibilityLimit='${(radius * 50).toFixed(1)}'/>
<Background skyColor='0.18 0.24 0.34 0.55 0.66 0.80' skyAngle='1.4' groundColor='0.16 0.15 0.14 0.30 0.28 0.26' groundAngle='1.5'/>
<DirectionalLight global='true' direction='-0.4 -0.8 -0.45' intensity='0.9' ambientIntensity='0.3'/>
<DirectionalLight global='true' direction='0.6 -0.2 0.7' intensity='0.35'/>
<Viewpoint description='Tileset' position='${f([c[0], c[1] + radius * 0.9, c[2] + radius * 1.9])}'
  orientation='1 0 0 -0.44' centerOfRotation='${f(c)}' fieldOfView='0.8'/>
</Scene></X3D>`;
}

const absolute = new URL(tilesetURL, document.baseURI).href;
const response = await fetch(absolute);
if (!response.ok) throw new Error(`Could not load the tileset ${tilesetURL}: HTTP ${response.status}`);
const json = await response.text();
document.getElementById('name').textContent = absolute.split('/').slice(-2, -1)[0] || '3D Tiles';
let frame;
try { frame = tilesetFrame(browser, json); } catch (e) { throw new Error(`${tilesetURL} is not a tileset: ${e.message}`); }

browser.addEventListener('load', async () => {
  tiles?.dispose();
  tiles = new X3DTileset(browser, null, { origin: frame.origin, basis: frame.basis, maximumError: +(params.get('error') || 16) });
  await view.ready;
  tiles.view = view.view;
  await tiles.load(absolute);
  tiles.addEventListener('change', e => {
    const { contents, pending, errors } = e.detail;
    if (gpuLost) return;
    status.textContent = [plural(contents.length, 'tile'), pending && 'loading…', errors.length && plural(errors.length, 'error')].filter(Boolean).join(' · ');
    status.title = errors.join('\n');
    if (errors.length) console.warn(errors.join('\n'));
  });
});
view.onFrame = c => tiles?.view && tiles.update(c.size[1], c.size[0] / c.size[1]);
if (worldURL) await browser.loadURL(worldURL);
else await browser.loadString(frameWorld(frame), document.baseURI);
window.x3dTiles = { view, browser, get tiles() { return tiles; } };   // for page automation

// x3d-view.js — the page `x3d view` serves. It listens on /x3d-view/events
// for "world" events ({version, scene, name, report}): each one carries the
// validate report of the saved file and reloads the world. Scripts run in
// sandboxed Workers on the page's engine (x3d-script-host.js); the view draws
// with WebGPU, or with three.js where the browser has no WebGPU.
import { loadRuntime } from './x3d.js';
import { X3DScriptHosts } from './x3d-script-host.js';
import { canvasFont } from './x3d-canvas-font.js';

const $ = id => document.getElementById(id);
const canvas = $('view'), message = $('message'), status = $('status'), report = $('report'), items = $('items');
const vpSelect = $('viewpoints');

function say(text) { message.textContent = text; message.hidden = !text; }

const font = await canvasFont('system-ui', 500);
const runtime = await loadRuntime({ moduleUrl: './x3d_viewer_pagejs.js' });
const browser = runtime.createBrowser();
browser.glyphs = font.metrics;
const notes = [];
try {
  browser.scriptHost = await X3DScriptHosts.create(runtime.M);
} catch (e) {
  notes.push({ severity: 'warning', category: 'page', message: `Scripts are off: ${e.message}` });
}

async function makeView() {
  if (navigator.gpu) {
    try {
      const { requestDevice } = await import('./x3d-webgpu.js');
      const { WebGPUCanvas } = await import('./x3d-webgpu-canvas.js');
      const view = new WebGPUCanvas(canvas, await requestDevice(), browser, { glyphAtlas: font.atlas });
      return [view, 'WebGPU'];
    } catch (e) {
      notes.push({ severity: 'warning', category: 'page', message: `WebGPU failed, using three.js: ${e.message}` });
    }
  }
  const { X3DThreeView } = await import('./x3d-three.js');
  return [new X3DThreeView(canvas, browser), 'three.js (WebGL)'];
}
const [, rendererName] = await makeView();
$('renderer').textContent = rendererName;

$('all').onclick = () => browser.session && browser.viewAll();
$('reset').onclick = () => browser.session && browser.resetView();
$('toggle').onclick = () => { report.hidden = !report.hidden; };
vpSelect.onchange = () => browser.bindViewpoint(+vpSelect.value);
browser.addEventListener('load', () => {
  const vps = browser.viewpoints();
  vpSelect.replaceChildren(...vps.map(v => new Option(v.description || `${v.type} ${v.index + 1}`, v.index)));
  vpSelect.hidden = vps.length < 2;
});
browser.addEventListener('error', ev => showReport(lastReport, ev.detail.error));

let lastReport = null;
function showReport(r, loadError) {
  lastReport = r;
  const list = [...notes];
  if (r?.error) list.push({ severity: 'error', category: 'parse', message: r.error });
  for (const d of r?.diagnostics || []) list.push(d);
  if (loadError) list.push({ severity: 'error', category: 'load', message: String(loadError.message || loadError) });
  items.replaceChildren(...list.map(d => {
    const li = document.createElement('li');
    li.className = d.severity;
    li.textContent = `${d.severity} [${d.category}] ${d.message}`;
    return li;
  }));
  const errors = list.filter(d => d.severity === 'error').length, warnings = list.length - errors;
  const time = new Date().toLocaleTimeString();
  status.dataset.state = errors ? 'err' : warnings ? 'warn' : 'ok';
  status.textContent = errors || warnings
    ? `${errors} error(s), ${warnings} warning(s) · ${time}`
    : `valid · ${r?.profileFit ?? ''} ${r?.versionFit ?? ''} · ${time}`;
  report.hidden = list.length === 0;
}

let loading = Promise.resolve();
const events = new EventSource('/x3d-view/events');
events.addEventListener('world', ev => {
  const world = JSON.parse(ev.data);
  $('name').textContent = world.name;
  document.title = `${world.name} · x3d view`;
  // Loads run in order; a save during a load reloads once it finishes.
  loading = loading.then(async () => {
    showReport(world.report);
    if (world.report.error) { say('The file does not parse; see the report.'); return; }
    say('Loading…');
    try {
      await browser.loadURL(world.scene);
      say('');
    } catch (e) {
      say('The world did not load; see the report.');
      showReport(world.report, e);
    }
  });
});
events.onerror = () => {
  status.dataset.state = 'err';
  status.textContent = 'Disconnected from x3d view';
};

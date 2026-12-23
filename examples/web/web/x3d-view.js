// x3d-view.js — the page `x3d view` serves. It listens on /x3d-view/events
// for "world" events ({version, scene, name, editable, report}): each one
// carries the validate report of the saved file and reloads the world,
// keeping the bound viewpoint and the user's view. Scripts run in sandboxed
// Workers on the page's engine (x3d-script-host.js); the view draws with
// WebGPU, and says why where it cannot. When the world is
// editable, the editor panel edits the document (x3d-edit.js) and saves it
// back with PUT /x3d-view/scene; the save comes back as the next world event.
import { loadRuntime } from './x3d.js';
import { X3DEditDocument, encodingOf } from './x3d-edit.js';
import { X3DScriptHosts } from './x3d-script-host.js';
import { canvasFont } from './x3d-canvas-font.js';
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';

const $ = id => document.getElementById(id);
const canvas = $('view'), message = $('message'), status = $('status'), report = $('report'), items = $('items');
const vpSelect = $('viewpoints');

let gpuProblem = '';   // why WebGPU cannot draw; replaces every other view message
function say(text) { if (gpuProblem) text = gpuProblem; message.textContent = text; message.hidden = !text; }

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

// WebGPU is the only renderer. Where it is missing, fails to start or loses its device, the view
// shows why in place of the world; the report and the editor keep working.
function noWebGPU(why) {
  gpuProblem = why;
  notes.push({ severity: 'error', category: 'page', message: why });
  $('renderer').textContent = 'WebGPU required';
  $('renderer').title = why;
  say(why);
}
try {
  await startWebGPUCanvas(canvas, browser, { glyphAtlas: font.atlas, onLost: why => { noWebGPU(why); showReport(lastReport); } });
  $('renderer').textContent = 'WebGPU';
} catch (e) { noWebGPU(e.message); }

$('all').onclick = () => browser.session && browser.viewAll();
$('reset').onclick = () => browser.session && browser.resetView();
$('toggle').onclick = () => { report.hidden = !report.hidden; };
vpSelect.onchange = () => browser.bindViewpoint(+vpSelect.value);
browser.addEventListener('load', () => {
  const vps = browser.viewpoints();
  vpSelect.replaceChildren(...vps.map(v => new Option(v.description || `${v.type} ${v.index + 1}`, v.index)));
  vpSelect.hidden = vps.length < 2;
});
setInterval(() => {
  if (!browser.session) return;
  try {
    const bound = browser.navigation().boundViewpoint;
    if (bound >= 0 && +vpSelect.value !== bound) vpSelect.value = bound;
    drainScriptLog();
  } catch (e) { console.error(e); }
}, 200);
browser.addEventListener('error', ev => showReport(lastReport, ev.detail.error));

// What the world's Scripts printed or raised since it loaded, the last 50 lines.
let scriptLines = [];
function drainScriptLog() {
  const text = browser.scriptLog();
  if (!text) return;
  const first = !scriptLines.length, hidden = report.hidden;
  scriptLines = scriptLines.concat(text.replace(/\n$/, '').split('\n')).slice(-50);
  showReport(lastReport, lastLoadError);
  if (!first) report.hidden = hidden;   // open for the first line only
}
browser.addEventListener('load', () => { scriptLines = []; });

let lastReport = null, lastLoadError = null;
function showReport(r, loadError) {
  lastReport = r;
  lastLoadError = loadError;
  const list = [...notes];
  if (r?.error) list.push({ severity: 'error', category: 'parse', message: r.error });
  for (const d of r?.diagnostics || []) list.push(d);
  if (loadError) list.push({ severity: 'error', category: 'load', message: String(loadError.message || loadError) });
  for (const line of scriptLines)
    list.push({ severity: / error: /.test(line) ? 'error' : 'info', category: 'script', message: line });
  items.replaceChildren(...list.map(d => {
    const li = document.createElement('li');
    li.className = d.severity;
    li.textContent = `${d.severity} [${d.category}] ${d.message}`;
    return li;
  }));
  const errors = list.filter(d => d.severity === 'error').length, warnings = list.filter(d => d.severity === 'warning').length;
  const time = new Date().toLocaleTimeString();
  status.dataset.state = errors ? 'err' : warnings ? 'warn' : 'ok';
  status.textContent = errors || warnings
    ? `${errors} error(s), ${warnings} warning(s) · ${time}`
    : `valid · ${r?.profileFit ?? ''} ${r?.versionFit ?? ''} · ${time}`;
  report.hidden = list.length === 0;
}

// The view to carry into the next load of the same world.
let carriedView = null;
function captureView() {
  if (!browser.session) return null;
  try { return { viewpoint: browser.navigation().boundViewpoint, offset: browser.viewOffset() }; } catch { return null; }
}
browser.addEventListener('load', () => {
  const v = carriedView;
  carriedView = null;
  if (!v) return;
  try {
    if (v.viewpoint >= 0 && v.viewpoint !== browser.navigation().boundViewpoint) browser.bindViewpoint(v.viewpoint);
    browser.setViewOffset(v.offset);
  } catch { /* a world without that viewpoint keeps its own view */ }
});

let loading = Promise.resolve();
let lastName = null;
const events = new EventSource('/x3d-view/events');
events.addEventListener('world', ev => {
  const world = JSON.parse(ev.data);
  $('name').textContent = world.name;
  document.title = `${world.name} · x3d view`;
  // Loads run in order; a save during a load reloads once it finishes.
  loading = loading.then(async () => {
    showReport(world.report);
    editor.setWorld(world);
    if (world.report.error) { say('The file does not parse; see the report.'); editor.open(null); return; }
    say('Loading…');
    try {
      const res = await fetch(world.scene, { cache: 'no-store' });
      if (!res.ok) throw new Error(`${world.scene}: HTTP ${res.status}`);
      const text = await res.text();
      const url = new URL(world.scene, document.baseURI).href, base = url.slice(0, url.lastIndexOf('/') + 1);
      carriedView = lastName === world.name ? captureView() : null;
      lastName = world.name;
      await browser.loadString(text, base, url);
      say('');
      await editor.open(text, base);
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

// ---- the scene editor (x3d view --edit) ----
const NODE_TYPES = ['Transform', 'Group', 'Shape', 'Appearance', 'Material', 'PhysicalMaterial', 'UnlitMaterial',
  'ImageTexture', 'TextureTransform', 'Box', 'Sphere', 'Cone', 'Cylinder', 'IndexedFaceSet', 'IndexedLineSet',
  'PointSet', 'Coordinate', 'Normal', 'Color', 'TextureCoordinate', 'Text', 'FontStyle', 'DirectionalLight',
  'PointLight', 'SpotLight', 'Viewpoint', 'NavigationInfo', 'Background', 'Fog', 'TimeSensor', 'TouchSensor',
  'PlaneSensor', 'CylinderSensor', 'SphereSensor', 'ProximitySensor', 'PositionInterpolator',
  'OrientationInterpolator', 'ColorInterpolator', 'ScalarInterpolator', 'BooleanFilter', 'Script', 'Inline',
  'Anchor', 'Billboard', 'Switch', 'LOD', 'Collision', 'Sound', 'AudioClip', 'WorldInfo', 'MetadataString'];
$('nodeTypes').replaceChildren(...NODE_TYPES.map(t => new Option(t)));

const editor = (() => {
  const panel = $('editor'), tree = $('tree'), inspector = $('inspector'), errorBox = $('editError');
  const undoButton = $('undo'), toggle = $('editToggle');
  let world = null, doc = null, docText = '', encoding = null, entries = new Map(), selectedPath = null;
  const history = [];
  let saving = Promise.resolve();
  let stale = false;   // an undo is saved and the document not yet rebuilt from it

  function fail(e) { errorBox.textContent = e ? String(e.message || e) : ''; }
  function el(tag, props = {}, ...children) {
    const e = Object.assign(document.createElement(tag), props);
    e.append(...children.filter(c => c !== null && c !== undefined));
    return e;
  }

  function setWorld(w) {
    world = w;
    encoding = encodingOf(w.name);
    const on = !!(w.editable && encoding);
    toggle.hidden = !on;
    undoButton.hidden = !on;
    if (!on) { panel.hidden = true; document.body.classList.remove('editing'); }
    $('editNote').textContent = on ? `Edits save to ${w.name} at once. Saving rewrites the file the way ` +
      `"x3d convert" writes it; comments are not kept.` : '';
  }
  toggle.onclick = () => {
    panel.hidden = !panel.hidden;
    document.body.classList.toggle('editing', !panel.hidden);
  };

  // Rebuild the document from the saved text and keep the selection.
  async function open(text, base) {
    // This page's own save coming back: the document already holds it.
    if (doc && !stale && text === docText && world?.editable) return;
    stale = false;
    doc?.free(); doc = null; entries = new Map();
    if (!world?.editable || !encoding || text === null) { render(); return; }
    try {
      doc = await X3DEditDocument.load(browser, text, base);
      docText = text;
      fail(null);
    } catch (e) { fail(e); }
    render();
  }

  // Walk the scene: one entry per node slot, keyed by its path.
  function walk() {
    entries = new Map();
    const seen = new Set();
    const visit = (node, parent, field, index, path, depth) => {
      const info = doc.info(node), use = seen.has(node);
      seen.add(node);
      const e = { node, parent, field, index, path, info, use, slots: [] };
      entries.set(path, e);
      if (!use && depth < 64)
        for (const f of doc.fields(node))
          if (f.nodes && f.access !== 'inputOnly' && f.access !== 'outputOnly') {
            const kids = doc.children(node, f.name);
            if (kids.length) e.slots.push({ field: f.name, kids: kids.map((k, i) => visit(k, node, f.name, i, `${path}/${f.name}.${i}`, depth + 1)) });
          }
      return e;
    };
    return doc.children(0).map((n, i) => visit(n, 0, '', i, String(i), 0));
  }

  function label(e) {
    const s = el('span', {}, e.use ? el('span', { className: 'use', textContent: 'USE ' }) : null, e.info.type);
    if (e.info.def) s.append(' ', el('span', { className: 'def', textContent: e.info.def }));
    return s;
  }

  function render() {
    undoButton.disabled = !history.length;
    if (!doc) { tree.replaceChildren(); inspector.replaceChildren(); $('routeList').replaceChildren(); return; }
    const roots = walk();
    if (selectedPath && !entries.has(selectedPath)) {
      // The node went away: select its parent, if any.
      const parts = selectedPath.split('/');
      while (parts.length && !entries.has(parts.join('/'))) parts.pop();
      selectedPath = parts.length ? parts.join('/') : null;
    }
    const draw = (e, depth) => {
      const summary = el('summary', { className: (e.slots.length ? '' : 'leaf') + (e.path === selectedPath ? ' selected' : '') }, label(e));
      summary.onclick = ev => {
        if (ev.offsetX > 14 || !e.slots.length) ev.preventDefault();
        selectedPath = e.path; render();
      };
      const d = el('details', { open: depth < 3 || (selectedPath || '').startsWith(e.path + '/') }, summary);
      for (const slot of e.slots) {
        d.append(el('div', { className: 'slot', textContent: slot.field }));
        for (const k of slot.kids) d.append(draw(k, depth + 1));
      }
      return d;
    };
    tree.replaceChildren(...(roots.length ? roots.map(r => draw(r, 0)) : [el('p', { className: 'muted', textContent: 'The scene is empty.' })]));
    renderInspector();
    renderRoutes();
  }

  function renderInspector() {
    const e = selectedPath && entries.get(selectedPath);
    if (!e) { $('inspectorTitle').textContent = 'Node'; inspector.replaceChildren(el('p', { className: 'muted', textContent: 'Select a node in the scene tree.' })); return; }
    $('inspectorTitle').textContent = e.info.type + (e.info.protoInstance ? ' (PROTO)' : '');
    const rows = [];
    const def = el('input', { value: e.info.def, placeholder: 'none', spellcheck: false });
    def.onchange = () => edit(() => doc.setDEF(e.node, def.value.trim()), def);
    rows.push(el('div', { className: 'row' }, el('label', { textContent: 'DEF' }), def));
    for (const f of doc.fields(e.node)) {
      // DEF has its own row; USE is how a node appears, not a value.
      if (f.nodes || f.access === 'inputOnly' || f.access === 'outputOnly' || f.name === 'DEF' || f.name === 'USE') continue;
      const text = doc.getText(e.node, f.name);
      if (text === null) continue;
      const long = text.length > 48 || text.includes('\n');
      const input = el(long ? 'textarea' : 'input', { value: text, spellcheck: false });
      if (long) input.rows = Math.min(8, Math.max(2, Math.ceil(text.length / 40)));
      input.onchange = () => edit(() => doc.setText(e.node, f.name, input.value), input);
      rows.push(el('div', { className: 'row' }, el('label', { title: `${f.name} (${f.type}, ${f.access})` }, f.name, el('small', { textContent: f.type })), input));
    }
    const slots = doc.fields(e.node).filter(f => f.nodes && (f.access === 'inputOutput' || f.access === 'initializeOnly'));
    const actions = [];
    if (slots.length && !e.use) {
      const type = el('input', { placeholder: 'Node type', spellcheck: false });
      type.setAttribute('list', 'nodeTypes');
      const field = el('select', {}, new Option('(containerField)', ''), ...slots.map(f => new Option(f.name, f.name)));
      const add = el('button', { textContent: 'Add child' });
      add.onclick = () => edit(() => {
        const child = doc.create(type.value.trim());
        doc.insert(e.node, field.value, -1, child);
        const slot = field.value || slotOf(e.node, child);
        if (slot) selectedPath = `${e.path}/${slot}.${doc.children(e.node, slot).lastIndexOf(child)}`;
      }, type);
      actions.push(el('div', { className: 'actions' }, type, field, add));
    }
    const del = el('button', { textContent: e.use ? 'Remove this USE' : 'Delete' });
    del.onclick = () => edit(() => doc.remove(e.parent, e.field, e.index));
    actions.push(el('div', { className: 'actions' }, del));
    inspector.replaceChildren(...rows, ...actions);
  }

  // The slot a just-inserted child landed in (its containerField).
  function slotOf(parent, child) {
    for (const f of doc.fields(parent)) if (f.nodes && doc.children(parent, f.name).includes(child)) return f.name;
    return null;
  }

  function renderRoutes() {
    $('routeList').replaceChildren(...doc.routes().map((r, i) => {
      const x = el('button', { textContent: '✕', title: 'Delete this ROUTE' });
      x.onclick = () => edit(() => doc.removeRoute(i));
      return el('li', {}, el('span', { textContent: `${r.fromNode}.${r.fromField} → ${r.toNode}.${r.toField}` }), x);
    }));
  }

  $('addRoot').onclick = () => edit(() => {
    const child = doc.create($('rootType').value.trim());
    doc.insert(0, '', -1, child);
    selectedPath = String(doc.children(0).length - 1);
  }, $('rootType'));
  $('addRoute').onclick = () => edit(() => {
    const end = (input) => {
      const t = input.value.trim(), dot = t.lastIndexOf('.');
      const node = dot > 0 ? doc.find(t.slice(0, dot)) : 0;
      if (!node) throw new Error(`"${t}" is not DEF.field for a DEF name in the scene`);
      return [node, t.slice(dot + 1)];
    };
    const [from, ff] = end($('routeFrom')), [to, tf] = end($('routeTo'));
    doc.addRoute(from, ff, to, tf);
    $('routeFrom').value = $('routeTo').value = '';
  });

  // Apply one edit to the document, then save. A failed edit leaves the
  // document as it was and marks the input.
  function edit(change, input) {
    if (!doc) return;
    input?.classList.remove('bad');
    try {
      change();
      fail(null);
    } catch (e) {
      if (input) { input.classList.add('bad'); input.title = String(e.message || e); }
      fail(e);
      return;
    }
    const text = doc.write(encoding);
    render();
    if (text === docText) return;
    history.push(docText);
    if (history.length > 50) history.shift();
    save(text);
  }

  function save(text) {
    saving = saving.then(async () => {
      try {
        const res = await fetch('/x3d-view/scene', { method: 'PUT', body: text,
          headers: { 'Content-Type': 'text/plain; charset=utf-8', 'X3D-View-Save': '1' } });
        if (!res.ok) throw new Error(`saving ${world.name} failed: HTTP ${res.status}`);
        docText = text;
        undoButton.disabled = !history.length;
      } catch (e) { fail(e); render(); }
    });
    return saving;
  }

  // Undo writes the previous text; the reload that follows rebuilds the document.
  function undo() {
    if (!history.length) return;
    const text = history.pop();
    docText = null;
    stale = true;
    save(text);
  }
  undoButton.onclick = undo;
  addEventListener('keydown', ev => {
    if (!doc || panel.hidden || ev.target.closest?.('input, textarea, select')) return;
    if ((ev.ctrlKey || ev.metaKey) && ev.key === 'z') { ev.preventDefault(); undo(); }
    else if (ev.key === 'Delete' && selectedPath) {
      const e = entries.get(selectedPath);
      if (e) edit(() => doc.remove(e.parent, e.field, e.index));
    }
  });

  return { setWorld, open, get doc() { return doc; }, select(path) { selectedPath = path; render(); }, saved: () => saving };
})();
// For tests and the console.
window.x3dView = { browser, editor };

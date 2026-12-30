// x3d-view.js — the page `x3d view` serves. It listens on /x3d-view/events
// for "world" events ({version, scene, name, editable, report}): each one
// carries the validate report of the saved file and reloads the world,
// keeping the bound viewpoint and the user's view. Scripts run in sandboxed
// Workers on the page's engine (x3d-script-host.js); the view draws with
// WebGPU, and says why where it cannot. An Anchor to another X3D world opens
// it here, with a button back to the scene. When the world is editable, the editor panel edits the document (x3d-edit.js) and saves it
// back with PUT /x3d-view/scene; the save comes back as the next world event.
import { loadRuntime } from './x3d.js';
import { X3DEditDocument, encodingOf } from './x3d-edit.js';
import { X3DScriptHosts } from './x3d-script-host.js';
import { canvasFont } from './x3d-canvas-font.js';
import { NavigationPickers, controlsList, fileName, linkOf, plural } from './x3d-viewer-ui.js';
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';

const $ = id => document.getElementById(id);
const canvas = $('view'), message = $('message'), status = $('status'), report = $('report'), items = $('items');

let gpuProblem = '';   // why WebGPU cannot draw; replaces every other view message
// Show `text` over the view ('' hides it). `state` is 'busy', 'error' or ''.
function say(text, state = '') {
  if (gpuProblem) { text = gpuProblem; state = 'error'; }
  message.className = state + (text && !gpuProblem && browser?.session ? ' beside' : '');
  message.firstElementChild.textContent = text;
  message.hidden = !text;
}

let browser = null, font, runtime, view = null;
const notes = [];
try {
  font = await canvasFont('system-ui', 500);
  runtime = await loadRuntime({ moduleUrl: './x3d_viewer_pagejs.js' });
  browser = runtime.createBrowser();
} catch (e) {
  say(`The viewer could not start: ${e.message}`, 'error');
  status.dataset.state = 'err';
  status.textContent = 'Not running';
  throw e;
}
browser.glyphs = font.metrics;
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
  $('renderer').hidden = false;
  $('renderer').textContent = 'WebGPU required';
  $('renderer').title = why;
  $('all').disabled = $('reset').disabled = true;
  say(why);
}
try {
  view = await startWebGPUCanvas(canvas, browser, { glyphAtlas: font.atlas, onLost: why => { noWebGPU(why); showReport(); } });
} catch (e) { noWebGPU(e.message); }

const pickers = new NavigationPickers(browser, $('viewpoints'), $('modes'));
$('all').onclick = () => browser.session && browser.viewAll();
$('reset').onclick = () => browser.session && browser.resetView();
$('toggle').onclick = () => openReport(report.hidden);
$('closeReport').onclick = () => openReport(false);
$('help').append(controlsList());
function openHelp(on) {
  $('help').style.top = `${$('helpToggle').getBoundingClientRect().bottom + 6}px`;
  $('help').hidden = !on;
  $('helpToggle').setAttribute('aria-expanded', String(on));
}
$('helpToggle').onclick = () => openHelp($('help').hidden);
canvas.addEventListener('pointerdown', () => {
  openHelp(false);
  if (message.classList.contains('beside') && message.classList.contains('error')) say('');   // the report still lists it
});
addEventListener('keydown', ev => { if (ev.key === 'Escape') openHelp(false); });
// The editor starts below the header, however many rows the header wraps to.
new ResizeObserver(([e]) => document.body.style.setProperty('--below-header', `${e.target.getBoundingClientRect().bottom + 8}px`))
  .observe(document.querySelector('header'));

setInterval(() => {
  if (!browser.session) return;
  try {
    pickers.sync();
    drainScriptLog();
  } catch (e) { console.error(e); }
}, 200);

// ---- the report: what validate, the load, the world's files and its Scripts said ----
let validation = null, loadError = null;
let scriptLines = [];   // what the world's Scripts printed or raised since it loaded, the last 50 lines
let missing = [];       // files the world asked for that did not load
let shaders = [];       // why each unusable shader program was rejected
browser.addEventListener('worldunload', () => { scriptLines = []; });
browser.addEventListener('error', ev => { loadError = ev.detail.error; showReport(); });
browser.addEventListener('resource', ({ detail: r }) => {
  if (r.state !== 'failed' || missing.some(m => m.url === r.url)) return;
  missing.push(r);
  showReport();
});
browser.addEventListener('shader', ({ detail: { error } }) => {
  if (shaders.includes(error)) return;
  shaders.push(error);
  showReport();
});
function drainScriptLog() {
  const text = browser.scriptLog();
  if (!text) return;
  scriptLines = scriptLines.concat(text.replace(/\n$/, '').split('\n')).slice(-50);
  showReport();
}
function openReport(on) {
  report.hidden = !on;
  $('toggle').setAttribute('aria-expanded', String(on));
}
let shown = '';   // the problems the report last opened by itself for
function showReport() {
  const list = [...notes];
  if (validation?.error) list.push({ severity: 'error', category: 'parse', message: validation.error });
  list.push(...validation?.diagnostics || [], ...validation?.hints || []);
  if (loadError) list.push({ severity: 'error', category: 'load', message: String(loadError.message || loadError) });
  for (const r of missing)
    list.push({ severity: 'warning', category: r.kind, message: `${r.url.replace(`${location.origin}/scene/`, '')} did not load: ${r.error}` });
  for (const error of shaders) list.push({ severity: 'warning', category: 'shader', message: `a shader was not used: ${error}` });
  const problems = list.map(d => d.message).join('\n');
  for (const line of scriptLines)
    list.push({ severity: / error: /.test(line) ? 'error' : 'info', category: 'script', message: line });
  items.replaceChildren(...(list.length ? list : [null]).map(d => {
    const li = document.createElement('li');
    li.className = d ? d.severity : 'muted';
    li.textContent = d ? `${d.severity} [${d.category}] ${d.message}` : 'No problems found.';
    return li;
  }));
  const count = severity => list.filter(d => d.severity === severity).length;
  const errors = count('error'), warnings = count('warning');
  status.dataset.state = errors ? 'err' : warnings ? 'warn' : 'ok';
  status.textContent = [errors && plural(errors, 'error'), warnings && plural(warnings, 'warning')].filter(Boolean).join(', ') || 'Valid';
  status.title = validation?.error || !validation ? '' : `Fits X3D ${validation.versionFit}, profile ${validation.profileFit}`;
  // Open for something new only, so a report the user closed stays closed across saves.
  const news = `${problems}\n${scriptLines.length ? 'script' : ''}`;
  if (!list.length) openReport(false);
  else if (news !== shown) openReport(true);
  shown = news;
}

// ---- the world ----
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

let world = null;        // the last "world" event
let visiting = null;     // the url of a world reached through an Anchor or a Script, or null
// The scene's name reaches the url as it is on disk, so escape its '#', '%' and '?'.
const sceneURL = () => new URL(world.scene.split('/').map(encodeURIComponent).join('/'), document.baseURI).href;
let shownURL = null;     // the url of the running world
let loading = Promise.resolve();   // loads run in order; a save during a load reloads once it finishes
const queue = step => { loading = loading.then(step).catch(e => console.error(e)); };

// Load the world at `url`, keeping the view when it is already the running one.
async function open(url) {
  say(`Loading ${fileName(url)}…`, 'busy');
  const res = await fetch(url, { cache: 'no-store' }).catch(e => { throw new Error(`${fileName(url)}: ${e.message}`); });
  if (!res.ok) throw new Error(`${fileName(url)}: HTTP ${res.status}`);
  const text = await res.text(), file = url.replace(/[?#].*$/, ''), base = file.slice(0, file.lastIndexOf('/') + 1);
  carriedView = shownURL === url ? captureView() : null;
  shownURL = null;
  loadError = null;
  missing = []; shaders = [];   // before the load: it fetches EXTERNPROTOs while the old world still runs
  await browser.loadString(text, base, url);
  shownURL = url;
  // The canvas holds its first frame until the world's images have decoded.
  if (view?.waiting) {
    say('Loading images…', 'busy');
    await Promise.race([view.ready, new Promise(done => { setTimeout(done, 10000); })]);
  }
  say('');
  return { text, base };
}
function showName() {
  $('name').textContent = visiting ? fileName(visiting) : world.name;
  document.title = `${$('name').textContent} · x3d view`;
  $('back').hidden = !visiting;
  $('back').textContent = `Back to ${world.name}`;
}
async function showWorld() {
  validation = world.report;
  loadError = null;
  showName();
  showReport();
  editor.setWorld(world);
  if (visiting) {
    try { await open(visiting); showReport(); } catch (e) { loadFailed(e); }
    return;
  }
  if (world.report.error) {
    say(browser.session ? `${world.name} does not parse. This is the last version that did.` : `${world.name} does not parse; see the report.`, 'error');
    editor.open(null);
    return;
  }
  try {
    const { text, base } = await open(sceneURL());
    await editor.open(text, base);
  } catch (e) { loadFailed(e); }
}
function loadFailed(e) {
  loadError = e;
  say(`The world did not load: ${e.message}`, 'error');
  showReport();
}

// Follow an Anchor or a Script's Browser.loadURL: an X3D world opens here, with a way back to the
// scene being served; anything else opens a page.
function follow(ev) {
  const link = linkOf(ev.detail, browser.baseURL);
  if (!link) return;
  if (!link.world) { window.open(link.url, link.target, 'noopener'); return; }
  queue(async () => {
    const from = visiting;
    visiting = link.url.replace(/#.*/, '') === sceneURL() ? null : link.url;
    try { await open(link.url); showName(); showReport(); } catch (e) { visiting = from; loadFailed(e); }
  });
}
browser.addEventListener('anchor', follow);
browser.addEventListener('loadurl', follow);
$('back').onclick = () => queue(() => { visiting = null; return showWorld(); });

const events = new EventSource('/x3d-view/events');
events.addEventListener('world', ev => {
  world = JSON.parse(ev.data);
  queue(showWorld);
});
events.onerror = () => {
  status.dataset.state = 'err';
  status.textContent = 'Disconnected';
  status.title = 'x3d view has stopped. Start it again on the same port and this page reconnects.';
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
    toggle.setAttribute('aria-expanded', String(!panel.hidden));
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
window.x3dView = { browser, editor, view };

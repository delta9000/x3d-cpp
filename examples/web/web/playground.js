// playground.js — the X3D playground: a source editor beside the running world. Each edit is
// parsed and validated (x3d-edit.js); a document that parses replaces the running world, keeping
// the user's view, and one that does not leaves the last world running with the error shown. With
// ?lesson=URL the lesson's exercises (x3d-lesson.js) are checked against the running world.
// What the world's Scripts print, and the errors they raise, show under the report.
// Scripts run on the QuickJS build (x3d_viewer), so the page needs no cross-origin isolation.
import { loadRuntime } from './x3d.js';
import { X3DEditDocument } from './x3d-edit.js';
import { loadLesson, LessonChecker, documentFacts } from './x3d-lesson.js';
import { canvasFont } from './x3d-canvas-font.js';

const $ = id => document.getElementById(id);
const source = $('source'), highlight = $('highlight'), gutter = $('gutter');
let canvas = $('view');
const statusChip = $('status'), message = $('message'), report = $('report');

const DEFAULT_SCENE = `<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Viewpoint description="Front" position="0 0 6"/>
    <Shape>
      <Appearance>
        <Material diffuseColor="0.9 0.5 0.1"/>
      </Appearance>
      <Box size="2 2 2"/>
    </Shape>
  </Scene>
</X3D>
`;

function say(text) { message.textContent = text; message.hidden = !text; }

// ---- what to open: a lesson, a scene, or the default scene; only urls of this site ----
const params = new URLSearchParams(location.search);
function sameSite(value) {
  if (!value) return null;
  const url = new URL(value, document.baseURI);
  if (url.origin !== new URL(document.baseURI).origin) throw new Error(`${value} is not on this site`);
  return url.href;
}
let lesson = null, start = DEFAULT_SCENE, sceneURL = new URL('playground.x3d', document.baseURI).href;
try {
  const lessonURL = sameSite(params.get('lesson')), sceneParam = sameSite(params.get('scene'));
  if (lessonURL) {
    lesson = await loadLesson(lessonURL);
    start = lesson.scene; sceneURL = lesson.sceneURL;
  } else if (sceneParam) {
    const res = await fetch(sceneParam);
    if (!res.ok) throw new Error(`${sceneParam}: HTTP ${res.status}`);
    start = await res.text(); sceneURL = sceneParam;
  }
} catch (e) {
  say(`Could not open the lesson: ${e.message}`);
  throw e;
}
const base = sceneURL.slice(0, sceneURL.lastIndexOf('/') + 1);
if (lesson?.title) { $('title').textContent = lesson.title; document.title = `${lesson.title} · X3D playground`; }
if (window.self !== window.top) { $('window').href = location.href; $('window').hidden = false; }

// ---- the editor: a textarea over a highlighted copy, with line numbers ----
const esc = s => s.replace(/[&<>]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;' })[c]);
const span = (cls, s) => `<span class="${cls}">${esc(s)}</span>`;
function highlightXML(text) {
  let out = '';
  const re = /(<!--[\s\S]*?(?:-->|$))|(<!\[CDATA\[[\s\S]*?(?:\]\]>|$))|(<\/?[\w:.-]+)|("[^"]*"?|'[^']*'?)|([\w:.-]+)(?==)|(\/?>|\?>|<\?[\w-]*)/g;
  let last = 0, inTag = false;
  for (let m; (m = re.exec(text));) {
    out += esc(text.slice(last, m.index)); last = re.lastIndex;
    if (m[1]) out += span('t-com', m[1]);
    else if (m[2]) out += span('t-str', m[2]);
    else if (m[3]) { out += span('t-tag', m[3]); inTag = true; }
    else if (m[4]) out += inTag ? span('t-str', m[4]) : esc(m[4]);
    else if (m[5]) out += inTag ? span('t-attr', m[5]) : esc(m[5]);
    else { out += span('t-punc', m[6]); inTag = m[6].startsWith('<?'); }
  }
  return out + esc(text.slice(last));
}
function highlightClassic(text) {
  let out = '';
  const re = /(#[^\n]*)|("(?:[^"\\]|\\.)*"?)|\b(DEF|USE|ROUTE|TO|PROTO|EXTERNPROTO|IS|IMPORT|EXPORT|AS|PROFILE|COMPONENT|META|UNIT|TRUE|FALSE|NULL|inputOnly|outputOnly|initializeOnly|inputOutput)\b|\b([A-Z][\w]*)\b|(-?\b\d[\d.eE+-]*)/g;
  let last = 0;
  for (let m; (m = re.exec(text));) {
    out += esc(text.slice(last, m.index)); last = re.lastIndex;
    out += m[1] ? span('t-com', m[1]) : m[2] ? span('t-str', m[2]) : m[3] ? span('t-kw', m[3]) : m[4] ? span('t-tag', m[4]) : span('t-num', m[5]);
  }
  return out + esc(text.slice(last));
}
let badLine = 0;
function paint() {
  const text = source.value;
  highlight.innerHTML = (/^\s*</.test(text) ? highlightXML(text) : highlightClassic(text)) + '\n';
  const lines = text.split('\n').length;
  gutter.replaceChildren(...Array.from({ length: lines }, (_, i) => {
    const d = document.createElement('div');
    d.textContent = i + 1;
    if (i + 1 === badLine) d.className = 'bad';
    return d;
  }));
  scrolled();
}
function scrolled() {
  highlight.style.transform = `translate(${-source.scrollLeft}px, ${-source.scrollTop}px)`;
  gutter.scrollTop = source.scrollTop;
}
source.addEventListener('scroll', scrolled);
source.addEventListener('keydown', e => {
  if (e.key !== 'Tab' || e.ctrlKey || e.metaKey || e.altKey) return;   // Shift+Tab and Esc,Tab leave the editor
  if (e.shiftKey) return;
  e.preventDefault();
  document.execCommand('insertText', false, '  ');
});

// ---- the runtime and the view ----
const font = await canvasFont('system-ui', 500);
const runtime = await loadRuntime({ moduleUrl: './x3d_viewer.js' });
const browser = runtime.createBrowser();
browser.glyphs = font.metrics;

// The badge names the backend that is drawing now. WebGPU falls back to three.js when it
// is missing, fails to start, or loses its device later (driver reset, GPU process crash).
const badge = $('renderer');
function showRenderer(name, why = '') {
  badge.textContent = name;
  badge.title = why ? `${name}: ${why}` : `Drawing with ${name}`;
}
// A canvas keeps the first context type it was given, so three.js gets a fresh one after WebGPU touched it.
function freshCanvas() {
  const fresh = canvas.cloneNode(false);
  canvas.replaceWith(fresh);
  canvas = fresh;
}
async function useThree(why) {
  const { X3DThreeView } = await import('./x3d-three.js');
  new X3DThreeView(canvas, browser);
  showRenderer('three.js', why);
}
async function makeView() {
  if (!navigator.gpu) return useThree('WebGPU is not available in this browser');
  let device, view;
  try {
    const { requestDevice } = await import('./x3d-webgpu.js');
    const { WebGPUCanvas } = await import('./x3d-webgpu-canvas.js');
    device = await requestDevice();
    view = new WebGPUCanvas(canvas, device, browser, { glyphAtlas: font.atlas });
  } catch (e) {
    console.warn(`WebGPU failed, using three.js: ${e.message}`);
    freshCanvas();
    return useThree(`WebGPU failed to start (${e.message})`);
  }
  showRenderer('WebGPU');
  device.lost.then(async info => {
    if (info.reason === 'destroyed') return;
    console.warn(`WebGPU device lost, using three.js: ${info.message}`);
    view.dispose();
    freshCanvas();
    await useThree(`the WebGPU device was lost (${info.message || 'no reason given'})`);
  });
}
await makeView();
$('all').onclick = () => browser.session && browser.viewAll();
const vpSelect = $('viewpoints');
vpSelect.onchange = () => browser.bindViewpoint(+vpSelect.value);
browser.addEventListener('load', () => {
  const vps = browser.viewpoints();
  vpSelect.replaceChildren(...vps.map(v => new Option(v.description || `${v.type} ${v.index + 1}`, v.index)));
  vpSelect.hidden = vps.length < 2;
});
const syncViewpoint = () => {
  if (!browser.session || vpSelect.hidden) return;
  try { const bound = browser.navigation().boundViewpoint; if (bound >= 0 && +vpSelect.value !== bound) vpSelect.value = bound; } catch { /* no session */ }
};

// The user's view, carried from one load of the world to the next.
let carried = null;
browser.addEventListener('load', () => {
  const v = carried;
  carried = null;
  if (!v) return;
  try {
    if (v.viewpoint >= 0 && v.viewpoint !== browser.navigation().boundViewpoint) browser.bindViewpoint(v.viewpoint);
    browser.setViewOffset(v.offset);
  } catch { /* a world without that viewpoint keeps its own view */ }
});
function captureView() {
  if (!browser.session) return null;
  try { return { viewpoint: browser.navigation().boundViewpoint, offset: browser.viewOffset() }; } catch { return null; }
}

// ---- the report and the exercises ----
function showReport(items) {
  report.replaceChildren(...items.map(d => {
    const li = document.createElement('li');
    li.className = d.severity;
    li.textContent = `${d.severity} [${d.category}] ${d.message}`;
    return li;
  }));
  const errors = items.filter(d => d.severity === 'error').length, warnings = items.length - errors;
  statusChip.dataset.state = errors ? 'err' : warnings ? 'warn' : 'ok';
  statusChip.textContent = errors ? `${errors} error${errors > 1 ? 's' : ''}` : warnings ? `${warnings} warning${warnings > 1 ? 's' : ''}` : 'Valid';
}
// `code` spans in lesson text; everything else is plain text.
function rich(text) {
  return String(text).split(/(`[^`]*`)/).filter(Boolean).map(part => {
    if (!part.startsWith('`')) return document.createTextNode(part);
    const c = document.createElement('code'); c.textContent = part.slice(1, -1); return c;
  });
}
const checker = new LessonChecker(browser, lesson?.exercises || []);
const doneKey = `x3d-playground-done:${lesson?.url}`;
try { JSON.parse(localStorage.getItem(doneKey) || '[]').forEach((d, i) => { if (i < checker.passed.length) checker.passed[i] = !!d; }); } catch { /* storage off */ }
function saveDone() { try { localStorage.setItem(doneKey, JSON.stringify(checker.passed)); } catch { /* storage off */ } }
function showExercises() {
  if (!lesson?.exercises.length) return;
  $('exercises').hidden = false;
  const done = checker.passed.filter(Boolean).length, all = lesson.exercises.length;
  $('progress').textContent = `Exercises · ${done} of ${all} done`;
  $('tasks').replaceChildren(...lesson.exercises.map((ex, i) => {
    const li = document.createElement('li'), task = document.createElement('span');
    task.append(...rich(ex.task));
    li.append(task);
    li.classList.toggle('done', checker.passed[i]);
    if (ex.hint) {
      const d = document.createElement('details'), s = document.createElement('summary');
      s.textContent = 'Hint'; d.append(s, ...rich(ex.hint));
      li.append(d);
    }
    return li;
  }));
}
// Hints keep their open state across re-renders.
function refreshExercises() {
  const open = [...$('tasks').querySelectorAll('details')].map(d => d.open);
  showExercises();
  $('tasks').querySelectorAll('details').forEach((d, i) => { d.open = !!open[i]; });
}
// Script output (Browser.print and errors) since the world loaded, the last 200 lines.
const consoleBox = $('console');
let consoleLines = [];
function drainScriptLog() {
  const text = browser.scriptLog();
  if (!text) return;
  consoleLines = consoleLines.concat(text.replace(/\n$/, '').split('\n')).slice(-200);
  consoleBox.textContent = consoleLines.join('\n');
  consoleBox.scrollTop = consoleBox.scrollHeight;
}
setInterval(() => {
  for (const step of [drainScriptLog, syncViewpoint, () => { if (checker.sample()) { saveDone(); refreshExercises(); } }])
    try { step(); } catch (e) { console.error(e); }
}, 200);

// ---- apply edits: parse and validate, then replace the running world ----
const storeKey = `x3d-playground:${lesson?.url || sceneURL}`;
const lineOf = msg => +(/\bline (\d+)/i.exec(msg)?.[1] || 0);
let queued = null, running = false;
async function apply(text) {
  queued = text;
  if (running) return;
  running = true;
  while (queued !== null) {
    const t = queued;
    queued = null;
    await load(t);
  }
  running = false;
}
async function load(text) {
  let doc = null, items, facts;
  try {
    doc = await X3DEditDocument.load(browser, text, base);
    items = doc.validate(); facts = documentFacts(doc);
  } catch (e) {
    badLine = lineOf(e.message); paint();
    showReport([{ severity: 'error', category: 'parse', message: e.message }]);
    say(browser.session ? '' : 'The scene does not parse; see the report below.');
    return;
  } finally { doc?.free(); }
  badLine = 0; paint();
  try {
    carried = captureView();
    consoleLines = []; consoleBox.textContent = '';
    await browser.loadString(text, base, sceneURL);
    say('');
    showReport(items);
  } catch (e) {
    showReport([...items, { severity: 'error', category: 'load', message: e.message }]);
    say('The world did not load; see the report below.');
  }
  checker.begin(text, facts);
  refreshExercises();
}

let timer = 0;
function edited() {
  paint();
  try { localStorage.setItem(storeKey, source.value); } catch { /* storage off */ }
  clearTimeout(timer);
  timer = setTimeout(() => apply(source.value), 300);
}
source.addEventListener('input', edited);
function setText(text) { source.value = text; source.scrollTop = 0; edited(); }

$('reset').onclick = () => {
  showingSolution = false; $('solution').textContent = 'Solution';
  checker.reset(); saveDone(); refreshExercises();
  setText(start);
};
let showingSolution = false, mine = '';
if (lesson?.solution) {
  $('solution').hidden = false;
  $('solution').onclick = () => {
    showingSolution = !showingSolution;
    if (showingSolution) { mine = source.value; setText(lesson.solution); }
    else setText(mine);
    $('solution').textContent = showingSolution ? 'My version' : 'Solution';
  };
}

let saved = null;
try { saved = localStorage.getItem(storeKey); } catch { /* storage off */ }
source.value = saved ?? start;
paint();
showExercises();
say('');
await apply(source.value);

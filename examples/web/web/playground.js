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
import { startWebGPUCanvas } from './x3d-webgpu-canvas.js';

const $ = id => document.getElementById(id);
const source = $('source'), highlight = $('highlight'), gutter = $('gutter');
const canvas = $('view');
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

let gpuProblem = '';   // why WebGPU cannot draw; replaces every other view message
function say(text) { if (gpuProblem) text = gpuProblem; message.textContent = text; message.hidden = !text; }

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
  say(`Could not open the ${params.get('lesson') ? 'lesson' : 'scene'}: ${e.message}`);
  throw e;
}
const base = sceneURL.slice(0, sceneURL.lastIndexOf('/') + 1);
if (lesson?.title) { $('title').textContent = lesson.title; document.title = `${lesson.title} · X3D playground`; }
document.body.classList.toggle('embedded', window.self !== window.top);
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
let leaving = false;   // Esc was the last key: let Tab move the focus out of the editor
source.addEventListener('keydown', e => {
  const leave = leaving;
  leaving = e.key === 'Escape';
  if (e.isComposing || e.ctrlKey || e.metaKey || e.altKey || e.shiftKey) return;
  let text;
  if (e.key === 'Tab' && !leave) text = '  ';
  else if (e.key === 'Enter') text = '\n' + /^[ \t]*/.exec(source.value.slice(source.value.lastIndexOf('\n', source.selectionStart - 1) + 1, source.selectionStart))[0];
  else return;
  e.preventDefault();
  document.execCommand('insertText', false, text);   // keeps the undo history
});
/** Select a line of the source and scroll it into view. */
function goToLine(n) {
  const lines = source.value.split('\n'), at = lines.slice(0, n - 1).join('\n').length + (n > 1 ? 1 : 0);
  showPane('code');
  source.focus();
  source.setSelectionRange(at, at + (lines[n - 1] || '').length);
  source.scrollLeft = 0;
  source.scrollTop = Math.max(0, (n - 1) / lines.length * source.scrollHeight - source.clientHeight / 2);
}

// On a narrow page one pane shows under the world: the code or the exercises.
function showPane(pane) {
  document.body.dataset.pane = pane;
  for (const b of document.querySelectorAll('#tabs button')) b.setAttribute('aria-pressed', b.dataset.pane === pane);
}
for (const b of document.querySelectorAll('#tabs button')) b.onclick = () => showPane(b.dataset.pane);
if (lesson?.exercises.length) document.body.dataset.lesson = '';
showPane(lesson?.exercises.length ? 'exercises' : 'code');

// ---- the runtime and the view ----
const font = await canvasFont('system-ui', 500);
const runtime = await loadRuntime({ moduleUrl: './x3d_viewer.js' });
const browser = runtime.createBrowser();
browser.glyphs = font.metrics;

// WebGPU is the only renderer. Where it is missing, fails to start or loses its device, the view
// shows why in place of the world, and the badge says the same.
const badge = $('renderer');
function noWebGPU(why) {
  gpuProblem = why;
  badge.textContent = 'WebGPU required';
  badge.dataset.state = 'err';
  badge.title = why;
  say(why);
}
try {
  await startWebGPUCanvas(canvas, browser, { glyphAtlas: font.atlas, onLost: noWebGPU });
  badge.textContent = 'WebGPU';
  badge.dataset.state = 'ok';
  badge.title = 'Drawing with WebGPU';
} catch (e) { noWebGPU(e.message); }
// The focus ring is for keyboard focus: a press on the view focuses it without one.
canvas.addEventListener('pointerdown', () => { canvas.dataset.pressed = ''; }, { capture: true });
canvas.addEventListener('blur', () => { delete canvas.dataset.pressed; });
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
    const text = `${d.severity} [${d.category}] ${d.message}`, line = d.category === 'parse' ? lineOf(d.message) : 0;
    if (line) {
      const b = document.createElement('button');
      b.textContent = text; b.title = `Go to line ${line}`; b.onclick = () => goToLine(line);
      li.append(b);
    } else li.textContent = text;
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
function listExercises() {
  if (!lesson?.exercises.length) return;
  $('exercises').hidden = false;
  $('tasks').replaceChildren(...lesson.exercises.map((ex, i) => {
    const li = document.createElement('li'), task = document.createElement('span');
    task.className = 'task';
    task.append(...rich(ex.task));
    li.append(task);
    if (ex.hint) {
      const b = document.createElement('button'), hint = document.createElement('p');
      hint.className = 'hint'; hint.id = `hint-${i}`; hint.hidden = true;
      hint.append(...rich(ex.hint));
      b.className = 'hint-button'; b.textContent = 'Hint';
      b.setAttribute('aria-controls', hint.id);
      b.setAttribute('aria-expanded', 'false');
      b.onclick = () => { hint.hidden = !hint.hidden; b.setAttribute('aria-expanded', String(!hint.hidden)); };
      task.append(b);
      li.append(hint);
    }
    return li;
  }));
  if (lesson.next) {
    const a = document.createElement('a');
    a.href = sameSite(new URL(lesson.next.page, lesson.url)); a.target = '_top';
    a.textContent = `Next: ${lesson.next.title}`;
    $('next').append('All done. ', a);
  } else $('next').textContent = 'All done. That was the last lesson.';
}
function showProgress() {
  if (!lesson?.exercises.length) return;
  const done = checker.passed.filter(Boolean).length, all = lesson.exercises.length;
  $('progress').textContent = `Exercises · ${done} of ${all} done${showingSolution ? ' · showing the solution' : ''}`;
  $('exercises-tab').textContent = `Exercises ${done}/${all}`;
  [...$('tasks').children].forEach((li, i) => li.classList.toggle('done', checker.passed[i]));
  $('next').hidden = done < all;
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
  for (const step of [drainScriptLog, syncViewpoint, 
      () => { if (counting && checker.sample()) { saveDone(); showProgress(); } }])
    try { step(); } catch (e) { console.error(e); }
}, 200);

// ---- apply edits: parse and validate, then replace the running world ----
const storeKey = `x3d-playground:${lesson?.url || sceneURL}`;
// The exercises are checked only while the running world is the reader's own: not the solution, and
// not a world that Reset or "My version" is about to replace.
let counting = false, showingSolution = false;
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
  counting = !showingSolution && text === source.value;
  showProgress();
}

let timer = 0;
function edited() {
  paint();
  if (!showingSolution) try {
    if (source.value === start) localStorage.removeItem(storeKey); else localStorage.setItem(storeKey, source.value);
  } catch { /* storage off */ }
  clearTimeout(timer);
  timer = setTimeout(() => apply(source.value), 300);
}
source.addEventListener('input', () => { offerUndo(null); edited(); });
function setText(text) { counting = false; source.value = text; source.scrollTop = source.scrollLeft = 0; edited(); }

let mine = '';
function showSolution(on) {
  if (on === showingSolution) return;
  showingSolution = on;
  $('solution').textContent = on ? 'My version' : 'Solution';
  showProgress();
}
if (lesson?.solution) {
  $('solution').hidden = false;
  $('solution').onclick = () => {
    offerUndo(null);
    if (!showingSolution) mine = source.value;
    showSolution(!showingSolution);
    setText(showingSolution ? lesson.solution : mine);
  };
}

// Reset can be undone until the next edit.
let undo = null;
function offerUndo(state) { undo = state; $('reset').textContent = undo ? 'Undo reset' : 'Reset'; }
$('reset').onclick = () => {
  const before = undo;
  if (before) {
    offerUndo(null);
    checker.passed = before.passed;
  } else {
    offerUndo({ text: showingSolution ? mine : source.value, passed: checker.passed });
    showSolution(false);
    checker.reset();
  }
  saveDone(); showProgress();
  setText(before ? before.text : start);
};

let saved = null;
try { saved = localStorage.getItem(storeKey); } catch { /* storage off */ }
source.value = saved ?? start;
paint();
listExercises();
showProgress();
say('');
await apply(source.value);

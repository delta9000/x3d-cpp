// The Learn X3D lessons (docs/wiki/tutorials/learn-x3d/scenes): every starting scene and solution
// validates without errors; each exercise fails on the starting scene and passes on the solution,
// with the lesson's test input (pointer moves, waits) applied to both, checked the way the
// playground checks it (x3d-lesson.js).
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { page } from './harness.mjs';

const lessons = resolve(fileURLToPath(import.meta.url), '../../../../docs/wiki/tutorials/learn-x3d/scenes');
const { loadRuntime } = await page('x3d.js');
const { X3DEditDocument } = await page('x3d-edit.js');
const { LessonChecker, documentFacts } = await page('x3d-lesson.js');

// The runtime fetches Inline, texture and Script urls; serve file: urls from disk.
const netFetch = globalThis.fetch;
globalThis.fetch = async (url, init) => {
  const u = new URL(String(url));
  if (u.protocol !== 'file:') return netFetch(url, init);
  try { return new Response(readFileSync(fileURLToPath(u))); } catch { return new Response(null, { status: 404 }); }
};

const runtime = await loadRuntime({ moduleUrl: pathToFileURL(resolve(process.env.X3D_WEB_SITE || 'build-web/compile/site', 'x3d_viewer.js')).href });
const browser = runtime.createBrowser();
const base = pathToFileURL(lessons).href + '/';

async function facts(text) {
  const doc = await X3DEditDocument.load(browser, text, base);
  try { return { diagnostics: doc.validate(), facts: documentFacts(doc) }; } finally { doc.free(); }
}

// Load `text`, apply the exercise's test input while sampling, and say whether it passed.
async function passes(text, exercise) {
  const { facts: f } = await facts(text);
  await browser.loadString(text, base, base + 'lesson.x3d');
  const checker = new LessonChecker(browser, [exercise]);
  checker.begin(text, f);
  let t = 0;
  const step = () => { t += 0.05; browser.tick(t); checker.sample(); };
  browser.tick(0);
  await browser.resourcesSettled();
  for (let i = 0; i < 4; i++) step();
  for (const action of exercise.test || []) {
    if (action.pointer) {
      const p = action.pointer;
      browser.setPointer({ x: 0.5, y: 0.5, origin: p.origin, direction: p.direction, button: !!p.button });
      step();
    }
    for (let w = action.wait || 0; w > 0; w -= 0.05) step();
  }
  for (let i = 0; i < 4; i++) step();
  return checker.passed[0];
}

for (const name of readdirSync(lessons).filter(n => n.endsWith('.json')).sort()) {
  const lesson = JSON.parse(readFileSync(resolve(lessons, name), 'utf8'));
  const start = readFileSync(resolve(lessons, lesson.scene), 'utf8');
  const solution = readFileSync(resolve(lessons, lesson.solution), 'utf8');

  test(`${name}: the starting scene and the solution validate`, async () => {
    for (const [which, text] of [['start', start], ['solution', solution]]) {
      const { diagnostics } = await facts(text);
      assert.deepEqual(diagnostics, [], `${which}: ${JSON.stringify(diagnostics)}`);
    }
    assert.ok(lesson.exercises.length >= 3, 'a lesson has at least three exercises');
  });

  lesson.exercises.forEach((exercise, i) => {
    test(`${name} exercise ${i + 1}: open on the starting scene, done on the solution`, async () => {
      assert.equal(await passes(start, exercise), false, 'passes before any change');
      assert.equal(await passes(solution, exercise), true, 'fails on the solution');
    });
  });
}

// Lesson 11's walker (examples/web/gen_walker.py), shown beside the editor: it validates, its
// motion turns the joints, and the skin follows them.
test('the lesson 11 walker validates and walks', async () => {
  const text = readFileSync(resolve(lessons, '11-walker.x3d'), 'utf8');
  const { diagnostics } = await facts(text);
  assert.deepEqual(diagnostics, []);
  await browser.loadString(text, base, base + '11-walker.x3d');
  browser.tick(0);
  await browser.resourcesSettled();
  browser.delta(true);
  const shapes = text.match(/<Shape containerField="skin">/g).length;
  const knee = () => browser.node('l_knee').get('rotation');
  const before = knee();
  browser.tick(0.3);
  const skins = browser.delta().skin;
  assert.notDeepEqual(knee(), before, 'the walk turns the knee');
  assert.equal(skins.length, shapes, 'every skin Shape gets a new pose');
  const mesh = browser.itemMesh(skins[0], true).positions.slice();
  browser.tick(0.6);
  assert.notDeepEqual(browser.itemMesh(skins[0], true).positions, mesh, 'the skin moves');
});

// The playground marks the line a message names in its margin.
test('the report names the line of a mistake', async () => {
  const text = `<X3D profile='Interchange' version='4.0'>\n<Scene>\n<Spher/>\n<Shape><Sphere raduis='1'/></Shape>\n</Scene></X3D>`;
  const { diagnostics } = await facts(text);
  assert.deepEqual(diagnostics.map(d => d.line).sort(), [3, 4], JSON.stringify(diagnostics));
  await assert.rejects(facts(text.replace('</Shape>', '')), { line: 5 });
});

test('each lesson leads to the next one', () => {
  const names = readdirSync(lessons).filter(n => n.endsWith('.json')).sort();
  names.forEach((name, i) => {
    const { next } = JSON.parse(readFileSync(resolve(lessons, name), 'utf8'));
    if (i === names.length - 1) { assert.equal(next, undefined); return; }
    assert.equal(next.title, JSON.parse(readFileSync(resolve(lessons, names[i + 1]), 'utf8')).title);
    assert.ok(existsSync(resolve(lessons, next.page.replace(/\/$/, '.md'))), `${name}: ${next.page} is a page`);
  });
});

test('a source check takes attributes in any order and skips comments', () => {
  const { exercises } = JSON.parse(readFileSync(resolve(lessons, '08-prototypes.json'), 'utf8'));
  const checks = exercises[1].check.all;
  const met = text => {
    const checker = new LessonChecker(browser, []);
    checker.begin(text);
    return checks.every(c => checker.evaluate(c));
  };
  const answer = `<field value='1' type='SFFloat' accessType='initializeOnly' name='size'/>
    <connect protoField='size' nodeField='radius'/>
    <ProtoInstance name='Ball' DEF='C'><fieldValue value='0.5' name='size'/></ProtoInstance>`;
  assert.equal(met(answer), true);
  assert.equal(met(`<!-- ${answer} -->`), false);
  assert.equal(met(answer.replace("DEF='C'", "DEF='C'/><ProtoInstance DEF='E'")), false, 'the size is on another instance');
});

test('every lesson scene is used by a lesson', () => {
  const used = new Set(['parts/tree.x3d', 'checker.png', '11-walker.x3d', '11-walker-floor.png']);
  for (const name of readdirSync(lessons).filter(n => n.endsWith('.json'))) {
    const lesson = JSON.parse(readFileSync(resolve(lessons, name), 'utf8'));
    used.add(name); used.add(lesson.scene); used.add(lesson.solution);
  }
  const files = readdirSync(lessons, { recursive: true }).map(String).filter(n => /\.\w+$/.test(n));
  assert.deepEqual(files.filter(n => !used.has(n.replace(/\\/g, '/'))), []);
});

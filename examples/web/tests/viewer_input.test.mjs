// What a viewer page relies on below its layout: keyboard input on the canvas, a newer load
// replacing an older one, the files a world asked for, and where Anchors lead.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, page } from './harness.mjs';

const { loadRuntime, SupersededError } = await page('x3d.js');
const { WebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const { linkOf } = await page('x3d-viewer-ui.js');
const runtime = await loadRuntime();
const BASE = 'http://localhost/';
const world = body => `<X3D profile='Full' version='4.0'><Scene>${body}</Scene></X3D>`;

// A canvas running `body`, with fire(type, init) delivering an event to its listeners.
async function running(body) {
  const listeners = new Map();
  const canvas = { ...fakeCanvas(), addEventListener: (type, fn) => listeners.set(type, [...listeners.get(type) || [], fn]) };
  const browser = runtime.createBrowser();
  const view = new WebGPUCanvas(canvas, fakeDevice(), browser, {});
  await browser.loadString(world(body), BASE, `${BASE}world.x3d`);
  const fire = (type, init = {}) => {
    const ev = { ctrlKey: false, shiftKey: false, altKey: false, metaKey: false, prevented: false, preventDefault() { this.prevented = true; }, ...init };
    for (const fn of listeners.get(type) || []) fn(ev);
    return ev;
  };
  const step = (n = 1) => { while (n--) browser.tick(browser.time + 0.1); };
  return { browser, fire, step, done() { view.dispose(); browser.dispose(); } };
}

test('Ctrl, Alt and Command combinations stay with the browser', async () => {
  const { browser, fire, step, done } = await running(`<NavigationInfo type='"WALK"'/><Viewpoint/>`);
  try {
    step();
    const at = () => browser.camera().view[14];
    const start = at();
    for (const mod of ['ctrlKey', 'altKey', 'metaKey']) {
      for (const [key, code] of [['s', 'KeyS'], ['ArrowLeft', 'ArrowLeft'], ['End', 'End']])
        assert.ok(!fire('keydown', { key, code, [mod]: true }).prevented, `${mod} ${key} reaches the browser`);
      step(3);
      fire('blur');
    }
    assert.equal(at(), start);
    assert.ok(fire('keydown', { key: 's', code: 'KeyS' }).prevented);
    step(3);
    assert.notEqual(at(), start, 'S alone moves the viewer');
  } finally { done(); }
});

test('Home, End, Page Up and Page Down go to the first, last, previous and next viewpoint', async () => {
  const { browser, fire, step, done } = await running(['a', 'b', 'c'].map(d => `<Viewpoint description='${d}'/>`).join(''));
  try {
    step();
    const bound = () => browser.viewpoints().find(v => v.bound)?.description;
    for (const [key, expected] of [['End', 'c'], ['PageDown', 'a'], ['PageUp', 'c'], ['PageUp', 'b'], ['Home', 'a']]) {
      assert.ok(fire('keydown', { key, code: key }).prevented);
      fire('keyup', { key, code: key });
      step();
      assert.equal(bound(), expected, key);
    }
  } finally { done(); }
});

test('an autoRefresh fetches its file again and keeps the old one when that fails', async () => {
  const browser = runtime.createBrowser(), fetched = globalThis.fetch;
  const answers = ['<Group DEF="One"/>', '<Group DEF="Two"/>', null];
  let count = 0;
  globalThis.fetch = async () => {
    const body = answers[count++];
    return body ? new Response(world(body)) : new Response('', { status: 503 });
  };
  try {
    await browser.loadString(world(`<Inline url='"cam.x3d"' autoRefresh='1'/><Inline url='"cam.x3d"'/>`), BASE, `${BASE}world.x3d`);
    for (const [time, requests] of [[0, 1], [0.1, 1], [0.5, 1], [1.2, 2], [1.3, 2], [2.5, 3], [2.6, 3]]) {
      browser.tick(time);
      await browser.resourcesSettled();
      assert.equal(count, requests, `at ${time} s`);
    }
    assert.equal(browser.resources()[0].state, 'ready');
  } finally { globalThis.fetch = fetched; browser.dispose(); }
});

test('a canvas that loses focus releases the keys it held', async () => {
  const { browser, fire, step, done } = await running(`<KeySensor DEF='K'/>`);
  try {
    const released = [];
    browser.node('K').on('keyRelease', v => released.push(v));
    browser.node('K').on('shiftKey', v => released.push(`shift ${v}`));
    step();
    fire('keydown', { key: 'Shift', code: 'ShiftLeft', shiftKey: true });
    fire('keydown', { key: 'Q', code: 'KeyQ', shiftKey: true });
    step(3);
    fire('blur');
    step(3);
    assert.deepEqual(released.sort(), ['Q', 'shift false', 'shift true']);
  } finally { done(); }
});

test('Enter and Backspace edit a StringSensor', async () => {
  const { browser, fire, step, done } = await running(`<StringSensor DEF='S'/>`);
  try {
    let final = null;
    browser.node('S').on('finalText', v => { final = v; });
    step();
    for (const [key, code] of [['h', 'KeyH'], ['i', 'KeyI'], ['x', 'KeyX'], ['Backspace', 'Backspace'], ['Enter', 'Enter']]) {
      fire('keydown', { key, code }); fire('keyup', { key, code });
    }
    step(12);
    assert.equal(final, 'hi');
  } finally { done(); }
});

test('each layer picks with its own camera and viewport', async () => {
  // The left half looks at its box from +Z, the right half at its box from +X.
  const { browser, fire, step, done } = await running(`<LayerSet activeLayer='1' order='1 2'>
    <Layer><Viewport clipBoundary='0 0.5 0 1'/><Viewpoint position='0 0 10'/>
      <Group><TouchSensor DEF='Left'/><Shape><Box/></Shape></Group></Layer>
    <Layer><Viewport clipBoundary='0.5 1 0 1'/><Viewpoint position='10 0 50' orientation='0 1 0 1.5708'/>
      <Transform translation='0 0 50'><TouchSensor DEF='Right'/><Shape><Box/></Shape></Transform></Layer></LayerSet>`);
  try {
    const over = { Left: false, Right: false };
    for (const def of ['Left', 'Right']) browser.node(def).on('isOver', v => { over[def] = v; });
    step(2);
    for (const [x, expected] of [[16, { Left: true, Right: false }], [48, { Left: false, Right: true }], [32, { Left: false, Right: false }]]) {
      fire('pointermove', { clientX: x, clientY: 32, pointerId: 1 });
      step(2);
      assert.deepEqual(over, expected, `pointer at ${x}`);
    }
  } finally { done(); }
});

test('the latest of two overlapping loads wins and the older one rejects as superseded', async () => {
  const browser = runtime.createBrowser(), fetched = globalThis.fetch;
  let answerSlow;
  globalThis.fetch = async url => {
    if (String(url).endsWith('slow.x3d')) await new Promise(r => { answerSlow = r; });
    return new Response(world(`<Group DEF='${String(url).includes('slow') ? 'Slow' : 'Quick'}'/>`));
  };
  globalThis.document ??= { baseURI: BASE };
  try {
    const slow = browser.loadURL(`${BASE}slow.x3d`);
    await browser.loadURL(`${BASE}quick.x3d`);
    answerSlow();
    await assert.rejects(slow, SupersededError);
    assert.ok(browser.node('Quick'), 'the newer world is still running');
  } finally { globalThis.fetch = fetched; browser.dispose(); }
});

test('a file that does not load is reported with its kind and reason', async () => {
  const browser = runtime.createBrowser(), fetched = globalThis.fetch;
  globalThis.fetch = async () => new Response('', { status: 404 });
  const view = new WebGPUCanvas(fakeCanvas(), fakeDevice(), browser, {});
  try {
    const failed = [];
    browser.addEventListener('resource', ev => failed.push(ev.detail));
    await browser.loadString(world(`<Inline url='"house.x3d"'/>
      <Shape><Appearance><ImageTexture url='"brick.png"'/></Appearance><Box/></Shape>`), BASE, `${BASE}world.x3d`);
    await view.ready;
    await browser.resourcesSettled();
    assert.deepEqual(failed.map(f => [f.url, f.kind, f.state, f.error]).sort(), [
      [`${BASE}brick.png`, 'texture', 'failed', 'HTTP 404'], [`${BASE}house.x3d`, 'inline', 'failed', 'HTTP 404']]);
    assert.deepEqual(browser.resources().map(r => r.kind), ['inline']);
  } finally { globalThis.fetch = fetched; view.dispose(); browser.dispose(); }
});

test('an Anchor leads to a world, a page or nowhere', () => {
  const link = (urls, parameters = []) => linkOf({ urls, parameters, baseURL: `${BASE}a/` });
  assert.deepEqual(link(['b.x3d?v=1#Door']), { url: `${BASE}a/b.x3d?v=1#Door`, world: true, target: '_blank' });
  assert.deepEqual(link(['#Here', 'page.html?from=a.x3d'], ['target=_self']), { url: `${BASE}a/page.html?from=a.x3d`, world: false, target: '_self' });
  assert.equal(link(['#Here']), null);
  // The library names the directory of an Inline world without its last slash.
  assert.equal(linkOf({ urls: ['b.x3d'], parameters: [], baseURL: `${BASE}a/sub` }).url, `${BASE}a/sub/b.x3d`);
  for (const url of ['javascript:alert(1)', ' JaVa\tscript:alert(1)//b.x3d', 'data:text/html,x', 'blob:https://a.test/1', 'file:///etc/passwd'])
    assert.equal(link([url], ['target=_self']), null, url);
});

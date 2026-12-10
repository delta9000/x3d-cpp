// Checks Scripts on the page engine (x3d_viewer_pagejs + x3d-script-host.js)
// in headless Chromium: the sandbox escape probes, runaway and memory-bomb
// Scripts, and a field-trace comparison with the QuickJS build over the suite's
// Script scenes and the demo worlds. Needs `mise run web` and Node with
// playwright. Prints a JSON report; exits 1 when an expectation fails.
//
//   node examples/web/script-sandbox/run.mjs [--only probes|runaway|memory|trace|speed]
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const { chromium } = require('playwright');

const HERE = path.dirname(new URL(import.meta.url).pathname);
const REPO = path.resolve(HERE, '../../..');
const SITE = path.resolve(process.env.X3D_WEB_SITE || path.join(REPO, 'build-web/site'));
const only = process.argv.includes('--only') ? process.argv[process.argv.indexOf('--only') + 1] : null;
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.wasm': 'application/wasm',
  '.x3d': 'model/x3d+xml', '.x3dv': 'model/x3d+vrml', '.json': 'application/json' };
// What a site serving the page engine must send: isolation for
// SharedArrayBuffer, and the Script worker's own CSP.
const ISOLATION = { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp' };
const WORKER_CSP = "default-src 'none'; script-src blob:; worker-src 'none'";

function resolve(urlPath) {
  if (urlPath.startsWith('/fs/')) return path.join(REPO, urlPath.slice(4));   // repo scenes and their resources
  if (urlPath.startsWith('/test/')) return path.join(HERE, urlPath.slice(6));
  return path.join(SITE, urlPath === '/' ? '/index.html' : urlPath);
}
const server = http.createServer((req, res) => {
  const url = new URL(req.url, 'http://localhost');
  const file = path.resolve(resolve(decodeURIComponent(url.pathname)));
  if (!file.startsWith(REPO) && !file.startsWith(SITE)) { res.writeHead(403); res.end(); return; }
  // The probe page asks for the worker without its CSP to show the boot check refuses it.
  const unguarded = url.pathname === '/test/worker-without-csp.js';
  fs.readFile(unguarded ? path.join(SITE, 'x3d-script-worker.js') : file, (err, data) => {
    if (err) { res.writeHead(404, ISOLATION); res.end(); return; }
    const headers = { ...ISOLATION, 'content-type': MIME[path.extname(file)] || 'application/octet-stream' };
    if (url.pathname === '/x3d-script-worker.js') headers['Content-Security-Policy'] = WORKER_CSP;
    if (unguarded) headers['content-type'] = 'text/javascript';
    res.writeHead(200, headers);
    res.end(data);
  });
});
await new Promise(r => server.listen(0, '127.0.0.1', r));
const origin = `http://127.0.0.1:${server.address().port}`;

const browser = await chromium.launch({ headless: true, args: (process.env.X3D_SANDBOX_CHROMIUM_ARGS || '').split(' ').filter(Boolean) });
const page = await browser.newPage();
const logs = [];
page.on('console', m => logs.push(`[${m.type()}] ${m.text()}`));
page.on('pageerror', e => logs.push(`[pageerror] ${e.message}`));
page.on('crash', () => logs.push('[crash] page crashed'));
await page.goto(`${origin}/test/sandbox.html`);
try {
  await page.waitForFunction(() => window.sandboxReady === true || window.sandboxError, null, { timeout: 60000 });
} catch (e) { console.error(logs.join('\n')); throw e; }
const setupError = await page.evaluate(() => window.sandboxError || null);
if (setupError) { console.error(setupError); process.exit(1); }

if (process.argv.includes('--eval')) {
  const r = await page.evaluate(process.argv[process.argv.indexOf('--eval') + 1]);
  console.log(JSON.stringify(r, null, 2), '\n', logs.join('\n'));
  process.exit(0);
}
const report = { failures: [] };
const fail = (what) => report.failures.push(what);

if (!only || only === 'probes') {
  const r = await page.evaluate(() => window.runProbes());
  report.probes = r;
  for (const [name, v] of Object.entries(r.inScript || {}))
    if (!String(v).startsWith('blocked') && !String(v).startsWith('absent') && !String(v).startsWith('ok')) fail(`probe ${name}: ${v}`);
  if (r.unguardedWorker !== 'refused') fail(`worker without CSP: ${r.unguardedWorker}`);
  if (r.pageAlive !== true) fail('page did not survive the probes');
}
if (!only || only === 'runaway') {
  const r = await page.evaluate(() => window.runRunaway());
  report.runaway = r;
  if (!(r.spinMs < 1500)) fail(`runaway tick took ${r.spinMs} ms`);
  if (r.killed < 1) fail('runaway Worker not killed');
  if (r.neighbourAfter !== r.neighbourBefore + 1) fail('the other Script stopped');
  if (!r.restarted) fail('runaway Script did not restart');
}
// Known limit, reported and not failed: a Worker that exhausts V8's heap ends
// the whole renderer process in Chromium (the QuickJS build caps its heap).
// Runs on its own page, last, so a crash cannot hide the other results.
async function memoryBomb() {
  const p = await browser.newPage();
  let crashed = false;
  p.on('crash', () => { crashed = true; });
  await p.goto(`${origin}/test/sandbox.html`);
  await p.waitForFunction(() => window.sandboxReady === true, null, { timeout: 60000 });
  try { return { ...(await p.evaluate(() => window.runMemoryBomb())), tabCrashed: false }; }
  catch (e) { return { tabCrashed: crashed || /crash/i.test(String(e.message)), error: String(e.message).split('\n')[0] }; }
}
if (!only || only === 'trace') {
  const scenes = fs.readdirSync(path.join(REPO, 'tests/scenes/Scripting')).filter(f => f.endsWith('.x3d'))
    .map(f => `tests/scenes/Scripting/${f}`);
  for (const w of ['scripts.x3d', 'portals.x3d']) scenes.push(`examples/web/web/worlds/${w}`);
  report.trace = [];
  // Negative control: the page build with Scripts off must differ, or the
  // comparison sees nothing.
  {
    const scene = 'examples/web/web/worlds/scripts.x3d';
    const text = fs.readFileSync(path.join(REPO, scene), 'utf8');
    const r = await page.evaluate(([t, b]) => window.runTrace(t, b, true), [text, `${origin}/fs/${path.dirname(scene)}/`]);
    report.traceControl = { scene, scriptsOff: true, ...r };
    if (!r.differ) fail('trace control: Scripts off made no difference');
  }
  for (const scene of scenes) {
    const text = fs.readFileSync(path.join(REPO, scene), 'utf8');
    const base = `${origin}/fs/${path.dirname(scene)}/`;
    const r = await page.evaluate(([t, b]) => window.runTrace(t, b), [text, base]);
    report.trace.push({ scene, ...r });
    if (r.error) fail(`${scene}: ${r.error}`);
    else if (r.differ) fail(`${scene}: ${r.differ} of ${r.values} values differ (first: ${r.first})`);
  }
}
if (!only || only === 'speed') report.speed = await page.evaluate(() => window.runSpeed());
if (!only || only === 'memory') report.memory = await memoryBomb();

report.pageLog = logs.filter(l => !l.includes('[log]')).slice(0, 40);
console.log(JSON.stringify(report, null, 2));
await browser.close();
server.close();
process.exit(report.failures.length ? 1 : 0);

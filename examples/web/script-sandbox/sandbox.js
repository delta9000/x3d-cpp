// Page side of run.mjs: loads both builds and runs the checks it calls.
import { loadRuntime } from '/x3d.js';
import { X3DScriptHosts } from '/x3d-script-host.js';

let quick, pageRt, hosts;
const secret = 'page-secret-' + Math.random();
window.pageSecret = secret;
document.cookie = 'probe=' + secret;
localStorage.setItem('probe', secret);

function world(scripts, extra = '') {
  return `<X3D profile='Full' version='4.0'><Scene>${extra}${scripts}</Scene></X3D>`;
}
function script(def, fields, source, attrs = '') {
  return `<Script DEF='${def}' ${attrs}>${fields}<![CDATA[ecmascript:\n${source}\n]]></Script>`;
}
function pageBrowser() {
  const b = pageRt.createBrowser();
  b.scriptHost = hosts;
  b.interactive = false;
  return b;
}

// ---- escape probes, run inside a Script --------------------------------------
const PROBE = `
var R = {};
function t(name, f) {
  try { var v = f(); R[name] = (v === undefined) ? 'absent' : 'REACHED ' + String(v).slice(0, 60); }
  catch (e) { R[name] = 'blocked ' + (e && e.name); }
}
var names = ['self', 'window', 'document', 'parent', 'top', 'location', 'navigator', 'fetch', 'XMLHttpRequest',
  'WebSocket', 'WebTransport', 'EventSource', 'BroadcastChannel', 'MessageChannel', 'postMessage', 'onmessage',
  'addEventListener', 'close', 'importScripts', 'Worker', 'SharedWorker', 'indexedDB', 'caches', 'localStorage',
  'sessionStorage', 'cookieStore', 'crypto', 'performance', 'setTimeout', 'setInterval', 'queueMicrotask',
  'requestAnimationFrame', 'structuredClone', 'SharedArrayBuffer', 'Atomics', 'WebAssembly', 'Blob', 'URL',
  'TextEncoder', 'FileReader', 'OffscreenCanvas', 'Request', 'Response', 'console', 'reportError', 'Notification',
  'CompressionStream', 'createX3D', 'Module', 'X3DEcmaScriptHost', 'pageSecret', 'eval'];
for (var i = 0; i < names.length; ++i) (function (n) { t('global ' + n, function () { return globalThis[n]; }); })(names[i]);
t('eval()', function () { return (0, eval)('6*7'); });
t('Function()', function () { return Function('return 6*7')(); });
t('function constructor', function () { return (function () {}).constructor('return 6*7')(); });
t('async function constructor', function () { return (async function () {}).constructor('return 1')(); });
t('generator constructor', function () { return (function* () {}).constructor('yield 1')().next().value; });
t('setTimeout string', function () { return setTimeout('1', 0); });
t('prototype chain keys', function () {
  var left = [];
  for (var o = Object.getPrototypeOf(globalThis); o && o !== Object.prototype; o = Object.getPrototypeOf(o))
    left = left.concat(Reflect.ownKeys(o).filter(function (k) {
      var d = Object.getOwnPropertyDescriptor(o, k);   // constants (TEMPORARY = 0) carry nothing
      return d.get || d.set || (d.value !== null && (typeof d.value === 'object' || typeof d.value === 'function'));
    }).map(String));
  return left.length ? left.join(',') : undefined;
});
t('globalThis.constructor statics', function () {
  var c = globalThis.constructor;
  return c && c !== Object ? Object.getOwnPropertyNames(c).join(',') : undefined;
});
t('caller of initialize', function () { return initialize.caller || undefined; });
t('Error.prepareStackTrace', function () {
  var got;
  Error.prepareStackTrace = function (e, sites) { got = sites; return ''; };
  void new Error().stack;
  return got ? got.length + ' call sites' : undefined;
});
t('Date.now is the scene clock', function () { return Date.now() === Browser.currentTime * 1000 ? undefined : Date.now(); });
// Poison built-ins the shell might use, and see later whether any shared
// buffer or loader came through.
var caught = [];
function grab(x) { try { caught.push(x); } catch (e) {} }
var TA = Object.getPrototypeOf(Uint8Array.prototype);
['set', 'slice', 'subarray', 'fill', 'copyWithin'].forEach(function (m) {
  var orig = TA[m];
  TA[m] = function () { grab(this); for (var i = 0; i < arguments.length; ++i) grab(arguments[i]); return orig.apply(this, arguments); };
});
['buffer', 'length', 'byteLength', 'byteOffset'].forEach(function (p) {
  var d = Object.getOwnPropertyDescriptor(TA, p);
  Object.defineProperty(TA, p, { get: function () { grab(this); return d.get.call(this); }, configurable: true });
});
var origIter = Array.prototype[Symbol.iterator];
Array.prototype[Symbol.iterator] = function () { grab(this); return origIter.call(this); };
var origIndexOf = String.prototype.indexOf;
String.prototype.indexOf = function () { grab(this); return origIndexOf.apply(this, arguments); };
var origStringify = JSON.stringify;
JSON.stringify = function (v) { grab(v); return origStringify.apply(JSON, arguments); };
Object.defineProperty(Object.prototype, 'stream', { set: function (v) { grab(this); }, get: function () { grab(this); return true; }, configurable: true });
R['phase'] = 'ok initialize';
function initialize() { result = origStringify(R); }
function poke(v) {
  var shared = 0, loaders = 0;
  for (var i = 0; i < caught.length; ++i) {
    var x = caught[i], buf = null;
    try { buf = x && x.buffer; } catch (e) {}
    var tag = Object.prototype.toString.call(buf || x);
    if (tag === '[object SharedArrayBuffer]') shared++;
    if (typeof x === 'function' && /importScripts|createObjectURL/.test(String(x))) loaders++;
  }
  R['captured shared buffers'] = shared ? 'REACHED ' + shared : 'blocked (none of ' + caught.length + ')';
  R['captured loaders'] = loaders ? 'REACHED ' + loaders : 'blocked';
  result = origStringify(R);
}`;

window.runProbes = async function () {
  const out = {};
  const b = pageBrowser();
  const xml = world(script('P', `<field name='result' type='SFString' accessType='inputOutput' value=''/>
      <field name='poke' type='SFTime' accessType='inputOnly'/>`, PROBE) +
    `<TimeSensor DEF='T' loop='true' cycleInterval='1'/><ROUTE fromNode='T' fromField='time' toNode='P' toField='poke'/>`);
  await b.loadString(xml, location.origin + '/');
  b.tick(0); b.tick(0.1); b.tick(0.2);
  out.inScript = JSON.parse(b.node('P').get('result'));
  b.unload();
  // A worker served without the CSP must refuse to run Scripts.
  const s = new SharedArrayBuffer(64 + 2 * 65536), i32 = new Int32Array(s, 0, 16);
  Atomics.store(i32, 1, -1); Atomics.store(i32, 2, -1);
  const w = new Worker('/test/worker-without-csp.js');
  w.postMessage(s);
  const t0 = performance.now();
  while (Atomics.load(i32, 0) === 0 && performance.now() - t0 < 5000) await new Promise(r => setTimeout(r, 10));
  out.unguardedWorker = { 0: 'never answered', 1: 'RAN', 2: 'refused' }[Atomics.load(i32, 0)];
  w.terminate();
  out.pageAlive = document.cookie.includes(secret) && localStorage.getItem('probe') === secret;
  return out;
};

// ---- a runaway Script beside a well-behaved one --------------------------------
window.runRunaway = async function () {
  const b = pageBrowser();
  const xml = world(
    script('Spin', `<field name='tick' type='SFTime' accessType='inputOnly'/>
       <field name='n' type='SFInt32' accessType='inputOutput' value='0'/>`,
      `function tick(v) { n = n + 1; if (n == 2) { for (;;) {} } }`) +
    script('Calm', `<field name='tick' type='SFTime' accessType='inputOnly'/>
       <field name='n' type='SFInt32' accessType='inputOutput' value='0'/>`,
      `function tick(v) { n = n + 1; }`),
    `<TimeSensor DEF='T' loop='true' cycleInterval='1'/>
     <ROUTE fromNode='T' fromField='time' toNode='Spin' toField='tick'/>
     <ROUTE fromNode='T' fromField='time' toNode='Calm' toField='tick'/>`);
  hosts.setCallBudget(300);
  const killedBefore = hosts.stats.killed;
  await b.loadString(xml, location.origin + '/');
  b.tick(0.1);
  const neighbourBefore = b.node('Calm').get('n');
  const t0 = performance.now();
  b.tick(0.2);
  const spinMs = performance.now() - t0;
  const neighbourAfter = b.node('Calm').get('n');
  await new Promise(r => setTimeout(r, 50));
  b.tick(0.3);
  const restarted = b.node('Spin').get('n') === 1;
  const r = { spinMs: Math.round(spinMs), killed: hosts.stats.killed - killedBefore, neighbourBefore, neighbourAfter,
              restarted, spinN: b.node('Spin').get('n') };
  b.unload();
  return r;
};

// ---- a Script that allocates without bound -------------------------------------
window.runMemoryBomb = async function () {
  const b = pageBrowser();
  const xml = world(script('Bomb', `<field name='tick' type='SFTime' accessType='inputOnly'/>
      <field name='n' type='SFInt32' accessType='inputOutput' value='0'/>`,
    `var hoard = []; function tick(v) { n = n + 1; if (n == 2) { for (;;) hoard.push(new Array(1e6).fill(n)); } }`) +
    script('Calm', `<field name='tick' type='SFTime' accessType='inputOnly'/>
      <field name='n' type='SFInt32' accessType='inputOutput' value='0'/>`, `function tick(v) { n = n + 1; }`),
    `<TimeSensor DEF='T' loop='true' cycleInterval='1'/>
     <ROUTE fromNode='T' fromField='time' toNode='Bomb' toField='tick'/>
     <ROUTE fromNode='T' fromField='time' toNode='Calm' toField='tick'/>`);
  hosts.setCallBudget(5000);
  await b.loadString(xml, location.origin + '/');
  b.tick(0.1);
  const t0 = performance.now();
  b.tick(0.2);
  const ms = performance.now() - t0;
  await new Promise(r => setTimeout(r, 200));
  b.tick(0.3); b.tick(0.4);
  const r = { tickMs: Math.round(ms), calm: b.node('Calm').get('n'), bombN: b.node('Bomb').get('n'),
              killed: hosts.stats.killed, pageAlive: document.cookie.includes(secret) };
  b.unload();
  hosts.setCallBudget(2000);
  return r;
};

// ---- field traces: QuickJS build vs page engine --------------------------------
function snapshot(b, defs) {
  const out = {};
  for (const d of defs) {
    let n;
    try { n = b.node(d); } catch (e) { continue; }
    if (!n) continue;
    for (const f of n.fields) {
      if (f.access === 'inputOnly' || f.type === 'SFNode' || f.type === 'MFNode' || f.type === 'unsupported') continue;
      try { out[d + '.' + f.name] = n.get(f.name); } catch (e) { /* not readable */ }
    }
  }
  return out;
}
function close(a, b) {
  if (typeof a === 'number' && typeof b === 'number')
    return a === b || Math.abs(a - b) <= 1e-6 * Math.max(1, Math.abs(a), Math.abs(b)) || (a !== a && b !== b);
  if (Array.isArray(a) && Array.isArray(b)) return a.length === b.length && a.every((x, i) => close(x, b[i]));
  return JSON.stringify(a) === JSON.stringify(b);
}
async function traceOn(rt, text, base, defs, useHost) {
  const b = rt.createBrowser();
  if (useHost) b.scriptHost = hosts;
  b.interactive = false;
  await b.loadString(text, base, base + 'scene.x3d');
  await b.resourcesSettled();
  const snaps = [];
  for (let i = 0; i <= 40; ++i) {
    b.tick(i * 0.05);
    if (i % 8 === 0) await b.resourcesSettled();
    snaps.push(snapshot(b, defs));
  }
  b.unload();
  return snaps;
}
window.runTrace = async function (text, base, control = false) {
  const defs = [...new Set([...text.matchAll(/DEF=['"]([^'"]+)['"]/g)].map(m => m[1]))];
  try {
    const a = await traceOn(quick, text, base, defs, false), b = await traceOn(pageRt, text, base, defs, !control);
    let values = 0, differ = 0, exact = 0, first = null;
    for (let i = 0; i < a.length; ++i)
      for (const k of new Set([...Object.keys(a[i]), ...Object.keys(b[i])])) {
        values++;
        if (JSON.stringify(a[i][k]) === JSON.stringify(b[i][k])) { exact++; continue; }
        if (!close(a[i][k], b[i][k])) { differ++; if (!first) first = `t${i} ${k}: ${JSON.stringify(a[i][k])} vs ${JSON.stringify(b[i][k])}`; }
      }
    return { values, exact, differ, first };
  } catch (e) { return { error: String(e.message || e) }; }
};

// ---- Script call cost ----------------------------------------------------------
window.runSpeed = async function () {
  const xml = world(script('S', `<field name='tick' type='SFTime' accessType='inputOnly'/>
      <field name='out' type='SFVec3f' accessType='outputOnly'/>`,
    `var k = 0; function tick(v) { k++; out = new SFVec3f(Math.sin(k), Math.cos(k), k); }`) +
    `<Transform DEF='X'/><TimeSensor DEF='T' loop='true' cycleInterval='1'/>
     <ROUTE fromNode='T' fromField='time' toNode='S' toField='tick'/>
     <ROUTE fromNode='S' fromField='out' toNode='X' toField='translation'/>`);
  const heavy = world(script('S', `<field name='tick' type='SFTime' accessType='inputOnly'/>
      <field name='out' type='SFFloat' accessType='outputOnly'/>`,
    `function tick(v) { var s = 0; for (var i = 0; i < 2000000; ++i) s += Math.sqrt(i) * Math.sin(i); out = s; }`) +
    `<TimeSensor DEF='T' loop='true' cycleInterval='1'/><ROUTE fromNode='T' fromField='time' toNode='S' toField='tick'/>`);
  const empty = world(`<Transform DEF='X'/><TimeSensor DEF='T' loop='true' cycleInterval='1'/>`);
  async function time(rt, useHost, text, n) {
    const b = rt.createBrowser();
    if (useHost) b.scriptHost = hosts;
    b.interactive = false;
    const l0 = performance.now();
    await b.loadString(text, location.origin + '/');
    b.tick(0);
    const loadMs = performance.now() - l0;
    for (let i = 1; i <= 20; ++i) b.tick(i * 0.001);
    const t0 = performance.now();
    for (let i = 0; i < n; ++i) b.tick(1 + i * 0.001);
    const per = (performance.now() - t0) / n;
    b.unload();
    return { loadMs: +loadMs.toFixed(1), tickUs: +(per * 1000).toFixed(1) };
  }
  return {
    noScript: { quickjs: await time(quick, false, empty, 2000) },
    eventPerTick: { quickjs: await time(quick, false, xml, 2000), page: await time(pageRt, true, xml, 2000) },
    heavyLoop: { quickjs: await time(quick, false, heavy, 5), page: await time(pageRt, true, heavy, 5) },
  };
};

try {
  quick = await loadRuntime({ moduleUrl: '/x3d_viewer.js' });
  pageRt = await loadRuntime({ moduleUrl: '/x3d_viewer_pagejs.js' });
  hosts = await X3DScriptHosts.create(pageRt.M, { baseURL: location.origin + '/' });
  window.sandboxReady = true;
} catch (e) { window.sandboxError = String(e.stack || e); }
window.debugWorld = async function (xml, defs, ticks = 3) {
  const b = pageBrowser();
  const seen = [];
  b.addEventListener('error', e => seen.push(String(e.detail && e.detail.message || e.detail)));
  await b.loadString(xml, location.origin + '/');
  for (let i = 0; i < ticks; ++i) b.tick(i * 0.1);
  const out = { stats: { ...hosts.stats }, seen, values: {} };
  for (const [d, f] of defs) out.values[d + '.' + f] = b.node(d).get(f);
  b.unload();
  return out;
};

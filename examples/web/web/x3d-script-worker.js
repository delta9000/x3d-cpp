// x3d-script-worker.js — one X3D Script on the page's own JavaScript engine.
//
// `mise run web` stages this file with adapters/x3drc/ecmascript/ecmascript_host.js
// prepended. The page side (x3d-script-host.js) starts one such Worker per
// Script and talks the X3DRC script-host wire to it through a
// SharedArrayBuffer. Scene Scripts are untrusted; the sandbox is:
//   - the Worker: its own thread and heap, no DOM, killed with terminate();
//   - its CSP (the server sends `default-src 'none'; script-src blob:;
//     worker-src 'none'`): no network, no eval or Function, no nested Workers;
//   - the boot below: it refuses to run when eval works (no CSP in force), then
//     deletes every global that is not an ECMAScript built-in, so storage,
//     messaging, timers, Atomics and SharedArrayBuffer are out of reach.
// Everything the wire needs is captured before the strip and called through
// Reflect.apply, so a Script that patches built-in prototypes never receives
// the shared buffer or the loader.
(function () {
  'use strict';
  var G = globalThis;
  var core = G.X3DEcmaScriptHost;
  var apply = Reflect.apply;
  var getProto = Object.getPrototypeOf;
  var ownKeys = Reflect.ownKeys;
  var defineProperty = Object.defineProperty;
  var getOwn = Object.getOwnPropertyDescriptor;
  var A_load = Atomics.load, A_store = Atomics.store, A_wait = Atomics.wait, A_notify = Atomics.notify;
  var U8 = Uint8Array, I32 = Int32Array;
  var TA = getProto(U8.prototype);
  var TA_set = TA.set, TA_length = getOwn(TA, 'length').get, TA_buffer = getOwn(TA, 'buffer').get;
  var min = Math.min;
  var encoder = new TextEncoder(), decoder = new TextDecoder();
  var encode = TextEncoder.prototype.encode, decode = TextDecoder.prototype.decode;
  var str_indexOf = String.prototype.indexOf, str_slice = String.prototype.slice;
  var loadScript = G.importScripts;
  var BlobC = G.Blob, URLC = G.URL, createURL = URL.createObjectURL, revokeURL = URL.revokeObjectURL;

  // Shared buffer layout; x3d-script-host.js holds the other end.
  var H_STATE = 0, H_IN = 1, H_OUT = 2;   // Int32 slots
  var STATE_READY = 1, STATE_REFUSED = 2;
  var DATA = 64, CHUNK = 65536;            // in: [DATA, DATA+CHUNK), out: the next CHUNK

  // ECMAScript built-ins a Script keeps. Everything else on the global object
  // and its prototype chain goes.
  var KEEP = Object.create(null);
  ['Object', 'Function', 'Array', 'Number', 'parseFloat', 'parseInt', 'Infinity', 'NaN', 'undefined',
   'Boolean', 'String', 'Symbol', 'Date', 'Promise', 'RegExp', 'Error', 'AggregateError', 'EvalError',
   'RangeError', 'ReferenceError', 'SyntaxError', 'TypeError', 'URIError', 'globalThis', 'JSON', 'Math',
   'Intl', 'ArrayBuffer', 'Uint8Array', 'Int8Array', 'Uint16Array', 'Int16Array', 'Uint32Array',
   'Int32Array', 'Float16Array', 'Float32Array', 'Float64Array', 'Uint8ClampedArray', 'BigUint64Array',
   'BigInt64Array', 'DataView', 'Map', 'BigInt', 'Set', 'WeakMap', 'WeakSet', 'Proxy', 'Reflect',
   'FinalizationRegistry', 'WeakRef', 'Iterator', 'decodeURI', 'decodeURIComponent', 'encodeURI',
   'encodeURIComponent', 'escape', 'unescape', 'isFinite', 'isNaN'].forEach(function (k) { KEEP[k] = true; });

  function cspInForce() {
    try { (0, G.eval)('0'); return false; } catch (e) { /* refused: good */ }
    try { G.Function('return 0'); return false; } catch (e) { /* refused: good */ }
    return true;
  }

  // Delete what can be deleted; overwrite the rest with undefined. Returns the
  // names that survive holding an object, a function or an accessor, which the
  // boot treats as a failure.
  function strip() {
    var left = [];
    for (var o = G; o && o !== Object.prototype; o = getProto(o)) {
      var keys = ownKeys(o);
      for (var i = 0; i < keys.length; ++i) {
        var k = keys[i];
        if (o === G && typeof k === 'string' && KEEP[k]) continue;
        try { delete o[k]; } catch (e) { /* non-configurable */ }
        var d = getOwn(o, k);
        if (!d) continue;
        try { defineProperty(o, k, { value: undefined, writable: false, configurable: false }); } catch (e) { /* fixed */ }
        d = getOwn(o, k);
        // A constant that survives (TEMPORARY = 0) carries no capability.
        if (d && (d.get || d.set || (d.value !== null && (typeof d.value === 'object' || typeof d.value === 'function'))))
          left.push(String(k));
      }
    }
    // V8 hands CallSite objects (with frame receivers and functions) to
    // Error.prepareStackTrace; keep it unset. The shell and the core are
    // strict code, which CallSite and Function.caller do not reveal either.
    try { defineProperty(Error, 'prepareStackTrace', { value: undefined, writable: false, configurable: false }); }
    catch (e) { left.push('Error.prepareStackTrace'); }
    try { delete Error.captureStackTrace; } catch (e) { /* harmless */ }
    return left;
  }

  function boot(sab) {
    var i32 = new I32(sab, 0, 16);
    var outBytes = new U8(sab, DATA + CHUNK, CHUNK);
    // The reason goes where replies would, for the page to report.
    var refuse = function (why) {
      var bytes = apply(encode, encoder, [why]);
      var n = min(CHUNK, apply(TA_length, bytes, []));
      apply(TA_set, outBytes, [new U8(apply(TA_buffer, bytes, []), 0, n)]);
      A_store(i32, H_OUT, n);
      A_store(i32, H_STATE, STATE_REFUSED);
      A_notify(i32, H_STATE);
    };
    if (!core) return refuse('the ECMAScript host core is missing');
    if (!cspInForce()) return refuse('eval works here: the worker is served without its Content-Security-Policy');
    var left = strip();
    if (left.length) return refuse('globals that cannot be removed: ' + left.join(', '));

    var pending = '';
    function receive() {
      for (;;) {
        var nl = apply(str_indexOf, pending, ['\n']);
        if (nl >= 0) {
          var line = apply(str_slice, pending, [0, nl]);
          pending = apply(str_slice, pending, [nl + 1]);
          return line;
        }
        var n;
        while ((n = A_load(i32, H_IN)) === -1) A_wait(i32, H_IN, -1);
        if (n < 0 || n > CHUNK) return null;
        var copy = new U8(n);
        apply(TA_set, copy, [new U8(sab, DATA, n)]);
        A_store(i32, H_IN, -1);
        A_notify(i32, H_IN);
        pending += apply(decode, decoder, [copy, { stream: true }]);
      }
    }
    function send(line) {
      var bytes = apply(encode, encoder, [line + '\n']);
      var size = apply(TA_length, bytes, []), buffer = apply(TA_buffer, bytes, []);
      for (var off = 0; off < size;) {
        while (A_load(i32, H_OUT) !== -1) A_wait(i32, H_OUT, A_load(i32, H_OUT));
        var n = min(CHUNK, size - off);
        apply(TA_set, outBytes, [new U8(buffer, off, n)]);
        A_store(i32, H_OUT, n);
        A_notify(i32, H_OUT);
        off += n;
      }
    }
    function evaluate(source, name) {
      var url = apply(createURL, URLC, [new BlobC([source + '\n//# sourceURL=' + name], { type: 'text/javascript' })]);
      try { loadScript(url); } finally { apply(revokeURL, URLC, [url]); }
    }
    var realms = 0;
    var host = core.createHost({
      send: send,
      receive: receive,
      newRealm: function () {
        if (realms++) throw new Error('one Script per worker');
        return { global: G, evaluate: evaluate };
      },
      kit: function (realm, bridge) { return core.realmKit(G, bridge, evaluate); }
    });
    A_store(i32, H_STATE, STATE_READY);
    A_notify(i32, H_STATE);
    // Never returns while the page holds the link: the event loop stays
    // blocked, so a Script's timers or promise jobs never run (as on QuickJS).
    if (host.hello({ name: 'x3d-cpp browser worker' })) host.serve();
  }

  G.onmessage = function (e) { boot(e.data); };
})();

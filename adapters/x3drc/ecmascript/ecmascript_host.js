// ECMAScript Script host on the X3DRC script-host wire.
//
// Runs Script programs written against the ISO/IEC 19777-1 ECMAScript binding
// in whatever JavaScript engine loads this file, and answers the runtime's
// ProxyScriptEngine (adapters/x3drc/include/x3drc/script_host.hpp) with
// language "ecmascript". The binding follows QuickJsBackend.cpp: author fields
// are globals, output fields remember assignments and their order, readback
// emits changed fields, SFNode values read and write node fields through nested sai.* calls,
// and the field-type, Browser and Date preludes come from the runtime in
// script.load, so every engine evaluates the same text.
//
// Two shells drive it: node_host.js (a process on stdin/stdout, each Script in
// its own vm context; for tests, not a sandbox) and the browser worker in
// examples/web/web/x3d-script-worker.js (one Script per Worker; the sandbox is
// the Worker, its CSP and the stripped global, not this file). Code in this
// file runs next to the Script's own code and is not trusted by the runtime.
(function (root) {
  'use strict';

  // The version of the Script host wire spoken here (docs/wiki/reference/script-host-wire.md).
  var PROTOCOL = '0.1';

  // ---- the per-Script binding, evaluated inside the Script's realm ----------
  //
  // `realmKit` is called with the realm's global object and a bridge to the
  // wire. Every object a Script sees is created here, inside its realm. Node
  // re-evaluates this function's source in each vm context
  // (Function.prototype.toString), the browser worker calls it directly.
  function realmKit(global, bridge, evaluate) {
    var MAX_MF = 4194304; // ScriptEngine::kMaxMFLength
    var protos = null;
    var fields = [];
    var byName = {};
    var slots = {};     // outputOnly or inputOutput name -> {v, assigned}
    var written = [];   // the fields this call assigned, by first assignment
    var seeding = false; // assignments are the host's own
    var known = {};     // inputOutput/initializeOnly name -> key of the value the field holds
    var lastOut = {};   // outputOnly name -> key of the value last emitted
    var clock = { now: 0, frameRate: 0 };
    var info = { name: '', version: '' };
    var ops = {};       // shared Browser services: name -> {args, result}
    var defaults = {};  // SF type -> its default, as a wire value
    var nodes = {};     // handle -> proxy
    var nodeMethods = null; // the functions every node has (getNodeName, ...)
    var handleOf = typeof WeakMap === 'function' ? new WeakMap() : null;
    var fround = Math.fround;

    function print(text) {
      try { bridge.rpc('sai.print', { message: String(text) }); } catch (e) { /* log full */ }
    }
    function describe(e) {
      try { return String(e); } catch (x) { return '<unprintable>'; }
    }
    function logError(where, e) { print(where + ' error: ' + describe(e) + '\n'); }

    // ---- values: wire -> script ---------------------------------------------
    var TUPLES = {
      SFVec2f: ['x', 'y'], SFVec2d: ['x', 'y'], SFVec3f: ['x', 'y', 'z'], SFVec3d: ['x', 'y', 'z'],
      SFVec4f: ['x', 'y', 'z', 'w'], SFVec4d: ['x', 'y', 'z', 'w'], SFQuaternion: ['x', 'y', 'z', 'w'],
      SFColor: ['r', 'g', 'b'], SFColorRGBA: ['r', 'g', 'b', 'a'], SFRotation: ['x', 'y', 'z', 'angle']
    };
    var SINGLE = { SFFloat: 1, MFFloat: 1, SFVec2f: 1, SFVec3f: 1, SFVec4f: 1, SFColor: 1,
                   SFColorRGBA: 1, SFRotation: 1, SFMatrix3f: 1, SFMatrix4f: 1 };
    var MATRIX = { SFMatrix3f: 3, SFMatrix4f: 4, SFMatrix3d: 3, SFMatrix4d: 4 };
    // SF types whose MF form is one flat array of numbers on the wire.
    function flatWidth(sf) {
      if (TUPLES[sf]) return TUPLES[sf].length;
      if (MATRIX[sf]) return MATRIX[sf] * MATRIX[sf];
      return 0;
    }
    function sfOf(type) { return type.charAt(0) === 'M' ? 'S' + type.substring(1) : type; }
    function isSingle(type) { return !!SINGLE[sfOf(type)]; }

    function adopt(o, type) {
      if (protos && protos[type]) Object.setPrototypeOf(o, protos[type]);
      return o;
    }
    function num(type, v) { return isSingle(type) ? fround(v) : v; }
    // A wire value as the script sees it: single-precision numbers rounded,
    // so it compares equal with what the script's copy encodes back to.
    function canon(type, v) {
      if (!isSingle(type) || v === null || v === undefined) return v;
      if (typeof v === 'number') return fround(v);
      var out = [];
      for (var i = 0; i < v.length; ++i) out.push(canon(type, v[i]));
      return out;
    }

    function nodeFor(ref) {
      if (ref === null || ref === undefined) return null;
      var h = ref.$ref;
      if (typeof h !== 'string') return null;
      if (nodes[h]) return nodes[h];
      var p = new Proxy({}, nodeTraps(h));
      nodes[h] = p;
      if (handleOf) handleOf.set(p, h);
      return p;
    }

    function decodeSF(type, v) {
      var keys = TUPLES[type];
      if (keys) {
        var o = {};
        for (var i = 0; i < keys.length; ++i) o[keys[i]] = num(type, v[i]);
        return adopt(o, type);
      }
      if (MATRIX[type]) {
        var m = [];
        for (var k = 0; k < v.length; ++k) m.push(num(type, v[k]));
        return adopt(m, type);
      }
      if (type === 'SFImage') {
        var img = { x: v[0], y: v[1], comp: v[2], array: [] };
        for (var p = 3; p < v.length; ++p) img.array.push(v[p]);
        return adopt(img, 'SFImage');
      }
      if (type === 'SFNode') return nodeFor(v);
      if (type === 'SFFloat') return fround(v);
      return v; // bool, int, double, time, string
    }

    function decode(type, v) {
      if (type === 'SFEnum' || type === 'MFEnum') return undefined;
      if (type.charAt(0) !== 'M') return decodeSF(type, v);
      var sf = sfOf(type), out = [];
      // The prototype goes on last: the engine appends faster to a plain array.
      if (!v || typeof v.length !== 'number') return adopt(out, type);
      var width = flatWidth(sf);
      if (width) {
        for (var i = 0; i + width <= v.length; i += width) out.push(decodeSF(sf, v.slice(i, i + width)));
        return adopt(out, type);
      }
      for (var j = 0; j < v.length; ++j) out.push(decodeSF(sf, v[j]));
      return adopt(out, type);
    }

    // ---- values: script -> wire (QuickJsBackend toValue, case for case) -----
    function toNum(v) {
      if (typeof v === 'symbol') throw new TypeError('cannot convert symbol to number');
      return Number(v);
    }
    function toStr(v) {
      if (typeof v === 'symbol') throw new TypeError('cannot convert symbol to string');
      return String(v);
    }
    function prop(o, k) {
      if (o === null || o === undefined) throw new TypeError("cannot read property '" + k + "' of " + o);
      return o[k];
    }
    function isObject(v) { return v !== null && (typeof v === 'object' || typeof v === 'function'); }
    function mfLength(v) {
      var n = toNum(v.length) >>> 0;
      if (n > MAX_MF) throw new RangeError('MF value has ' + n + ' elements; the limit is ' + MAX_MF);
      return n;
    }
    function encodeNode(v) {
      var h = handleOf ? handleOf.get(v) : undefined;
      return typeof h === 'string' ? { $ref: h } : null;
    }
    function encodeImage(v, budget) {
      if (!isObject(v)) return [0, 0, 0];
      function dim(x) { x = toNum(x); return x > 0 && x < 2147483647 ? Math.floor(x) : 0; }
      var w = dim(prop(v, 'x')), h = dim(prop(v, 'y')), c = Math.min(dim(prop(v, 'comp')), 4);
      var out = [w, h, c], arr = prop(v, 'array');
      if (isObject(arr)) {
        var n = toNum(arr.length) >>> 0, count = Math.min(n, w * h);
        if (count > budget.left) throw new RangeError('SFImage data has more than ' + MAX_MF + ' pixels in one value');
        budget.left -= count;
        var mask = c >= 4 ? 0xFFFFFFFF : (1 << (8 * c)) - 1;
        for (var p = 0; p < count; ++p) {
          // Bitwise operators make a pixel with a high red byte negative: wrap it.
          var packed = toNum(arr[p]) >>> 0;
          out.push(c >= 4 ? packed : packed & mask);
        }
      }
      return out;
    }
    function encodeSF(type, v, budget) {
      var keys = TUPLES[type];
      if (keys) {
        var t = [];
        for (var i = 0; i < keys.length; ++i) t.push(num(type, toNum(prop(v, keys[i]))));
        return t;
      }
      var n = MATRIX[type];
      if (n) {
        var m = [];
        for (var k = 0; k < n * n; ++k) m.push(isObject(v) ? num(type, toNum(v[k])) : 0);
        return m;
      }
      switch (type) {
        case 'SFBool': return !!v;
        case 'SFInt32': return toNum(v) | 0;
        case 'SFFloat': return fround(toNum(v));
        case 'SFDouble': case 'SFTime': return toNum(v);
        case 'SFString': return toStr(v);
        case 'SFNode': return encodeNode(v);
        case 'SFImage': return encodeImage(v, budget);
      }
      return undefined;
    }
    function encode(type, v) {
      if (type === 'SFEnum' || type === 'MFEnum') return undefined;
      var budget = { left: MAX_MF };
      if (type.charAt(0) !== 'M') return encodeSF(type, v, budget);
      var sf = sfOf(type), out = [];
      if (!isObject(v)) return out;
      var len = mfLength(v), flat = !!flatWidth(sf);
      for (var i = 0; i < len; ++i) {
        var item = v[i];
        // `length` can grow past the assigned elements (19777-1 §7.6.11 to §7.6.22).
        var e = encodeSF(sf, item === undefined ? decodeSF(sf, defaults[sf]) : item, budget);
        if (flat) for (var j = 0; j < e.length; ++j) out.push(e[j]);
        else out.push(e);
      }
      return out;
    }

    // A comparison key for wire values: like JSON, but NaN, the infinities
    // and -0 stay distinct, so a change JSON would hide still emits.
    function keyOf(v) {
      if (typeof v === 'number') {
        if (v !== v) return 'NaN';
        if (v === Infinity) return 'Inf';
        if (v === -Infinity) return '-Inf';
        if (v === 0 && 1 / v < 0) return '-0';
        return String(v);
      }
      if (typeof v === 'string') return JSON.stringify(v);
      if (typeof v === 'boolean') return v ? 'T' : 'F';
      if (v === null || v === undefined) return 'null';
      if (typeof v.$ref === 'string') return '@' + v.$ref;
      var parts = [];
      for (var i = 0; i < v.length; ++i) parts.push(keyOf(v[i]));
      return '[' + parts.join(',') + ']';
    }

    // ---- SFNode handles ------------------------------------------------------
    function rpcError(e) { return e && typeof e.kind === 'string' ? e : null; }
    function nodeTraps(h) {
      var at = '$' + h;
      function typeName() {
        try { return bridge.rpc('sai.getNode', { at: at }).type; } catch (e) { return ''; }
      }
      return {
        get: function (t, name) {
          if (typeof name !== 'string') return undefined;
          if (name === 'toString') {
            return function () { var n = typeName(); return n ? '[SFNode ' + n + ']' : '[SFNode]'; };
          }
          var r;
          try { r = bridge.rpc('sai.getField', { at: at, field: name }); } catch (e) {
            return nodeMethods ? nodeMethods[name] : undefined;
          }
          var value = decode(r.type, r.value);
          // An inputOutput field's value writes its elements back to the
          // node (ISO/IEC 19777-1 §4.3.5.3), as the Duktape backend does.
          if (r.access === 'inputOutput' && r.name === name && !r.self && r.type !== 'SFNode' && isObject(value))
            return fieldValueProxy(at, r.name, r.type, value);
          return value;
        },
        set: function (t, name, value) {
          if (typeof name !== 'string') return false;
          var fi;
          try { fi = bridge.rpc('sai.fieldInfo', { at: at, field: name }); } catch (e) {
            var err = rpcError(e);
            if (err && err.kind === 'stale_handle') throw saiError('InvalidNodeException', 'SAI_DISPOSED', 'SFNode: DISPOSED node');
            if (err && err.kind === 'not_found')
              throw saiError('InvalidFieldException', 'SAI_INVALID_FIELD', "SFNode: INVALID_FIELD '" + name + "' on " + typeName());
            throw new TypeError('SFNode: ' + (err ? err.message : describe(e)));
          }
          if (fi.access !== 'inputOnly' && fi.access !== 'inputOutput')
            throw saiError('InvalidFieldException', 'SAI_INVALID_ACCESS_TYPE',
                           "SFNode: INVALID_ACCESS_TYPE: field '" + name + "' is not writable at run time");
          var v = encode(fi.type, value);
          try { bridge.rpc('sai.setField', { at: at, field: fi.name, value: v }); } catch (e2) {
            var err2 = rpcError(e2);
            throw new TypeError('SFNode: ' + (err2 ? err2.message : describe(e2)));
          }
          return true;
        },
        has: function (t, name) { return name === 'toString'; },
        deleteProperty: function () { return false; },
        defineProperty: function () { return false; },
        ownKeys: function () { return []; },
        getOwnPropertyDescriptor: function () { return undefined; },
        setPrototypeOf: function () { return false; }
      };
    }

    // An ISO/IEC 19777-1 6.4 exception object, as the in-process engines throw.
    // The browser services define both globals, not writable.
    function saiError(type, code, message) {
      return new global[type](message, global.X3DException[code]);
    }

    // A node field's value whose element writes go back to the node: the
    // write merges into the field's current value (with this call's staged
    // writes) and is sent as a direct write; the alias sees its own update.
    function arrayIndex(key) {
      if (!/^(0|[1-9][0-9]*)$/.test(key)) return -1;
      var n = Number(key);
      return n < 4294967295 ? n : -1;
    }
    function fieldValueProxy(at, field, type, snapshot) {
      return new Proxy(snapshot, {
        set: function (target, key, value) {
          var fi;
          try { fi = bridge.rpc('sai.getField', { at: at, field: field, pending: true }); } catch (e) {
            throw saiError('InvalidNodeException', 'SAI_DISPOSED', 'SFNode: DISPOSED node');
          }
          if (fi.access !== 'inputOutput')
            throw saiError('InvalidFieldException', 'SAI_INVALID_ACCESS_TYPE', 'SFNode: INVALID_ACCESS_TYPE (the field is not writable)');
          var k = typeof key === 'string' ? key : null;
          var array = Array.isArray(target);
          var multi = type.charAt(0) === 'M';
          var index = array && k !== null ? arrayIndex(k) : -1;
          var isLength = multi && k === 'length';
          var update = decode(type, fi.value);
          var component = !array && k !== null &&
                          (typeof update[k] === 'number' || (type === 'SFImage' && k === 'array'));
          if (!component && !isLength && index < 0) { target[key] = value; return true; }
          if (multi) {
            var extent = isLength ? toNum(value) : index + 1;
            if (!(extent >= 0 && extent <= MAX_MF) || extent !== Math.floor(extent))
              throw new RangeError('SFNode: invalid MF field length');
            var end = isLength ? extent : index, sf = sfOf(type);
            for (var i = update.length; i < end; ++i) update[i] = decodeSF(sf, defaults[sf]);
          } else if (array && index >= update.length) {
            throw new RangeError('SFNode: matrix index out of range');
          }
          update[key] = value;
          try { bridge.rpc('sai.setField', { at: at, field: field, value: encode(type, update) }); } catch (e2) {
            var err = rpcError(e2);
            if (err && err.kind === 'denied')
              throw new TypeError("SFNode: directOutput=FALSE forbids writing '" + field + "'");
            throw new TypeError('SFNode: ' + (err ? err.message : describe(e2)));
          }
          if (multi) target.length = update.length;
          var keys = Object.keys(update);
          for (var j = 0; j < keys.length; ++j) target[keys[j]] = update[keys[j]];
          return true;
        }
      });
    }

    // ---- Browser -------------------------------------------------------------
    function servicesError(what, e) {
      var err = rpcError(e);
      return new TypeError(what + ': ' + (err ? err.message : describe(e)));
    }
    function nodeAt(v) {
      var ref = isObject(v) ? encodeNode(v) : null;
      return ref ? '$' + ref.$ref : undefined;
    }
    function routeOp(method, what, args) {
      var a = [];
      for (var i = 0; i < 4; ++i) a.push(args[i]);
      var fromField = toStr(a[1]), toField = toStr(a[3]);
      var from = nodeAt(a[0]), to = nodeAt(a[2]);
      if (!from || !to) throw new TypeError(what + ': INVALID_NODE');
      try {
        bridge.rpc(method, { from: { at: from, field: fromField }, to: { at: to, field: toField } });
      } catch (e) { throw servicesError(what, e); }
    }
    function createFromString(text) {
      if (arguments.length < 1) throw new TypeError('createX3DFromString: no text');
      var s = toStr(text), r;
      try { r = bridge.rpc('sai.browser', { op: 'createX3DFromString', args: [s] }); } catch (e) {
        throw servicesError('createX3DFromString', e);
      }
      var out = decode('MFNode', r.value);
      Object.defineProperty(out, 'rootNodes', { value: out, writable: true, configurable: true, enumerable: false });
      return out;
    }
    function browserCall(name) {
      var op = ops[toStr(name)];
      if (!op) throw new TypeError('Browser: no such service');
      var args = [];
      for (var i = 0; i < op.args.length; ++i) args.push(encode(op.args[i], arguments[i + 1]));
      var r;
      try { r = bridge.rpc('sai.browser', { op: String(name), args: args }); } catch (e) { throw servicesError(String(name), e); }
      return op.result ? decode(op.result, r.value) : undefined;
    }
    function installBrowser() {
      var B = {};
      Object.defineProperty(B, 'currentTime', { get: function () { return clock.now; }, configurable: true, enumerable: true });
      Object.defineProperty(B, 'currentFrameRate', { get: function () { return clock.frameRate; }, configurable: true, enumerable: true });
      B.getName = function () { return info.name; };
      B.getVersion = function () { return info.version; };
      B.print = function (s) { if (arguments.length > 0) print(toStr(s)); };
      B.addRoute = function (a, b, c, d) { routeOp('sai.addRoute', 'addRoute', [a, b, c, d]); };
      B.deleteRoute = function (a, b, c, d) { routeOp('sai.deleteRoute', 'deleteRoute', [a, b, c, d]); };
      B.createX3DFromString = createFromString;
      B.createVrmlFromString = createFromString;
      B[bridge.nativeName] = browserCall;
      global.Browser = B;
    }

    function run(where, src) {
      try { evaluate(src, '<' + where + '>'); return { ok: true }; } catch (e) {
        logError(where, e);
        return { ok: false };
      }
    }

    function output(f) { return f.access === 'outputOnly' || f.access === 'inputOutput'; }

    function installOutputs() {
      for (var i = 0; i < fields.length; ++i) (function (f) {
        if (!output(f)) return;
        var slot = { v: undefined, assigned: false };
        slots[f.name] = slot;
        if (f.access === 'outputOnly') {
          slot.v = decode(f.type, f.default);
          lastOut[f.name] = keyOf(canon(f.type, f.default));
        }
        Object.defineProperty(global, f.name, {
          get: function () { return slot.v; },
          set: function (v) {
            slot.v = v;
            if (seeding) return;
            if (written.indexOf(f) < 0) written.push(f);
            slot.assigned = true;
          },
          enumerable: true, configurable: true
        });
      })(fields[i]);
    }

    // ---- lifecycle -----------------------------------------------------------
    function readable(f) { return f.access !== 'inputOnly'; }

    // Set a field's global to the runtime's value: not a write by the script.
    function put(what, f, value) {
      seeding = true;
      try { global[f.name] = decode(f.type, value); } catch (e) { logError(what + " of '" + f.name + "'", e); }
      seeding = false;
    }

    function seed() {
      for (var i = 0; i < fields.length; ++i) {
        var f = fields[i];
        if (readable(f) && f.access !== 'outputOnly') put('seed', f, f.value);
      }
    }

    function callGlobal(name, args) {
      var fn;
      try { fn = global[name]; } catch (e) { logError(name, e); return; }
      if (typeof fn !== 'function') return;
      try { fn.apply(undefined, args); } catch (e2) { logError(name, e2); }
    }

    // QuickJsBackend::readbackAuthorGlobals: the author fields this call
    // changed, as wire values. Assigned fields come first, in the order of
    // their first assignment, then those changed only in place, as declared.
    function readback() {
      var out = [];
      var first = written;
      written = [];
      var order = first.concat(fields.filter(function (f) { return output(f) && first.indexOf(f) < 0; }));
      for (var i = 0; i < order.length; ++i) {
        var f = order[i];
        var what = "readback of '" + f.name + "'";
        try {
          var slot = slots[f.name];
          var assigned = slot.assigned;
          var g = global[f.name];
          var v = g === undefined ? undefined : encode(f.type, g);
          slot.assigned = false;
          if (v === undefined) continue;
          var key = keyOf(v);
          if (f.access === 'outputOnly') {
            if (!assigned && key === lastOut[f.name]) continue;
            lastOut[f.name] = key;
          } else {
            if (key === known[f.name]) continue;
            known[f.name] = key;
            f.value = v;
          }
          out.push({ field: f.name, value: v });
        } catch (e) { logError(what, e); }
      }
      return out;
    }

    function setClock(p) {
      if (typeof p.now === 'number') clock.now = p.now;
      if (typeof p.frameRate === 'number') clock.frameRate = p.frameRate;
    }

    return {
      load: function (p, source) {
        info.name = p.browser ? String(p.browser.name) : '';
        info.version = p.browser ? String(p.browser.version) : '';
        var e = p.ecmascript || {};
        defaults = e.defaults || {};
        var list = e.ops || [];
        for (var i = 0; i < list.length; ++i) ops[list[i].name] = { args: list[i].args, result: list[i].result };
        fields = p.fields || [];
        for (var j = 0; j < fields.length; ++j) {
          var f = fields[j];
          byName[f.name] = f;
          if (!('value' in f)) f.value = f.default;
          if (f.access !== 'outputOnly' && f.access !== 'inputOnly') known[f.name] = keyOf(canon(f.type, f.value));
        }
        setClock(p);
        installBrowser();
        global[e.clockName] = function () { return clock.now * 1000; };
        run('date shim', e.dateShim);
        delete global[e.clockName];
        // The prelude is an expression; a shell's evaluate may not return a
        // completion value (importScripts does not), so it lands in a global.
        var r = run('field types', 'this.__x3d_field_protos = ' + e.fieldTypes);
        protos = global.__x3d_field_protos;
        delete global.__x3d_field_protos;
        if (!r.ok || !protos) return false;
        if (!run('browser services', e.browserPrelude).ok) return false;
        nodeMethods = global.Browser[e.nodeMethodsName];
        delete global.Browser[e.nodeMethodsName];
        installOutputs();
        return run('eval', source).ok;
      },
      hooks: function () {
        var out = ['initialize'];
        var names = ['prepareEvents', 'eventsProcessed'];
        for (var i = 0; i < names.length; ++i) {
          var fn;
          try { fn = global[names[i]]; } catch (e) { fn = undefined; }
          if (typeof fn === 'function') out.push(names[i]);
        }
        return out;
      },
      initialize: function (p) {
        setClock(p);
        seed();
        callGlobal('initialize', []);
        return readback();
      },
      prepareEvents: function (p) {
        setClock(p);
        callGlobal('prepareEvents', [p.time]);
        return readback();
      },
      invoke: function (p) {
        setClock(p);
        var type = p.type || (byName[p.field] ? byName[p.field].type : 'SFBool');
        var value;
        try { value = decode(type, p.value); } catch (e) { value = undefined; }
        callGlobal(String(p.field), [value, p.time]);
        return readback();
      },
      eventsProcessed: function (p) {
        setClock(p);
        callGlobal('eventsProcessed', []);
        return readback();
      },
      shutdown: function (p) {
        setClock(p);
        callGlobal('shutdown', []);
        return p.time !== undefined ? readback() : [];
      },
      fieldChanged: function (p) {
        var f = byName[p.field];
        if (!f) return;
        f.value = p.value;
        known[f.name] = keyOf(canon(f.type, p.value));
        put('update', f, p.value);
      }
    };
  }

  // ---- the wire ---------------------------------------------------------------

  function RpcError(code, kind, message) {
    this.code = code;
    this.kind = kind;
    this.message = message;
  }

  /**
   * io.send(line)            write one JSON-RPC message (no newline)
   * io.receive()             the next message, or null when the runtime is gone
   * io.newRealm()            {global, evaluate(src, name)} for one Script
   * io.kit(realm, bridge)    optional: build the kit in the realm (default:
   *                          evaluate realmKit's source there)
   */
  function createHost(io) {
    var scripts = {};
    var nextId = 1;
    var calls = []; // runtime requests being served: {id, script}

    function send(obj) { io.send(JSON.stringify(obj)); }

    function bridgeFor(scriptId) {
      return {
        nativeName: '__x3dBrowserCall',
        rpc: function (method, params) {
          var call = null;
          for (var i = calls.length - 1; i >= 0; --i) if (calls[i].script === scriptId) { call = calls[i]; break; }
          params.script = scriptId;
          params.call = call ? call.id : -1;
          var id = nextId++;
          send({ jsonrpc: '2.0', id: id, method: method, params: params });
          for (;;) {
            var msg = receive();
            if (msg === null) throw new RpcError(-32000, 'gone', 'the runtime went away');
            if (typeof msg.method === 'string') { dispatch(msg); continue; }
            if (msg.id !== id) continue;
            if (msg.error) throw new RpcError(msg.error.code, msg.error.data && msg.error.data.kind || '', String(msg.error.message));
            return msg.result;
          }
        }
      };
    }

    function receive() {
      var line = io.receive();
      if (line === null) return null;
      try { return JSON.parse(line); } catch (e) { return {}; }
    }

    function reply(id, result) { send({ jsonrpc: '2.0', id: id, result: result }); }
    function fail(id, code, kind, message) {
      send({ jsonrpc: '2.0', id: id, error: { code: code, message: message, data: { kind: kind } } });
    }

    function load(id, p) {
      if (p.language !== 'ecmascript' || typeof p.source !== 'string') {
        fail(id, -32602, '', 'this host runs ECMAScript source only');
        return;
      }
      var realm = io.newRealm();
      var s = { kit: null, hooks: [] };
      var bridge = bridgeFor(p.script);
      s.kit = io.kit ? io.kit(realm, bridge)
                     : realm.evaluate('(' + realmKit.toString() + ')', '<kit>')(realm.global, bridge, realm.evaluate);
      scripts[p.script] = s;
      calls.push({ id: id, script: p.script });
      var ok;
      try { ok = s.kit.load(p, p.source); } finally { calls.pop(); }
      if (!ok) {
        delete scripts[p.script];
        if (io.dropRealm) io.dropRealm(realm);
        fail(id, -32030, 'script_error', 'the program did not load');
        return;
      }
      s.realm = realm;
      s.hooks = s.kit.hooks();
      reply(id, { hooks: s.hooks });
    }

    var METHODS = {
      'script.initialize': 'initialize', 'script.prepareEvents': 'prepareEvents', 'script.invoke': 'invoke',
      'script.eventsProcessed': 'eventsProcessed', 'script.shutdown': 'shutdown'
    };

    function dispatch(msg) {
      var p = msg.params || {};
      var id = msg.id;
      if (msg.method === 'script.fieldChanged') {
        var t = scripts[p.script];
        if (t) t.kit.fieldChanged(p);
        return;
      }
      if (msg.method === 'script.load') return load(id, p);
      var kind = METHODS[msg.method];
      var s = scripts[p.script];
      if (!kind || !s) {
        if (id !== undefined) fail(id, -32013, 'not_found', 'no such script or method');
        return;
      }
      calls.push({ id: id, script: p.script });
      var outputs;
      try { outputs = s.kit[kind](p); } finally { calls.pop(); }
      var result = { outputs: outputs };
      if (kind === 'shutdown') {
        delete scripts[p.script];
        if (io.dropRealm) io.dropRealm(s.realm);
      } else {
        var hooks = s.kit.hooks();
        if (hooks.join() !== s.hooks.join()) result.hooks = s.hooks = hooks;
      }
      if (id !== undefined) reply(id, result);
    }

    return {
      // False when the runtime speaks another version, or went away.
      hello: function (extra) {
        var id = nextId++;
        send({ jsonrpc: '2.0', id: id, method: 'session.hello',
               params: { protocol: { min: PROTOCOL, max: PROTOCOL }, want: ['script.host'],
                         scriptHost: { languages: ['ecmascript'] }, client: extra || {} } });
        for (;;) {
          var msg = receive();
          if (msg === null) return false;
          if (msg.id === id) return !msg.error && !!msg.result && msg.result.protocol === PROTOCOL;
        }
      },
      serve: function () {
        for (;;) {
          var msg = receive();
          if (msg === null) return;
          if (typeof msg.method === 'string') dispatch(msg);
        }
      }
    };
  }

  var api = { createHost: createHost, realmKit: realmKit };
  if (typeof module === 'object' && module.exports) module.exports = api;
  else root.X3DEcmaScriptHost = api;
})(typeof globalThis !== 'undefined' ? globalThis : this);

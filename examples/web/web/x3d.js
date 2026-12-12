// x3d.js — the page-script API for the x3d-cpp browser runtime.
// One X3DBrowser wraps one runtime session in the wasm module. Everything is a
// thin layer over the generated C API binding (x3d_c.js): fields, events,
// viewpoints, navigation and the render feed a renderer consumes.
import { C, STRUCTS, ABI_VERSION, bind } from './x3d_c.js';

const FIELD_TYPES = {}; // tag -> {name, width, kind, multi}
{
  const base = { BOOL: ['u8', 1], INT32: ['i32', 1], FLOAT: ['f32', 1], DOUBLE: ['f64', 1], TIME: ['f64', 1],
    STRING: ['str', 1], VEC2F: ['f32', 2], VEC3F: ['f32', 3], VEC4F: ['f32', 4], VEC2D: ['f64', 2],
    VEC3D: ['f64', 3], VEC4D: ['f64', 4], COLOR: ['f32', 3], COLORRGBA: ['f32', 4], ROTATION: ['f32', 4],
    QUATERNION: ['f64', 4], MATRIX3F: ['f32', 9], MATRIX4F: ['f32', 16], MATRIX3D: ['f64', 9],
    MATRIX4D: ['f64', 16], ENUM: ['str', 1], NODE: ['node', 1] };
  for (const [k, [kind, width]] of Object.entries(base))
    for (const multi of [false, true]) {
      const name = (multi ? 'MF' : 'SF') + k;
      const tag = C['X3D_' + name];
      if (tag !== undefined) FIELD_TYPES[tag] = { name, kind, width, multi, tag };
    }
}
const BYTES = { u8: 1, i32: 4, f32: 4, f64: 8, str: 8 };
const HEAP = { u8: 'HEAPU8', i32: 'HEAP32', f32: 'HEAPF32', f64: 'HEAPF64' };
const SHIFT = { u8: 0, i32: 2, f32: 2, f64: 3 };

export const NAV_MODES = { NONE: C.X3D_NAV_NONE, EXAMINE: C.X3D_NAV_EXAMINE, FLY: C.X3D_NAV_FLY,
  WALK: C.X3D_NAV_WALK, LOOKAT: C.X3D_NAV_LOOKAT, EXPLORE: C.X3D_NAV_EXPLORE };
const NAV_NAMES = Object.fromEntries(Object.entries(NAV_MODES).map(([k, v]) => [v, k]));
export const MODIFIERS = { SHIFT: C.X3D_MODIFIER_SHIFT, CTRL: C.X3D_MODIFIER_CTRL, ALT: C.X3D_MODIFIER_ALT };
export const NAV_KEYS = { FORWARD: C.X3D_NAV_KEY_FORWARD, BACK: C.X3D_NAV_KEY_BACK,
  LEFT: C.X3D_NAV_KEY_LEFT, RIGHT: C.X3D_NAV_KEY_RIGHT };

export class X3DError extends Error {
  constructor(status, message) { super(message || `x3d status ${status}`); this.status = status; }
}

/** Load the wasm module once; resolves to a factory for browsers. */
export async function loadRuntime(options = {}) {
  const { default: createX3D } = await import(options.moduleUrl || './x3d_viewer.js');
  const M = await createX3D(options.locateFile ? { locateFile: options.locateFile } : {});
  return new X3DRuntime(M);
}

export class X3DRuntime {
  constructor(M) {
    this.M = M;
    this.b = bind(M);
    if (M._x3d_abi_version() !== ABI_VERSION)
      throw new Error(`x3d C ABI ${M._x3d_abi_version()} does not match binding ${ABI_VERSION}`);
  }
  createBrowser() { return new X3DBrowser(this); }
}

/** Decode an x3d_value at `ptr` into JS: SF scalars as numbers/bools/strings,
 *  tuples as arrays, MF as arrays of those. */
function decodeValue(b, ptr) {
  const M = b.M, v = b.read('x3d_value', ptr), t = FIELD_TYPES[v.type];
  if (!t) return undefined;
  const elem = i => {
    if (t.kind === 'str') { const s = b.read('x3d_string', v.data + i * 8); return b.xstr(s); }
    const start = (v.data >> SHIFT[t.kind]) + i * t.width;
    const a = M[HEAP[t.kind]].subarray(start, start + t.width);
    if (t.width === 1) return t.kind === 'u8' ? a[0] !== 0 : a[0];
    return Array.from(a);
  };
  if (!t.multi) return elem(0);
  return Array.from({ length: v.count }, (_, i) => elem(i));
}

/** Encode `value` as an x3d_value of type `t` inside an allocation scope. */
function encodeValue(b, a, t, value) {
  const list = t.multi ? Array.from(value) : [value];
  const count = list.length;
  let data = 0;
  if (count) {
    if (t.kind === 'str') {
      data = a.bytes(count * 8);
      list.forEach((s, i) => {
        const str = String(s), p = a.str(str);
        b.write('x3d_string', data + i * 8, { data: p, size: b.M.lengthBytesUTF8(str) });
      });
    } else {
      data = a.bytes(count * t.width * BYTES[t.kind]);
      const heap = b.M[HEAP[t.kind]], base = data >> SHIFT[t.kind];
      list.forEach((e, i) => {
        const parts = t.width === 1 ? [e] : Array.from(e);
        if (parts.length !== t.width) throw new X3DError(C.X3D_ERR_ARGUMENT, `${t.name} needs ${t.width} components`);
        for (let k = 0; k < t.width; k++) heap[base + i * t.width + k] = typeof parts[k] === 'boolean' ? +parts[k] : parts[k];
      });
    }
  }
  return a.struct('x3d_value', { type: t.tag, count, data });
}

/** A scene node seen from page script. Field access is by X3D name. */
export class X3DNode {
  constructor(browser, handle) { this.browser = browser; this.handle = handle; this._types = new Map(); }
  get typeName() {
    const b = this.browser.b;
    return b.scoped(a => { const out = a.struct('x3d_string'); this.browser._check(b.fn.x3d_session_node_type(this.browser.session, this.handle, out)); return b.xstr(b.read('x3d_string', out)); });
  }
  /** [{name, type, access}] for every field, including author-declared ones. */
  get fields() {
    const br = this.browser, b = br.b;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_field_count(br.session, this.handle, out));
      const n = b.u32(out), d = a.struct('x3d_field_desc'), list = [];
      for (let i = 0; i < n; i++) {
        br._check(b.fn.x3d_session_field_desc(br.session, this.handle, i, d));
        list.push(describe(b, d));
      }
      return list;
    });
  }
  field(name) {
    let f = this._types.get(name);
    if (!f) {
      const br = this.browser, b = br.b;
      f = b.scoped(a => { const d = a.struct('x3d_field_desc'); br._check(b.fn.x3d_session_find_field(br.session, this.handle, a.str(name), d)); return describe(b, d); });
      this._types.set(name, f);
    }
    return f;
  }
  /** Current value of a readable field. */
  get(name) {
    const br = this.browser, b = br.b;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_get_field(br.session, this.handle, a.str(name), out));
      const fv = b.u32(out), view = a.struct('x3d_value');
      try { br._check(b.fn.x3d_field_value_view(fv, view)); return decodeValue(b, view); }
      finally { b.fn.x3d_field_value_free(fv); }
    });
  }
  /** Queue a write to an inputOutput field for the next tick. */
  set(name, value) { this._input(name, value, false); return this; }
  /** Queue an event to an inputOnly or inputOutput field for the next tick. */
  post(name, value) { this._input(name, value, true); return this; }
  _input(name, value, event) {
    const br = this.browser, b = br.b, f = this.field(name), t = FIELD_TYPES[f.typeTag];
    if (!t || t.kind === 'node' || t.name.endsWith('ENUM'))
      throw new X3DError(C.X3D_ERR_UNSUPPORTED, `${this.typeName}.${name} (${f.type}) cannot be written from script`);
    b.scoped(a => {
      const v = encodeValue(b, a, t, value);
      br._check((event ? b.fn.x3d_session_post_event : b.fn.x3d_session_set_field)(br.session, this.handle, a.str(name), v));
    });
  }
  /** Call `callback(value, name, node)` each time the field is written during a
   *  tick. Returns a function that removes the listener. */
  on(name, callback) { return this.browser._listen(this, name, callback); }
}

function describe(b, d) {
  const o = b.read('x3d_field_desc', d), t = FIELD_TYPES[o.type];
  const access = { [C.X3D_ACCESS_INITIALIZE_ONLY]: 'initializeOnly', [C.X3D_ACCESS_INPUT_ONLY]: 'inputOnly',
    [C.X3D_ACCESS_OUTPUT_ONLY]: 'outputOnly', [C.X3D_ACCESS_INPUT_OUTPUT]: 'inputOutput' }[o.access];
  return { name: b.str(o.name), type: t ? t.name : 'unsupported', typeTag: o.type, access };
}

/** One world: load, tick, script access, viewpoints, navigation and the render feed. */
export class X3DBrowser extends EventTarget {
  constructor(runtime) {
    super();
    this.runtime = runtime; this.M = runtime.M; this.b = runtime.b;
    this.session = 0; this.baseURL = ''; this.time = 0;
    // An X3DScriptHosts (x3d-script-host.js): Scripts run in Workers on the page engine.
    this.scriptHost = null;
    this._listeners = new Map(); this._nodes = new Map();
    this._anchorFn = this.M.addFunction((user, act) => this._onAnchor(act), 'vii');
    this._browserFn = this.M.addFunction((user, req) => this._onBrowserRequest(req), 'vii');
    this._listenFn = this.M.addFunction((user, node, field, value) => this._onField(user, value), 'viiii');
    this._nextListener = 1;
    // Inline, EXTERNPROTO and Script bytes, fetched on first request and kept.
    this._resources = new Map();
    this._resourceFn = this.M.addFunction((user, url, kind, data, size) => this._onResource(url, kind, data, size), 'iiiiii');
    // Text fonts: set `glyphs` before loading to a function of {family, style, codepoint, language}
    // that returns x3d_glyph_metrics fields, 'pending', or null when the font lacks the glyph.
    this.glyphs = null;
    this._glyphFn = this.M.addFunction((user, req, out) => this._onGlyph(req, out), 'iiii');
  }
  _onGlyph(reqPtr, out) {
    const b = this.b, r = b.read('x3d_glyph_request', reqPtr);
    const m = this.glyphs({ family: b.str(r.family), style: b.str(r.style), codepoint: r.codepoint, language: b.str(r.language) });
    if (m === 'pending') return C.X3D_GLYPH_PENDING;
    if (!m) return C.X3D_GLYPH_FAILED;
    b.write('x3d_glyph_metrics', out, m);
    return C.X3D_GLYPH_READY;
  }
  /** The script engine in this build ("quickjs"), "page" when `scriptHost`
   *  is set, or null. */
  get scriptEngine() {
    if (this.scriptHost) return 'page';
    const p = this.M._x3d_script_engine(); return p ? this.M.UTF8ToString(p) : null;
  }

  /** What the world's Scripts printed (Browser.print) or raised since the previous call,
   *  one "NAME: line" per line, NAME being the Script's DEF; '' when nothing. */
  scriptLog() {
    if (!this.session) return '';
    const b = this.b;
    return b.scoped(a => {
      const buf = a.struct('x3d_buffer');
      this._check(b.fn.x3d_session_script_log(this.session, buf));
      const r = b.read('x3d_buffer', buf);
      try { return r.size ? new TextDecoder().decode(this.M.HEAPU8.subarray(r.data, r.data + r.size)) : ''; }
      finally { b.fn.x3d_buffer_free(buf); }
    });
  }

  _onResource(urlPtr, kind, dataOut, sizeOut) {
    const url = this.M.UTF8ToString(urlPtr);
    let r = this._resources.get(url);
    if (!r) {
      r = { state: 'pending', ptr: 0, size: 0, kind };
      r.done = fetch(url).then(res => {
        if (!res.ok) throw new Error(`HTTP ${res.status}`);
        return res.arrayBuffer();
      }).then(buf => {
        if (this._resources.get(url) !== r) return; // a newer load replaced the cache
        const bytes = new Uint8Array(buf);
        r.ptr = this.M._malloc(Math.max(1, bytes.length)); r.size = bytes.length;
        this.M.HEAPU8.set(bytes, r.ptr);
        r.state = 'ready';
      }, err => { r.state = 'failed'; r.error = String(err.message || err); })
        .then(() => this.dispatchEvent(new CustomEvent('resource', { detail: { url, kind: r.kind, state: r.state, error: r.error } })));
      this._resources.set(url, r);
    }
    if (r.state === 'pending') return C.X3D_RESOURCE_PENDING;
    if (r.state === 'failed') return C.X3D_RESOURCE_FAILED;
    this.M.HEAPU32[dataOut >> 2] = r.ptr; this.M.HEAPU32[sizeOut >> 2] = r.size;
    return C.X3D_RESOURCE_READY;
  }
  /** Resolves once every fetch started so far has settled. */
  async resourcesSettled() {
    for (;;) {
      const open = [...this._resources.values()].filter(r => r.state === 'pending');
      if (!open.length) return;
      await Promise.all(open.map(r => r.done));
    }
  }
  /** [{url, kind, state}] for every resource the runtime asked for. */
  resources() {
    const kinds = Object.fromEntries(Object.entries(C).filter(([k]) => k.startsWith('X3D_RESOURCE_') && !/READY|PENDING|FAILED/.test(k)).map(([k, v]) => [v, k.slice(13).toLowerCase()]));
    return [...this._resources].map(([url, r]) => ({ url, kind: kinds[r.kind], state: r.state }));
  }
  _freeResources() {
    for (const r of this._resources.values()) if (r.ptr) this.M._free(r.ptr);
    this._resources.clear();
  }
  _check(status) {
    if (status !== C.X3D_OK) throw new X3DError(status, this.b.str(this.M._x3d_last_error()));
  }

  /** Fetch and load a world. Resolves when the session is running. */
  async loadURL(url, init) {
    const res = await fetch(url, init);
    if (!res.ok) throw new Error(`${url}: HTTP ${res.status}`);
    const absolute = new URL(url, document.baseURI).href;
    return this.loadString(await res.text(), absolute.slice(0, absolute.lastIndexOf('/') + 1), absolute);
  }

  /** Load a world from text (XML, ClassicVRML or JSON encoding). Inline,
   *  EXTERNPROTO and Script urls are fetched relative to `baseURL`; resolves
   *  once the document's EXTERNPROTO declarations have arrived. Inlines load
   *  on the tick their bytes arrive. `worldURL` is what Scripts see as
   *  Browser.getWorldURL(). */
  async loadString(text, baseURL = '', worldURL = '') {
    const b = this.b;
    this.unload();
    this._freeResources();
    for (let attempt = 0; ; attempt++) {
      const pending = b.scoped(a => {
        const bytes = this.M.lengthBytesUTF8(text), src = a.bytes(bytes + 1);
        this.M.stringToUTF8(text, src, bytes + 1);
        const docOut = a.out(), sessOut = a.out();
        const st = b.fn.x3d_doc_load_memory_with_resources(src, bytes, C.X3D_ENCODING_AUTO, a.str(baseURL),
          this._resourceFn, 0, docOut);
        if (st === C.X3D_PENDING) return true;
        this._check(st);
        this._startSession(a, docOut, worldURL);
        return false;
      });
      if (!pending) break;
      if (attempt > 32) throw new X3DError(C.X3D_PENDING, 'EXTERNPROTO declarations never arrived');
      await this.resourcesSettled();
    }
    this._loaded(baseURL, worldURL);
    return this;
  }

  /** Run a session on a document handle (an x3d_doc*, consumed even on failure), such as
   *  X3DTileset content. Inline urls in it are fetched relative to `baseURL`. */
  loadDocument(doc, baseURL = '') {
    this.unload();
    this._freeResources();
    this.b.scoped(a => {
      const docOut = a.out();
      this.M.HEAPU32[docOut >> 2] = doc;
      this._startSession(a, docOut, '');
    });
    this._loaded(baseURL, '');
    return this;
  }

  /** Unload and release the callbacks this browser registered with the module. */
  dispose() {
    this.unload();
    this._freeResources();
    for (const f of [this._anchorFn, this._browserFn, this._listenFn, this._resourceFn, this._glyphFn]) this.M.removeFunction(f);
  }

  // Make the session from the document `docOut` holds (consumed, even on failure).
  _startSession(a, docOut, worldURL) {
    const b = this.b, sessOut = a.out();
    const opts = a.struct('x3d_session_options', { struct_size: STRUCTS.x3d_session_options.size,
      interactive: this.interactive === false ? 0 : 1, anchor_handler: this._anchorFn, anchor_user: 0,
      resource_handler: this._resourceFn, resource_user: 0, scripts: this.scriptEngine ? 1 : 0,
      script_host: this.scriptHost ? this.scriptHost.ptr : 0,
      browser_handler: this._browserFn, browser_user: 0, world_url: a.str(worldURL),
      glyph_handler: this.glyphs ? this._glyphFn : 0, glyph_user: 0 });
    this._check(b.fn.x3d_session_create_with_options(docOut, opts, sessOut));
    this.session = b.u32(sessOut);
  }
  _loaded(baseURL, worldURL) {
    this.baseURL = baseURL; this.worldURL = worldURL; this.time = 0;
    this._viewpoints = null;
    this.dispatchEvent(new CustomEvent('load', { detail: { baseURL, worldURL } }));
  }

  unload() {
    if (!this.session) return;
    for (const l of this._listeners.values()) this.b.fn.x3d_session_remove_field_listener(this.session, l.id);
    this._listeners.clear(); this._nodes.clear();
    this.b.fn.x3d_session_destroy(this.session);
    this.session = 0;
    this.dispatchEvent(new Event('unload'));
  }

  /** Advance the world to `seconds` (monotonic). */
  tick(seconds) { if (this.session) { this.time = seconds; this._check(this.b.fn.x3d_session_tick(this.session, seconds)); } }

  /** The node with this DEF name, or null. */
  node(def) {
    if (this._nodes.has(def)) return this._nodes.get(def);
    const b = this.b;
    const h = b.scoped(a => {
      const out = a.out(), st = b.fn.x3d_session_find_def(this.session, a.str(def), out);
      if (st === C.X3D_ERR_NOT_FOUND) return 0;
      this._check(st); return b.u32(out);
    });
    const n = h ? new X3DNode(this, h) : null;
    this._nodes.set(def, n);
    return n;
  }
  _nodeFor(handle) { return new X3DNode(this, handle); }

  _listen(node, name, callback) {
    const b = this.b, user = this._nextListener++;
    const id = b.scoped(a => {
      const out = a.out();
      this._check(b.fn.x3d_session_add_field_listener(this.session, node.handle, a.str(name), this._listenFn, user, out));
      return BigInt(this.M.HEAPU32[out >> 2]) | BigInt(this.M.HEAPU32[(out >> 2) + 1]) << 32n;
    });
    this._listeners.set(user, { node, name, callback, id });
    return () => { const l = this._listeners.get(user); if (!l) return; this._listeners.delete(user); this.b.fn.x3d_session_remove_field_listener(this.session, l.id); };
  }
  _onField(user, valuePtr) {
    const l = this._listeners.get(user);
    if (l) l.callback(decodeValue(this.b, valuePtr), l.name, l.node);
  }
  _onAnchor(ptr) {
    const b = this.b, a = b.read('x3d_anchor_activation', ptr);
    const urls = Array.from({ length: a.url_count }, (_, i) => b.xstr(b.read('x3d_string', a.urls + i * 8)));
    const parameters = Array.from({ length: a.parameter_count }, (_, i) => b.xstr(b.read('x3d_string', a.parameters + i * 8)));
    const detail = { urls, parameters, baseURL: b.str(a.base_url), description: b.str(a.description) };
    // Dispatch after the tick: the session is busy while this callback runs.
    queueMicrotask(() => this.dispatchEvent(new CustomEvent('anchor', { detail, cancelable: true })));
  }

  // A Script's Browser.loadURL or replaceWorld. replaceWorld's copy is taken
  // now (its view lives only during the callback) and swapped in after the
  // tick; loadURL becomes a cancelable 'loadurl' event, followed like an Anchor.
  _onBrowserRequest(ptr) {
    const b = this.b, r = b.read('x3d_browser_request', ptr);
    if (r.kind === C.X3D_BROWSER_REPLACE_WORLD) {
      // Never throw back into the runtime: report a failed copy as an event.
      const doc = b.scoped(a => {
        const out = a.out(), st = b.fn.x3d_world_document(r.world, out);
        if (st === C.X3D_OK) return b.u32(out);
        const error = new X3DError(st, b.str(this.M._x3d_last_error()));
        queueMicrotask(() => this.dispatchEvent(new CustomEvent('error', { detail: { error } })));
        return 0;
      });
      if (!doc) return;
      const baseURL = b.str(r.base_url) || this.baseURL;
      queueMicrotask(() => this._replaceWorld(doc, baseURL));
      return;
    }
    const urls = Array.from({ length: r.url_count }, (_, i) => b.xstr(b.read('x3d_string', r.urls + i * 8)));
    const parameters = Array.from({ length: r.parameter_count }, (_, i) => b.xstr(b.read('x3d_string', r.parameters + i * 8)));
    const detail = { urls, parameters, baseURL: b.str(r.base_url) };
    queueMicrotask(() => this.dispatchEvent(new CustomEvent('loadurl', { detail, cancelable: true })));
  }
  _replaceWorld(doc, baseURL) {
    const worldURL = this.worldURL;
    this.unload();
    this.b.scoped(a => {
      const docOut = a.out();
      this.M.HEAPU32[docOut >> 2] = doc;
      this._startSession(a, docOut, worldURL);
    });
    this._loaded(baseURL, worldURL);
  }

  // ---- viewpoints ----
  /** [{index, description, type, bound, node}] in document order. */
  viewpoints() {
    const b = this.b;
    if (!this.session) return [];
    return b.scoped(a => {
      const out = a.out();
      this._check(b.fn.x3d_session_viewpoint_count(this.session, out));
      const n = b.u32(out), d = a.struct('x3d_viewpoint_data'), list = [];
      for (let i = 0; i < n; i++) {
        this._check(b.fn.x3d_session_viewpoint(this.session, i, d));
        const v = b.read('x3d_viewpoint_data', d);
        list.push({ index: i, description: b.str(v.description), type: b.xstr(v.type), bound: !!v.bound, node: this._nodeFor(v.node) });
      }
      return list;
    });
  }
  bindViewpoint(index) { this._check(this.b.fn.x3d_session_bind_viewpoint(this.session, index)); }

  // ---- navigation (all of it runs in the runtime) ----
  /** {mode, offered: [names], speed, avatarSize, visibilityLimit, nearDistance, farDistance, boundViewpoint} */
  navigation() {
    const b = this.b;
    return b.scoped(a => {
      const d = a.struct('x3d_navigation_data');
      this._check(b.fn.x3d_session_navigation(this.session, d));
      const n = b.read('x3d_navigation_data', d);
      return { mode: NAV_NAMES[n.mode], offered: Object.keys(NAV_MODES).filter(k => n.offered_modes & (1 << NAV_MODES[k])),
        speed: n.speed, avatarSize: n.avatar_size, visibilityLimit: n.visibility_limit,
        nearDistance: n.near_distance, farDistance: n.far_distance, boundViewpoint: n.bound_viewpoint };
    });
  }
  /** Force a mode by name, or null to follow NavigationInfo.type. */
  setNavigationMode(name) { this._check(this.b.fn.x3d_session_set_nav_mode(this.session, name ? NAV_MODES[name] : C.X3D_NAV_SCENE)); }
  zoom(amount) { this._check(this.b.fn.x3d_session_nav_zoom(this.session, amount)); }
  pan(dx, dy) { this._check(this.b.fn.x3d_session_nav_pan(this.session, dx, dy)); }
  move(forward, right, up) { this._check(this.b.fn.x3d_session_nav_move(this.session, forward, right, up)); }
  viewAll() { this._check(this.b.fn.x3d_session_nav_view_all(this.session)); }
  resetView() { this._check(this.b.fn.x3d_session_nav_reset(this.session)); }
  /** The user's offset from the bound viewpoint (16 floats, column-major) as of the last tick. */
  viewOffset() {
    return this.b.scoped(a => {
      const out = a.bytes(64);
      this._check(this.b.fn.x3d_session_view_offset(this.session, out));
      return Array.from(this.M.HEAPF32.subarray(out >> 2, (out >> 2) + 16));
    });
  }
  /** Replace the offset on the next tick: keeps the view across a reload of the same world. */
  setViewOffset(m) {
    this.b.scoped(a => {
      const p = a.bytes(64);
      this.M.HEAPF32.set(m, p >> 2);
      this._check(this.b.fn.x3d_session_set_view_offset(this.session, p));
    });
  }
  navKey(key, down) { this._check(this.b.fn.x3d_session_set_nav_key(this.session, key, down ? 1 : 0)); }
  keyCharacter(ch, down) { this.b.scoped(a => this._check(this.b.fn.x3d_session_key_character(this.session, a.str(ch), down ? 1 : 0))); }
  actionKey(code, down) { this._check(this.b.fn.x3d_session_action_key(this.session, code, down ? 1 : 0)); }
  modifierKey(which, down) { this._check(this.b.fn.x3d_session_modifier_key(this.session, which, down ? 1 : 0)); }

  /** Pointer for the next tick: {x, y} normalized (y up), world ray, button, modifiers. */
  setPointer(p) {
    this.b.scoped(a => this._check(this.b.fn.x3d_session_set_pointer(this.session, a.struct('x3d_pointer', {
      screen_x: p.x, screen_y: p.y, ray_origin: p.origin, ray_direction: p.direction,
      present: p.present === false ? 0 : 1, button: p.button ? 1 : 0, modifiers: p.modifiers || 0 }))));
  }
  /** What a press would hit: {hit, point, sensor, anchor, description}. */
  pointerTarget() {
    const b = this.b;
    return b.scoped(a => {
      const d = a.struct('x3d_pointer_target');
      this._check(b.fn.x3d_session_pointer_target(this.session, d));
      const t = b.read('x3d_pointer_target', d);
      return { hit: !!t.hit, point: t.point, sensor: !!t.sensor, anchor: !!t.anchor, description: b.str(t.description) };
    });
  }

  // ---- render feed (for renderers) ----
  /** The changes since the last call (a full snapshot when `full`). Lists are copied. */
  delta(full = false) {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out();
      this._check((full ? b.fn.x3d_session_snapshot : b.fn.x3d_session_delta)(this.session, out));
      const dp = b.u32(out), view = a.struct('x3d_render_changes');
      try {
        this._check(b.fn.x3d_delta_view(dp, view));
        const r = b.read('x3d_render_changes', view);
        const ids = l => l.count ? Array.from(this.M.HEAPU32.subarray(l.data >> 2, (l.data >> 2) + l.count)) : [];
        return { added: ids(r.added), removed: ids(r.removed), transform: ids(r.updated_transform),
          geometry: ids(r.updated_geometry), skin: ids(r.updated_skin_pose), material: ids(r.updated_material),
          camera: !!r.camera_changed, background: !!r.background_changed, fog: !!r.fog_changed, lights: !!r.lights_changed };
      } finally { b.fn.x3d_delta_free(dp); }
    });
  }
  /** Column-major world matrix of a placement into `target` (Float32Array(16)). */
  itemTransform(id, target = new Float32Array(16)) {
    if (!this._mat) this._mat = this.M._malloc(64);
    this._check(this.b.fn.x3d_session_item_transform(this.session, id, this._mat));
    target.set(this.M.HEAPF32.subarray(this._mat >> 2, (this._mat >> 2) + 16));
    return target;
  }
  /** Identity of a placement's shared mesh: equal keys carry equal data. */
  itemMeshKey(id) {
    const b = this.b;
    return b.scoped(a => {
      const src = a.out(), ver = a.out();
      this._check(b.fn.x3d_session_item_mesh_key(this.session, id, src, ver));
      return `${this.M.HEAPU32[(src >> 2) + 1]}:${this.M.HEAPU32[src >> 2]}:${this.M.HEAPU32[ver >> 2]}`;
    });
  }
  /** Mesh of a placement as copied typed arrays (deformed for skinned meshes). */
  itemMesh(id, deformed = false) {
    const b = this.b, M = this.M;
    return b.scoped(a => {
      const out = a.out();
      this._check((deformed ? b.fn.x3d_session_item_deformed_mesh : b.fn.x3d_session_item_mesh)(this.session, id, out));
      const mp = b.u32(out), view = a.struct('x3d_mesh_data');
      try {
        this._check(b.fn.x3d_mesh_view(mp, view));
        const m = b.read('x3d_mesh_data', view), n = m.vertex_count;
        const f32 = (p, k) => p ? M.HEAPF32.slice(p >> 2, (p >> 2) + n * k) : null;
        return { positions: f32(m.positions, 3), normals: f32(m.normals, 3), texcoords: f32(m.texcoords, 2),
          colors: f32(m.colors, 4), tangents: f32(m.tangents, 4),
          indices: m.index_count ? M.HEAPU32.slice(m.indices >> 2, (m.indices >> 2) + m.index_count) : null,
          topology: m.topology, ccw: !!m.ccw, solid: !!m.solid, glyph: !!m.glyph_mesh, colorAlpha: !!m.color_alpha };
      } finally { b.fn.x3d_mesh_free(mp); }
    });
  }
  /** Material and textures of a placement: plain objects. */
  itemMaterial(id) {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out();
      this._check(b.fn.x3d_session_item_material(this.session, id, out));
      const mp = b.u32(out);
      try { return readMaterial(this, a, mp); } finally { b.fn.x3d_material_free(mp); }
    });
  }
  camera() {
    const b = this.b;
    return b.scoped(a => { const d = a.struct('x3d_camera_data'); this._check(b.fn.x3d_session_camera(this.session, d)); return b.read('x3d_camera_data', d); });
  }
  /** The drawing surface in pixels (§36 PIXEL units, ScreenGroup, ScreenFontStyle); applies on the next tick. */
  setSurface(width, height, pixelsPerPoint = 0) {
    this._check(this.b.fn.x3d_session_set_surface(this.session, Math.max(1, width | 0), Math.max(1, height | 0), pixelsPerPoint));
  }
  /** §35 layers back to front: ordinal, viewport fractions, headlight and bound camera. */
  layers() {
    const b = this.b;
    return b.scoped(a => {
      const n = a.out(); this._check(b.fn.x3d_session_layer_count(this.session, n));
      const d = a.struct('x3d_layer_data'), list = [];
      for (let i = 0; i < b.u32(n); i++) { this._check(b.fn.x3d_session_layer(this.session, i, d)); list.push(b.read('x3d_layer_data', d)); }
      return list;
    });
  }
  lights() {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out(); this._check(b.fn.x3d_session_lights(this.session, out));
      const lp = b.u32(out);
      try {
        const cnt = a.out(); this._check(b.fn.x3d_lights_count(lp, cnt));
        const d = a.struct('x3d_light_data'), list = [];
        for (let i = 0; i < b.u32(cnt); i++) { this._check(b.fn.x3d_lights_get(lp, i, d)); list.push(b.read('x3d_light_data', d)); }
        return list;
      } finally { b.fn.x3d_lights_free(lp); }
    });
  }
  /** The bound Background, Fog and headlight; of layer `layer` (x3d_session_layer order) when given. */
  environment(layer) {
    const b = this.b, M = this.M;
    return b.scoped(a => {
      const out = a.out();
      this._check(layer === undefined ? b.fn.x3d_session_environment(this.session, out)
        : b.fn.x3d_session_layer_environment(this.session, layer, out));
      const ep = b.u32(out);
      try {
        const d = a.struct('x3d_environment_data'); this._check(b.fn.x3d_environment_view(ep, d));
        const e = b.read('x3d_environment_data', d);
        const f32 = (p, n) => p && n ? Array.from(M.HEAPF32.subarray(p >> 2, (p >> 2) + n)) : [];
        const faces = [];
        const fd = a.struct('x3d_texture_data');
        for (let i = 0; i < 6; i++) faces.push(b.fn.x3d_environment_face(ep, i, fd) === C.X3D_OK ? readTexture(this, a, fd) : null);
        return { hasBackground: !!e.has_background, skyColor: f32(e.sky_color, e.sky_color_count * 3),
          skyAngle: f32(e.sky_angle, e.sky_angle_count), groundColor: f32(e.ground_color, e.ground_color_count * 3),
          groundAngle: f32(e.ground_angle, e.ground_angle_count), transparency: e.background_transparency,
          orientation: e.background_orientation, fogColor: e.fog_color, fogType: e.fog_type,
          fogVisibilityRange: e.fog_visibility_range, headlight: !!e.headlight, faces };
      } finally { b.fn.x3d_environment_free(ep); }
    });
  }
}

function readTexture(br, a, ptr) {
  const b = br.b, t = b.read('x3d_texture_data', ptr);
  const urls = Array.from({ length: t.url_count }, (_, i) => b.xstr(b.read('x3d_string', t.urls + i * 8)));
  const n = t.width * t.height * Math.max(1, t.depth) * 4;
  return { slot: t.slot, source: t.source, urls, baseURL: b.str(t.base_url), texcoordSet: t.texcoord_set,
    repeatS: !!t.repeat_s, repeatT: !!t.repeat_t, width: t.width, height: t.height, depth: t.depth,
    rgba: t.rgba && n ? br.M.HEAPU8.slice(t.rgba, t.rgba + n) : null, components: t.components, stageCount: t.stage_count };
}

function readMaterial(br, a, mp) {
  const b = br.b, d = a.struct('x3d_material_data');
  br._check(b.fn.x3d_material_view(mp, d));
  const m = b.read('x3d_material_data', d), textures = [];
  const td = a.struct('x3d_texture_data');
  for (let i = 0; i < m.texture_count; i++) { br._check(b.fn.x3d_material_texture(mp, i, td)); textures.push(readTexture(br, a, td)); }
  return { model: m.model, diffuse: m.diffuse, specular: m.specular, ambientIntensity: m.ambient_intensity,
    shininess: m.shininess, baseColor: m.base_color, metallic: m.metallic, roughness: m.roughness,
    occlusionStrength: m.occlusion_strength, normalScale: m.normal_scale,
    emissive: m.emissive, transparency: m.transparency, alphaMode: m.alpha_mode, alphaCutoff: m.alpha_cutoff,
    doubleSided: !!m.double_sided, lineApplied: !!m.line_applied, lineType: m.line_type, linewidthScale: m.linewidth_scale, textures };
}

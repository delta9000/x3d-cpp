// x3d-edit.js — edit a world's document from page script: the x3d_doc_* edit
// calls of the C ABI (nodes, fields as text, DEF names, ROUTEs) and writing
// the result back as text. A document is separate from the running session:
// edit it, write it, and load or save the text to see the change.
import { C, STRUCTS } from './x3d_c.js';
import { X3DError } from './x3d.js';

const ACCESS = { [C.X3D_ACCESS_INITIALIZE_ONLY]: 'initializeOnly', [C.X3D_ACCESS_INPUT_ONLY]: 'inputOnly',
  [C.X3D_ACCESS_OUTPUT_ONLY]: 'outputOnly', [C.X3D_ACCESS_INPUT_OUTPUT]: 'inputOutput' };
const X3D_TYPES = ['Bool', 'Color', 'ColorRGBA', 'Double', 'Float', 'Image', 'Int32', 'Matrix3d', 'Matrix3f',
  'Matrix4d', 'Matrix4f', 'Node', 'Rotation', 'String', 'Time', 'Vec2d', 'Vec2f', 'Vec3d', 'Vec3f', 'Vec4d', 'Vec4f']
  .flatMap(t => ['SF' + t, 'MF' + t]);
const TYPE_NAMES = Object.fromEntries(X3D_TYPES.filter(t => C['X3D_' + t.toUpperCase()] !== undefined)
  .map(t => [C['X3D_' + t.toUpperCase()], t]));
if (C.X3D_SFENUM !== undefined) TYPE_NAMES[C.X3D_SFENUM] = 'SFString'; // an enumerated token
if (C.X3D_MFENUM !== undefined) TYPE_NAMES[C.X3D_MFENUM] = 'MFString';
const APPEND = 0xffffffff; // SIZE_MAX on wasm32
const ENCODINGS = { xml: C.X3D_ENCODING_XML, classic: C.X3D_ENCODING_CLASSIC, json: C.X3D_ENCODING_JSON };

/** The encoding a scene file name implies: 'xml', 'classic' or 'json', or null. */
export function encodingOf(name) {
  const ext = String(name).toLowerCase().replace(/^.*(\.[^.\/]*)$/, '$1');
  return { '.x3d': 'xml', '.x3dv': 'classic', '.json': 'json' }[ext] || null;
}

/** One editable document. Nodes are numbers (borrowed x3d_doc_node handles,
 *  valid until `free`); 0 as a parent names the scene's root nodes. */
export class X3DEditDocument {
  /** Parse `text` the way `browser.loadString` does, fetching EXTERNPROTO
   *  declarations relative to `baseURL` through the browser's resource cache. */
  static async load(browser, text, baseURL = browser.baseURL) {
    const b = browser.b, M = browser.M;
    for (let attempt = 0; ; attempt++) {
      const doc = b.scoped(a => {
        const bytes = M.lengthBytesUTF8(text), src = a.bytes(bytes + 1);
        M.stringToUTF8(text, src, bytes + 1);
        const out = a.out();
        const st = b.fn.x3d_doc_load_memory_with_resources(src, bytes, C.X3D_ENCODING_AUTO, a.str(baseURL),
          browser._resourceFn, 0, out);
        if (st === C.X3D_PENDING) return 0;
        browser._check(st);
        return b.u32(out);
      });
      if (doc) return new X3DEditDocument(browser, doc);
      if (attempt > 32) throw new X3DError(C.X3D_PENDING, 'EXTERNPROTO declarations never arrived');
      await browser.resourcesSettled();
    }
  }

  constructor(browser, doc) { this.b = browser.b; this.M = browser.M; this.doc = doc; }
  free() { if (this.doc) this.b.fn.x3d_doc_free(this.doc); this.doc = 0; }

  _check(status) {
    if (status !== C.X3D_OK) throw new X3DError(status, this.b.str(this.M._x3d_last_error()));
  }
  _call(name, ...args) { this._check(this.b.fn[name](this.doc, ...args)); }
  _node(f) { return this.b.scoped(a => { const out = a.out(); f(a, out); return this.b.u32(out); }); }
  _buffer(f) {
    return this.b.scoped(a => {
      const buf = a.struct('x3d_buffer');
      f(a, buf);
      const r = this.b.read('x3d_buffer', buf);
      try { return new TextDecoder().decode(this.M.HEAPU8.subarray(r.data, r.data + r.size)); }
      finally { this.b.fn.x3d_buffer_free(buf); }
    });
  }

  /** The document as text: 'xml', 'classic' or 'json'. */
  write(encoding = 'xml') {
    if (!(encoding in ENCODINGS)) throw new X3DError(C.X3D_ERR_ARGUMENT, `unknown encoding ${encoding}`);
    return this._buffer((a, buf) => this._check(this.b.fn.x3d_doc_write(this.doc, ENCODINGS[encoding], buf)));
  }

  /** A detached node of a built-in type or a declared PROTO; insert it to place it. */
  create(type) { return this._node((a, out) => this._call('x3d_doc_create_node', a.str(type), out)); }
  /** The node with this DEF name, or 0. */
  find(def) {
    return this._node((a, out) => {
      const st = this.b.fn.x3d_doc_find_def(this.doc, a.str(def), out);
      if (st !== C.X3D_ERR_NOT_FOUND) this._check(st);
    });
  }
  /** {type, def, protoInstance, inScene} */
  info(node) {
    const b = this.b;
    return b.scoped(a => {
      const out = a.struct('x3d_doc_node_info');
      this._call('x3d_doc_node_describe', node, out);
      const o = b.read('x3d_doc_node_info', out);
      return { type: b.xstr(o.type), def: b.xstr(o.def), protoInstance: !!o.proto_instance, inScene: !!o.in_scene };
    });
  }
  /** Bind a DEF name; '' removes it. */
  setDEF(node, name) { this.b.scoped(a => this._call('x3d_doc_set_def', node, a.str(name))); }

  /** [{name, type, access, nodes}] in the node's field order; `nodes` marks
   *  SFNode/MFNode slots. */
  fields(node) {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out();
      this._call('x3d_doc_field_count', node, out);
      const n = b.u32(out), d = a.struct('x3d_field_desc'), list = [];
      for (let i = 0; i < n; i++) {
        this._call('x3d_doc_field_desc', node, i, d);
        const o = b.read('x3d_field_desc', d), type = TYPE_NAMES[o.type] || 'unsupported';
        list.push({ name: b.str(o.name), type, access: ACCESS[o.access], nodes: type === 'SFNode' || type === 'MFNode' });
      }
      return list;
    });
  }
  /** A field's value as XML attribute text, or null for a field without one. */
  getText(node, field) {
    try {
      return this._buffer((a, buf) => this._call('x3d_doc_get_field_text', node, a.str(field), buf));
    } catch (e) {
      if (e.status === C.X3D_ERR_NOT_READABLE || e.status === C.X3D_ERR_TYPE) return null;
      throw e;
    }
  }
  /** Parse `text` for the field's type and store it (X3DError on bad text). */
  setText(node, field, text) { this.b.scoped(a => this._call('x3d_doc_set_field_text', node, a.str(field), a.str(String(text)))); }

  /** The nodes in a slot; parent 0 lists the root nodes. */
  children(parent = 0, field = '') {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out(), name = a.str(field);
      this._call('x3d_doc_child_count', parent, name, out);
      const n = b.u32(out), list = [];
      for (let i = 0; i < n; i++) { this._call('x3d_doc_child', parent, name, i, out); list.push(b.u32(out)); }
      return list;
    });
  }
  /** Place `child` in a slot (field '' takes its containerField; index -1 appends). */
  insert(parent, field, index, child) {
    this.b.scoped(a => this._call('x3d_doc_insert', parent, a.str(field || ''), index < 0 ? APPEND : index, child));
  }
  remove(parent, field, index) { this.b.scoped(a => this._call('x3d_doc_remove', parent, a.str(field || ''), index)); }

  /** [{fromNode, fromField, toNode, toField}] by DEF name, in document order. */
  routes() {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out();
      this._call('x3d_doc_route_count', out);
      const n = b.u32(out), r = a.struct('x3d_route_info'), list = [];
      for (let i = 0; i < n; i++) {
        this._call('x3d_doc_route', i, r);
        const o = b.read('x3d_route_info', r);
        list.push({ fromNode: b.xstr(o.from_node), fromField: b.xstr(o.from_field), toNode: b.xstr(o.to_node), toField: b.xstr(o.to_field) });
      }
      return list;
    });
  }
  addRoute(from, fromField, to, toField) {
    this.b.scoped(a => this._call('x3d_doc_add_route', from, a.str(fromField), to, a.str(toField)));
  }
  removeRoute(index) { this._call('x3d_doc_remove_route', index); }

  /** What `x3d validate` reports for the document: [{severity, category, message}],
   *  severity 'error' or 'warning'. */
  validate() {
    const b = this.b;
    return b.scoped(a => {
      const out = a.out();
      this._call('x3d_doc_validate', out);
      const list = b.u32(out);
      try {
        this._check(b.fn.x3d_diagnostics_count(list, out));
        const n = b.u32(out), d = a.struct('x3d_diagnostic'), items = [];
        for (let i = 0; i < n; i++) {
          this._check(b.fn.x3d_diagnostics_get(list, i, d));
          const o = b.read('x3d_diagnostic', d);
          items.push({ severity: o.severity === C.X3D_DIAGNOSTIC_ERROR ? 'error' : 'warning',
            category: CATEGORIES[o.category] || 'other', message: b.str(o.message) });
        }
        return items;
      } finally { b.fn.x3d_diagnostics_free(list); }
    });
  }
}

const CATEGORIES = Object.fromEntries(Object.entries(C)
  .filter(([k]) => /^X3D_DIAGNOSTIC_/.test(k) && !/^X3D_DIAGNOSTIC_(WARNING|ERROR)$/.test(k))
  .map(([k, v]) => [v, k.slice(15).toLowerCase().replace(/_/g, '-')]));

// The struct layouts this file reads must exist in the binding.
for (const s of ['x3d_doc_node_info', 'x3d_route_info', 'x3d_buffer', 'x3d_field_desc'])
  if (!STRUCTS[s]) throw new Error(`x3d_c.js has no ${s}: rebuild the binding`);

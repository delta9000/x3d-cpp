// x3d-tiles.js — OGC 3D Tiles in the browser viewer. The runtime's tileset controller
// (x3d_tileset_*) selects content for the bound camera on each update; each selected
// content runs in its own session, drawn by an X3DWebGPUView attached to the world's view
// at the content's placements. Tile, subtree and model bytes come through the world
// browser's resource fetcher; glTF and embedded GLB models are imported in the runtime.
import { C, STRUCTS } from './x3d_c.js';
import { X3DWebGPUView } from './x3d-webgpu.js';

const len = v => Math.hypot(v[0], v[1], v[2]);
const norm = v => { const l = len(v) || 1; return [v[0] / l, v[1] / l, v[2] / l]; };
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];

/** East, up and south unit vectors at an earth-fixed point (WGS84 geodetic up). The
 *  tileset origin frame maps them to X3D +X, +Y and +Z. */
export function eastUpSouth(p) {
  const e2 = 6.69437999014e-3;
  const up = norm([p[0], p[1], p[2] / (1 - e2)]);
  const east = len([p[0], p[1], 0]) > 0 ? norm([-p[1], p[0], 0]) : [1, 0, 0];
  return { east, up, south: cross(east, up) };
}

function invertRigid(m) {   // column-major world-to-eye -> eye position
  const r = [m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]], t = [m[12], m[13], m[14]];
  return [-(r[0] * t[0] + r[1] * t[1] + r[2] * t[2]), -(r[3] * t[0] + r[4] * t[1] + r[5] * t[2]), -(r[6] * t[0] + r[7] * t[1] + r[8] * t[2])];
}

export class X3DTileset extends EventTarget {
  /** `browser` runs the world the tiles join; `view` is its X3DWebGPUView. */
  constructor(browser, view, { maximumError = 16, origin = null, basis = null } = {}) {
    super();
    Object.assign(this, { browser, view, maximumError, origin, basis });
    this.handle = 0; this.contents = new Map(); this.pending = false; this.errors = [];
    this.M = browser.M; this.b = browser.b;
  }

  /** Fetch a tileset.json and create the controller. Without an `origin`, the root
   *  transform's translation is the origin and east/up/south its basis. */
  async load(url) {
    const absolute = new URL(url, document.baseURI).href;
    const res = await fetch(absolute);
    if (!res.ok) throw new Error(`${url}: HTTP ${res.status}`);
    const text = await res.text();
    if (!this.origin) {
      const t = JSON.parse(text).root?.transform;
      this.origin = t ? [t[12], t[13], t[14]] : [0, 0, 0];
      if (!this.basis && len(this.origin) > 1e6) { const f = eastUpSouth(this.origin); this.basis = [...f.east, ...f.up, ...f.south]; }
    }
    const b = this.b, M = this.M;
    this.handle = b.scoped(a => {
      const bytes = M.lengthBytesUTF8(text), src = a.bytes(bytes + 1);
      M.stringToUTF8(text, src, bytes + 1);
      const basis = this.basis ? a.bytes(72) : 0;
      if (basis) M.HEAPF64.set(this.basis, basis >> 3);
      const opts = a.struct('x3d_tileset_options', { struct_size: STRUCTS.x3d_tileset_options.size,
        asset_handler: this.browser._resourceFn, asset_user: 0, origin: this.origin, basis });
      const out = a.out();
      this.browser._check(b.fn.x3d_tileset_create(src, bytes, a.str(absolute), opts, out));
      return b.u32(out);
    });
    this.url = absolute;
    return this;
  }

  /** Select for the world's bound camera at a viewport `height` in pixels and `aspect`
   *  (width / height), and attach what changed. Call once per frame. */
  update(height, aspect = 1) {
    if (!this.handle || !this.browser.session) return;
    const b = this.b, M = this.M, cam = this.browser.camera();
    // x3d_camera_data.field_of_view spans the smaller side; the tileset wants the vertical one.
    const vfov = aspect >= 1 ? cam.field_of_view : 2 * Math.atan(Math.tan(cam.field_of_view / 2) / aspect);
    const eye = invertRigid(cam.view);
    const near = cam.near_plane > 0 ? cam.near_plane : 0.1, far = cam.far_plane > near ? cam.far_plane : 1e7;
    const f = 1 / Math.tan(vfov / 2), proj = [f / aspect, 0, 0, 0, 0, f, 0, 0, 0, 0, (far + near) / (near - far), -1, 0, 0, 2 * far * near / (near - far), 0];
    const clip = new Float32Array(16);
    for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
      let s = 0; for (let k = 0; k < 4; k++) s += proj[k * 4 + r] * cam.view[c * 4 + k];
      clip[c * 4 + r] = s;
    }
    const sel = b.scoped(a => {
      const wtc = a.bytes(64); M.HEAPF32.set(clip, wtc >> 2);
      const v = a.struct('x3d_tile_view', { struct_size: STRUCTS.x3d_tile_view.size, eye, vertical_fov: vfov,
        height_pixels: height, world_to_clip: cam.ortho ? 0 : wtc });
      const out = a.out();
      this.browser._check(b.fn.x3d_tileset_tick(this.handle, v, 1, this.maximumError, out));
      return b.u32(out);
    });
    try { this._apply(sel); } finally { b.fn.x3d_tile_selection_free(sel); }
  }

  _apply(sel) {
    const b = this.b, M = this.M;
    // The u32 a getter writes (a uint8_t flag reads in its low byte).
    const read = (fn, ...args) => b.scoped(a => { const out = a.out(); this.browser._check(fn(sel, ...args, out)); return b.u32(out); });
    this.pending = (read(b.fn.x3d_tile_selection_pending) & 0xff) !== 0;
    const errorCount = read(b.fn.x3d_tile_selection_error_count);
    this.errors = Array.from({ length: errorCount }, (_, i) => b.scoped(a => {
      const s = a.struct('x3d_string'); this.browser._check(b.fn.x3d_tile_selection_error(sel, i, s)); return b.xstr(b.read('x3d_string', s));
    }));
    const n = read(b.fn.x3d_tile_selection_count), seen = new Map(), next = new Map();
    for (let i = 0; i < n; i++) {
      const c = b.scoped(a => { const s = a.struct('x3d_tile_content'); this.browser._check(b.fn.x3d_tile_selection_get(sel, i, s)); return b.read('x3d_tile_content', s); });
      const uri = b.xstr(c.uri), k = seen.get(uri) || 0, key = `${uri}#${k}`;
      seen.set(uri, k + 1);
      let entry = this.contents.get(key);
      if (!entry) {
        const doc = read(b.fn.x3d_tile_selection_document, i);
        const child = this.browser.runtime.createBrowser();
        child.interactive = false;
        child.loadDocument(doc, uri.slice(0, uri.lastIndexOf('/') + 1));
        child.tick(0);
        const view = new X3DWebGPUView(this.view.device, child, this.view.format, { fitCamera: false, samples: this.view.samples });
        view.sync(true);
        entry = { uri, child, view, placements: null };
      }
      const placements = Array.from({ length: c.placement_count }, (_, p) => b.scoped(a => {
        const m = a.bytes(128); this.browser._check(b.fn.x3d_tile_selection_placement(sel, i, p, m));
        return Array.from(M.HEAPF64.subarray(m >> 3, (m >> 3) + 16));
      }));
      if (JSON.stringify(placements) !== entry.placements) {
        entry.placements = JSON.stringify(placements);
        this.view.attach(entry.view, placements);
      }
      next.set(key, entry);
    }
    for (const [key, entry] of this.contents) if (!next.has(key)) this._release(entry);
    const changed = next.size !== this.contents.size || [...next.keys()].some(k => !this.contents.has(k));
    this.contents = next;
    if (changed) this.dispatchEvent(new CustomEvent('change', { detail: { contents: [...next.values()].map(e => e.uri), pending: this.pending, errors: this.errors } }));
  }
  _release(entry) {
    this.view.detach(entry.view);
    entry.view.destroy();
    entry.child.dispose();
  }

  /** Release every content and the controller. */
  dispose() {
    for (const entry of this.contents.values()) this._release(entry);
    this.contents.clear();
    if (this.handle) this.b.fn.x3d_tileset_destroy(this.handle);
    this.handle = 0;
  }
}

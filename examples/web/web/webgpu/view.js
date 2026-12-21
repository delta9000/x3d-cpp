import { C } from '../x3d_c.js';
import { ENV_BYTES, SLOTS, TEX_BYTES, TEXS_BYTES } from './layout.js';
import { mul, mul32, invert } from './math.js';
import { sharedPipelines, pipelineMethods } from './pipelines.js';
import { meshMethods } from './meshes.js';
import { skinMethods } from './skin.js';
import { textureMethods } from './textures.js';
import { shadowEnabled, lightingMethods } from './lighting.js';
import { environmentMethods } from './environment.js';
import { backgroundMethods } from './background.js';
import { captureMethods } from './captures.js';
import { splatMethods } from './splats.js';
import { volumeMethods } from './volumes.js';
import { frameMethods } from './frame.js';

export class X3DWebGPUView {
  /** Draws `browser` into colour targets of `format`; `render(view)` encodes one frame. */
  // options.clearColor: the colour without a Background (cpu_raster's 0.10 0.12 0.18).
  // options.fitCamera: frame the scene as cpu_raster does when no Viewpoint is bound.
  constructor(device, browser, format = 'rgba8unorm', options = {}) {
    this.device = device; this.browser = browser; this.format = format;
    this.options = { clearColor: [0.10, 0.12, 0.18], fitCamera: true, ...options };
    if (options.hostCamera) this.setHostCamera(options.hostCamera);
    // options.samples 4: 4x MSAA at the standard sample positions, as cpu_raster --samples 4.
    this.samples = this.options.samples === 4 ? 4 : 1;
    const shared = sharedPipelines(device);
    this.shared = shared;
    this.rendered = []; this.cubes = []; this.images = new Map(); this.captureTargets = new Map();
    this.capturePool = []; this.captureParams = []; this.volumePool = []; this.retiredCaptures = [];
    // Capture targets whose one-shot draw a sync has seen but no render() has drawn yet.
    this.pendingCaptures = new Set();
    this.layers = []; this.framePool = []; this.bgPool = []; this.splatPool = new Map(); this.dashPool = [];
    this.frameGroups = new WeakMap(); this.bgGroups = new WeakMap(); this.staging = new WeakMap();
    Object.assign(this, { module: shared.module, frameLayout: shared.frameLayout, itemLayout: shared.itemLayout,
      texLayout: shared.texLayout, layout: shared.layout, pipelines: shared.pipelines });
    this.white = this._uploadTexture({ width: 1, height: 1, rgba: new Uint8Array([255, 255, 255, 255]) }, false);
    this.solidDash = device.createBuffer({ size: 16, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
    device.queue.writeBuffer(this.solidDash, 0, new Float32Array([1, 1, 0, 0]));
    this.emptyEnvironment = device.createBuffer({ size: ENV_BYTES, usage: GPUBufferUsage.STORAGE });
    this.emptyDepth = device.createTexture({ size: [1, 1], format: 'depth32float', usage: GPUTextureUsage.TEXTURE_BINDING });
    this.lightPool = [];
    this.environmentLights = []; this.envImages = new Map(); this.frameResources = [];
    this.pending = new Set(); this.decoded = new Map();
    this.projectors = []; this.projectorAtlas = this.white;
    // options.glyphAtlas {width, height, rgba}: the atlas the browser's glyph handler indexes.
    this.glyphAtlas = this.options.glyphAtlas ? this._uploadTexture(this.options.glyphAtlas, false) : this.white;
    this.meshes = new Map(); this.items = new Map(); this.particleMeshes = [];
    this.attached = new Map();
    this.inverseModel = new Float32Array(16);
    this.itemCap = 0; this._ensureItemBuffer(64);
  }

  /** Also draw `view`'s items (another X3DWebGPUView on this device, synced by its owner), once per
   *  column-major model-to-world matrix in `placements`. They take this world's global lights, fog,
   *  layers and camera; `view`'s own environment is not drawn. Attach again to move them. */
  attach(view, placements) { this.attached.set(view, { placements: placements.map(m => Float32Array.from(m)), placed: new Map() }); }
  detach(view) { this.attached.delete(view); }
  _attachedItems() {
    const out = [];
    if (!this.attached.size) return out;
    const lights = (this.lights || []).flatMap((L, i) => L.global ? [i] : []);
    const layer = this.layers[0]?.ordinal ?? 0;
    for (const [view, { placements, placed }] of this.attached) {
      if (view.destroyed) continue;
      for (const it of view.items.values()) {
        if (it.volume || it.particles) continue;   // both are read from their own view's session each frame
        placements.forEach((p, k) => {
          const key = `${it.id}:${k}`;
          let c = placed.get(key);
          if (!c || c.model !== it.model) placed.set(key, c = { model: it.model, matrix: mul(p, it.model) });
          if (this.fitShadows && !it.splats) it.mesh.positions ??= view.browser.itemMesh(it.id, true).positions;
          out.push({ ...it, model: c.matrix, sourceBrowser: view.browser, lights, localFog: -1, projectorMask: 0, layer, envStart: 0, envCount: 0 });
        });
      }
    }
    return out;
  }

  _pooled(pool, i, size, usage = GPUBufferUsage.UNIFORM) {
    if (!pool[i] || pool[i].size < size) {
      pool[i]?.destroy();
      pool[i] = this.device.createBuffer({ size, usage: usage | GPUBufferUsage.COPY_DST });
    }
    return pool[i];
  }

  // A pooled buffer can change roles between frames. Clear optional fields before
  // packing and compare the resulting bits, including signed zero, with the last upload.
  _stage(buffer, size = buffer.size) {
    let data = this.staging.get(buffer);
    if (!data || data.u.byteLength !== size) {
      const u = new Uint32Array(size / 4);
      data = { u, f: new Float32Array(u.buffer), previous: null };
      this.staging.set(buffer, data);
    } else data.u.fill(0);
    return data;
  }

  _uploadChanged(buffer) {
    const data = this.staging.get(buffer), { u, previous } = data;
    if (previous) {
      let i = 0;
      while (i < u.length && u[i] === previous[i]) i++;
      if (i === u.length) return;
    }
    this.device.queue.writeBuffer(buffer, 0, u);
    if (previous) previous.set(u);
    else data.previous = u.slice();
  }

  destroy() {
    this.destroyed = true;
    this.emptyEnvironment.destroy(); this.envIndices?.destroy();
    this.splatQuads?.destroy();
    for (const r of this.splatPool.values()) r.destroy();
    this.emptyDepth.destroy(); this.shadowDepth?.destroy();
    for (const b of this.lightPool) b.destroy();
    for (const r of [...this.envImages.values(), ...this.frameResources]) r.destroy();
    if (this.projectorAtlas !== this.white) this.projectorAtlas.destroy();
    if (this.glyphAtlas !== this.white) this.glyphAtlas.destroy();
    for (const target of [...this.retiredCaptures, ...this.captureTargets.values()]) this._releaseCapture(target);
    for (const L of [...this.layers, ...this.rendered]) if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy();
    for (const b of [...this.framePool, ...this.bgPool, ...this.capturePool, ...this.volumePool, ...this.captureParams]) b.destroy();
    for (const it of this.items.values()) this._releaseTextures(it.tex);
    this.untextured?.texBuffer.destroy();
    for (const g of [...this.meshes.values(), ...this.particleMeshes]) { g.vb.destroy(); g.ib?.destroy(); this._releaseSkin(g.skin); }
    this.meshes.clear(); this.items.clear(); this.itemBuf.destroy(); this.white.destroy(); this.solidDash.destroy();
    this.itemSlots.length = 0; this.itemData = this.itemOffsets = null;
    this.staging = this.frameGroups = this.bgGroups = null;
    for (const b of this.dashPool) b.destroy();
  }

  // ---- textures ----
  static MODES = ['MODULATE', 'OFF', 'REPLACE', 'SELECTARG2', 'MODULATE2X', 'MODULATE4X', 'ADD', 'ADDSIGNED',
    'ADDSIGNED2X', 'SUBTRACT', 'ADDSMOOTH', 'BLENDDIFFUSEALPHA', 'BLENDTEXTUREALPHA', 'BLENDFACTORALPHA',
    'BLENDCURRENTALPHA', 'MODULATEALPHA_ADDCOLOR', 'MODULATEINVALPHA_ADDCOLOR', 'MODULATEINVCOLOR_ADDALPHA', 'DOTPRODUCT3'];
  static modeId(name) {
    const n = (name || '').trim();
    if (n === 'SELECTARG1') return 2;
    const i = X3DWebGPUView.MODES.indexOf(n);
    return i < 0 ? 0 : i;
  }

  // Copy the image before freeing the material or light snapshot. A sibling
  // face can still be waiting for a URL when the snapshot goes away.
  _textureImage(t) {
    const { b, M } = this.browser, n = t.width * t.height * 4;
    return { urls: Array.from({ length: t.url_count }, (_, k) => b.xstr(b.read('x3d_string', t.urls + k * 8))),
      base: b.str(t.base_url), width: t.width, height: t.height, mag: t.mag_filter, refresh: t.refresh_generation,
      rgba: t.rgba && n && t.depth <= 1 ? M.HEAPU8.slice(t.rgba, t.rgba + n) : null };
  }

  // §34.4: the feed lists left before right. Texture.hpp CubeFace and the shaders use right before left.
  _cubeFaces(t, td, stage) {
    const { b, M } = this.browser, n = t.width * t.height * 4;
    return [0, 1, 3, 2, 4, 5].map(k => {
      if (t.depth === 6 && t.rgba && n)
        return { width: t.width, height: t.height, mag: t.mag_filter, rgba: M.HEAPU8.slice(t.rgba + n * k, t.rgba + n * (k + 1)) };
      if (k >= t.stage_count || stage(k) !== C.X3D_OK) return null;
      const face = b.read('x3d_texture_data', td);
      return face.rgba || face.source === C.X3D_TEXTURE_URL ? this._textureImage(face) : null;
    });
  }

  _readMaterial(id, includeBack) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_material(br.session, id, out));
      const mp = b.u32(out);
      try {
        const md = a.struct('x3d_material_data'); br._check(b.fn.x3d_material_view(mp, md));
        const m = b.read('x3d_material_data', md), td = a.struct('x3d_texture_data'), list = [];
        for (let i = 0; i < m.texture_count; i++) {
          br._check(b.fn.x3d_material_texture(mp, i, td));
          const t = b.read('x3d_texture_data', td), n = t.width * t.height * 4;
          const faces = t.source === C.X3D_TEXTURE_CUBE && (t.rgba || t.stage_count)
            ? this._cubeFaces(t, td, k => b.fn.x3d_material_texture_stage(mp, i, k, td)) : null;
          let volume = null;
          if (t.source === C.X3D_TEXTURE_3D) {
            if (t.rgba && n && t.depth >= 1) volume = { width: t.width, height: t.height, depth: t.depth, rgba: M.HEAPU8.slice(t.rgba, t.rgba + n * t.depth) };
            else {
              const sd = a.struct('x3d_texture_data'), slices = [];
              for (let k = 0; k < t.stage_count; k++)
                slices.push(b.fn.x3d_material_texture_stage(mp, i, k, sd) === C.X3D_OK ? this._textureImage(b.read('x3d_texture_data', sd)) : null);
              if (slices.length) volume = { slices };
            }
            if (volume) volume.repeat = [t.repeat_s, t.repeat_t, t.repeat_r];
          }
          const P = t.tex_coord_gen_parameter ? Array.from(M.HEAPF32.subarray(t.tex_coord_gen_parameter >> 2, (t.tex_coord_gen_parameter >> 2) + t.tex_coord_gen_parameter_count)) : [];
          list.push({ slot: t.slot, source: t.source, target: t.target, channel: t.texcoord_set, ...this._textureImage(t), components: t.components, faces, volume,
            genMode: t.has_tex_coord_gen ? (t.tex_coord_gen_mode || 1) : 0, genParams: P,
            genXform: Array.from(t.generated_transform), m3d: Array.from(t.texture3d_matrix),
            wrap: [t.boundary_mode[0] || (t.repeat_s ? 1 : 3), t.boundary_mode[1] || (t.repeat_t ? 1 : 3)],
            border: t.border_color, min: t.min_filter, mipmaps: !!t.generate_mipmaps,
            aniso: t.anisotropic_degree || 1, mode: b.str(t.multi_mode), sourceArg: b.str(t.multi_source),
            func: b.str(t.multi_function), factor: [...t.multi_color, t.multi_alpha] });
        }
        const box = a.bytes(4); b.fn.x3d_material_volume_box_default(mp, box);
        let backMaterial = null;
        if (includeBack && m.has_back_material && m.back_material_constraint_met) {
          // Compatible materials share the same effective texture inputs.
          br._check(b.fn.x3d_material_back(mp, out));
          br._check(b.fn.x3d_material_view(b.u32(out), md));
          backMaterial = b.read('x3d_material_data', md);
        }
        return { material: m, backMaterial, list, boxDefault: !!M.HEAPU8[box] };
      } finally { b.fn.x3d_material_free(mp); }
    });
  }

  // Material textures into slots: base stages first (BASE_COLOR, DIFFUSE, or EMISSIVE on an
  // unlit material, in authored order), then one texture per other slot (MaterialShader buildTextures).
  _itemTextures({ list, boxDefault }, model) {
    // With no stages the texture uniforms are all zero and all slots sample white.
    if (!list.length && this.untextured) return this.untextured;
    const unlit = model === C.X3D_MATERIAL_UNLIT;
    const isBase = t => t.slot === C.X3D_TEXTURE_BASE_COLOR || t.slot === C.X3D_TEXTURE_DIFFUSE || (unlit && t.slot === C.X3D_TEXTURE_EMISSIVE);
    const slots = new Array(SLOTS).fill(null);
    const stages = list.filter(isBase).slice(0, 4);
    stages.forEach((t, k) => { slots[k] = t; });
    const phys = model === C.X3D_MATERIAL_PHYSICAL;
    const other = { [C.X3D_TEXTURE_NORMAL]: 4, [C.X3D_TEXTURE_EMISSIVE]: 5,
      [phys ? C.X3D_TEXTURE_METALLIC_ROUGHNESS : C.X3D_TEXTURE_SPECULAR]: 6,
      [C.X3D_TEXTURE_OCCLUSION]: 7, [C.X3D_TEXTURE_AMBIENT]: 8, [C.X3D_TEXTURE_SHININESS]: 9 };
    for (const t of list) { const k = other[t.slot]; if (k !== undefined && !slots[k] && !(unlit && t.slot === C.X3D_TEXTURE_EMISSIVE)) slots[k] = t; }
    const buf = this.device.createBuffer({ size: TEXS_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    const entry = { texBuffer: buf, texGroup: null, texViews: new Array(SLOTS).fill(this.white), texSlots: slots, stageCount: stages.length, boxDefault, alpha: false };
    // MaterialDesc::alphaTexture(): a colour stage with an alpha channel and a pixel alpha below 255. The
    // channel is enough for a MultiTexture stage and for CLAMP_TO_BOUNDARY with a translucent border.
    for (const t of stages) {
      if (t.faces || t.volume || !t.rgba) continue;
      if (t.components === 1 || t.components === 3) continue;
      if (t.components && (t.mode || (t.border[3] < 1 && t.wrap.includes(4)))) entry.alpha = true;
      for (let i = 3; i < t.rgba.length && !entry.alpha; i += 4) entry.alpha = t.rgba[i] !== 255;
    }
    const isStage = k => k < stages.length;
    const bind = (buffer, views) => {
      const data = new ArrayBuffer(TEXS_BYTES), f = new Float32Array(data), u = new Uint32Array(data);
      slots.forEach((t, k) => {
        const o = k * TEX_BYTES / 4, tex = views[k];
        if (!t) return;
        const bound = tex !== this.white;
        f[o] = tex.width; f[o + 1] = tex.height; u[o + 2] = t.mipmaps ? tex.levels || 1 : 1; u[o + 3] = bound ? 1 : 0;
        u[o + 4] = t.wrap[0]; u[o + 5] = t.wrap[1]; u[o + 6] = t.mag; u[o + 7] = t.min;
        f.set(t.border, o + 8);
        u[o + 12] = t.channel; f[o + 13] = t.aniso;
        const [mr, ma] = (t.mode || 'MODULATE').split(',');
        u[o + 14] = X3DWebGPUView.modeId(mr); u[o + 15] = X3DWebGPUView.modeId(ma ?? mr);
        u[o + 16] = { DIFFUSE: 1, SPECULAR: 2, FACTOR: 3 }[t.sourceArg] || 0;
        u[o + 17] = { COMPLEMENT: 1, ALPHAREPLICATE: 2 }[t.func] || 0;
        u[o + 84] = phys && (k < 4 || k === 5) ? 1 : 0;   // colour textures decode from sRGB (buildTextures)
        u[o + 18] = t.genMode; u[o + 19] = t.source === C.X3D_TEXTURE_CUBE || t.source === C.X3D_TEXTURE_GENERATED_CUBE ? 1 : t.volume ? 2 : 0;
        f.set(t.factor, o + 20);
        const g = (i, fb) => i < t.genParams.length ? t.genParams[i] : fb;
        if (t.genMode === 8 || t.genMode === 9) { f.set([g(0, 1), g(1, 1), g(2, 1), g(3, 0), g(4, 0), g(5, 0)], o + 24); }
        else if (t.genMode === 10 || t.genMode === 11) { f.set([g(0, 1), g(1, 0), g(2, 0), g(3, 0)], o + 24); }
        for (let r = 0; r < 3; r++) f.set(t.genXform.slice(r * 3, r * 3 + 3), o + 32 + r * 4);
        for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) f[o + 44 + c * 4 + r] = t.m3d[r * 4 + c];
        if (tex.faces) tex.faces.forEach((fc, i) => f.set(fc, o + 60 + i * 4));
        if (tex.volume) { f.set(tex.volume, o + 60); f.set([...t.volume.repeat.map(Number), t.mag === 3 || t.mag === 4 ? 1 : 0], o + 64); }
      });
      u[SLOTS * TEX_BYTES / 4] = stages.length;
      this.device.queue.writeBuffer(buffer, 0, data);
      return this.device.createBindGroup({ layout: this.texLayout, entries: [{ binding: 0, resource: { buffer } },
        ...views.map((t, k) => ({ binding: k + 1, resource: t.createView({ dimension: '2d-array' }) }))] });
    };
    const write = () => { entry.texGroup = bind(buf, entry.texViews); };
    if (slots.some(t => t?.target)) entry.bindCaptures = buffer =>
      bind(buffer, slots.map((t, k) => this.images.get(t?.target) || entry.texViews[k]));
    slots.forEach((t, k) => {
      if (!t) return;
      const mip = t.mipmaps && [3, 4, 6, 7].includes(t.min);
      if (t.volume) {
        const sl = t.volume.slices;
        if (!sl || !sl.some(x => x && !x.rgba && x.urls.length)) { entry.texViews[k] = this._uploadVolume(t.volume); return; }
        const p = Promise.all(sl.map(x => x && !x.rgba && x.urls.length ? this._decodeURL(x.urls, x.base) : x)).then(imgs => {
          if (!this.destroyed && !entry.released) { entry.texViews[k] = this._uploadVolume({ ...t.volume, slices: imgs }); write(); }
        }).finally(() => this.pending.delete(p));
        this.pending.add(p);
        return;
      }
      if (t.faces) {
        this._whenCubeFaces(t.faces, faces => {
          if (this.destroyed || entry.released) return;
          entry.texViews[k] = this._uploadCube(faces);
          if (entry.texGroup) write();
        });
        return;
      }
      if (t.rgba && t.width && t.height) entry.texViews[k] = this._uploadTexture(t, mip);
      else if ((t.source === C.X3D_TEXTURE_URL || t.source === C.X3D_TEXTURE_CUBE) && t.urls.length) {
        const cube = t.source === C.X3D_TEXTURE_CUBE;
        this._whenDecoded(this._decodeURL(t.urls, t.base, cube ? { cube, generation: t.refresh } : undefined), img => {
          if (!img || this.destroyed || entry.released) return;
          entry.texViews[k] = cube ? this._uploadImageCube(img) : this._uploadTexture(img, mip);
          if (cube) entry.imageCube = true;
          if (isStage(k) && img.alpha) entry.alpha = true;
          if (entry.texGroup) write();
        });
      }
    });
    write();
    if (!list.length) this.untextured = entry;
    return entry;
  }
  _releaseTextures(entry) {
    if (entry === this.untextured) return;        // owned by the view
    if (entry.gpu) for (const g of entry.gpu) g.destroy();
    entry.released = true;
    if (!entry.texBuffer) return;                 // splat and volume items own no material textures
    entry.texBuffer.destroy();
    for (const t of entry.texViews) if (t !== this.white) t.destroy();
  }
  /** Resolves when every texture image started so far has been decoded. */
  async texturesReady() { while (this.pending.size) await Promise.all([...this.pending]); }

  /** Before tick, select one reverse-Z camera for extraction and drawing. */
  setHostCamera(camera) {
    const br = this.browser, b = br.b;
    if (!camera) {
      br._check(b.fn.x3d_session_set_view_volumes(br.session, 0, 0));
      this.hostCamera = null;
      return;
    }
    const { width, height } = camera;
    const view = new Float32Array(camera.view), projection = new Float32Array(camera.projection);
    if ([view, projection].some(m => m.length !== 16 || !m.every(Number.isFinite)))
      throw new TypeError('expected two finite 4x4 matrices');
    const pose = invert(view);
    b.scoped(a => {
      const clip = a.bytes(64), size = a.bytes(8), eye = a.bytes(24);
      br.M.HEAPF32.set(mul32(projection, view), clip >> 2);
      br.M.HEAP32.set([width, height], size >> 2);
      br.M.HEAPF32.set([...pose.slice(12, 15), ...pose.slice(4, 7)], eye >> 2);
      br._check(b.fn.x3d_session_set_view_volumes_ex(br.session, clip, eye, size, 1, 1));
    });
    this.hostCamera = { view, hostProjection: projection, ortho: projection[15] !== 0 };
  }

  /** Pull the whole feed (snapshot) or the changes since the last call. */
  sync(full = false) {
    const br = this.browser, d = br.delta(full, this.hostCamera ? 0 : null);
    if (d.lights || full) {
      this.lights = br.lights();
      this.fitShadows = this.lights.some(l => l.type === C.X3D_LIGHT_DIRECTIONAL && shadowEnabled(l));
    }
    if (full) { for (const it of this.items.values()) this._releaseTextures(it.tex); this.items.clear(); }
    for (const id of d.removed) { const it = this.items.get(id); if (it) this._releaseTextures(it.tex); this.items.delete(id); }
    const changedMeshes = new Set([...d.added, ...d.geometry]);
    const touched = new Set([...changedMeshes, ...d.material]);
    for (const id of d.skin) {
      const it = this.items.get(id);
      if (it && !changedMeshes.has(id)) it.mesh = this._mesh(id, it.mesh);
    }
    if (d.lights) for (const [id, it] of this.items) if (!it.splats) touched.add(id);
    // A moved mesh keeps its mesh, material and textures: re-read only its placement.
    for (const id of d.transform) {
      const it = this.items.get(id);
      if (touched.has(id)) continue;
      if (it?.splats) { it.model = br.itemTransform(id); continue; }
      if (!it || it.volume || it.clipCount) { touched.add(id); continue; }
      it.model = br.itemTransform(id);
      it.clip = br.b.scoped(a => { const c = a.bytes(16); br._check(br.b.fn.x3d_session_item_clip(br.session, id, c)); return Array.from(br.M.HEAPF32.subarray(c >> 2, (c >> 2) + 4)); });
    }
    for (const id of touched) {
      const info = br.b.scoped(a => { const s = a.struct('x3d_item_info');
        br._check(br.b.fn.x3d_session_item_info(br.session, id, s));
        const t = a.out(); br._check(br.b.fn.x3d_session_item_render_target(br.session, id, t));
        return { ...br.b.read('x3d_item_info', s), target: BigInt(br.b.u32(t)) }; });
      if (info.role !== C.X3D_ITEM_VISUAL) continue;
      if (info.kind === C.X3D_ITEM_SPLATS || info.kind === C.X3D_ITEM_VOLUME) {
        const old = this.items.get(id);
        if (old) this._releaseTextures(old.tex);
        this.items.set(id, info.kind === C.X3D_ITEM_SPLATS ? this._readSplats(id, info) : this._readVolume(id, info));
        continue;
      }
      const particles = info.kind === C.X3D_ITEM_PARTICLES;
      if (!particles && info.kind !== C.X3D_ITEM_MESH) continue;
      const old = this.items.get(id);
      if (old) this._releaseTextures(old.tex);
      const lights = this._itemLights(id);
      const mesh = !old || changedMeshes.has(id) ? this._mesh(id) : old.mesh;
      if (this.fitShadows && !particles) mesh.positions ??= br.itemMesh(id, true).positions;
      const surface = this._readMaterial(id, particles || mesh.topology === C.X3D_TRIANGLES && !mesh.solid);
      const m = surface.material;
      const pointSprite = !!m.point_sprite;
      this.items.set(id, { id, mesh, particles, pointSprite, model: br.itemTransform(id), material: m, backMaterial: surface.backMaterial,
        tex: this._itemTextures(surface, pointSprite && !mesh.hasNormals ? C.X3D_MATERIAL_UNLIT : m.model),
        lights, castShadow: !!info.cast_shadow, localFog: info.local_fog, layer: info.layer, target: info.target, viewport: Array.from(info.viewport),
        clip: br.b.scoped(a => { const c = a.bytes(16); br._check(br.b.fn.x3d_session_item_clip(br.session, id, c)); return Array.from(br.M.HEAPF32.subarray(c >> 2, (c >> 2) + 4)); }),
        clipCount: Math.min(6, info.clip_plane_count), clipPlanes: Float32Array.from(info.clip_planes) });
    }
    if (full || d.removed.length || touched.size || d.transform.length || d.skin.length) this.sceneBounds = null;
    // A morph can publish a new geometry version every tick.
    if (full || d.removed.length || d.geometry.length || d.skin.length) {
      const live = new Set(Array.from(this.items.values(), it => it.mesh));
      for (const [key, g] of this.meshes) if (!live.has(g)) {
        g.vb.destroy(); g.ib?.destroy(); this._releaseSkin(g.skin); this.meshes.delete(key);
      }
    }
    if (d.camera || full) this.unbound = !br.viewpoints().some(v => v.bound);
    // §35 layers: re-read each sync (cameras follow navigation); environments when they change.
    const layers = br.layers(), envChanged = d.background || d.fog || full || layers.length !== this.layers.length;
    if (envChanged) for (const L of this.layers) { L.dropped = true; if (L.bgAtlas && L.bgAtlas !== this.white) L.bgAtlas.destroy(); }
    this.layers = layers.map((ld, i) => {
      const L = envChanged ? { env: br.environment(i) } : this.layers[i];
      Object.assign(L, { ordinal: ld.ordinal, active: !!ld.active, viewport: Array.from(ld.viewport), headlight: !!ld.headlight, camera: ld.camera });
      if (envChanged) this._backgroundFaces(L);
      return L;
    });
    this._readCaptures();
    this._readEnvironmentLights();
    if (d.lights || full || touched.size) this._readProjectors();
    if (d.background || d.fog || full) {
      this.localFogs = br.b.scoped(a => {
        const n = a.out(); br._check(br.b.fn.x3d_session_local_fog_count(br.session, n));
        const s = a.struct('x3d_local_fog_data'), list = [];
        for (let i = 0; i < br.b.u32(n); i++) { br._check(br.b.fn.x3d_session_local_fog(br.session, i, s)); list.push(br.b.read('x3d_local_fog_data', s)); }
        return list;
      });
    }
  }
}

// Keep the view's methods non-enumerable, like methods declared in the class.
for (const methods of [pipelineMethods, meshMethods, skinMethods, textureMethods, lightingMethods, environmentMethods,
  backgroundMethods, captureMethods, splatMethods, volumeMethods, frameMethods]) {
  for (const [name, value] of Object.entries(methods))
    Object.defineProperty(X3DWebGPUView.prototype, name, { value, writable: true, configurable: true });
}

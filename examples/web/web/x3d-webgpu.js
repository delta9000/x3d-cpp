// x3d-webgpu.js — draws an X3DBrowser's render feed with WebGPU and WGSL.
// The shading is the X3D lighting model (ISO/IEC 19775-1 §17.2.2) as the
// reference CPU rasterizer evaluates it (ADR-0027): Phong and unlit colours
// written without a transfer function and clamped at 1, the headlight as an
// extra directional light, scoped lights, LINEAR/EXPONENTIAL fog.
import { C } from './x3d_c.js';

const MAX_LIGHTS = 8;                 // scene lights per frame; the headlight is slot 8
const LIGHT_BYTES = 80;
const FRAME_BYTES = 128 + 16 + (MAX_LIGHTS + 1) * LIGHT_BYTES;
const ITEM_BYTES = 512;               // one dynamic-offset slot per placement (256-aligned)

export const WGSL = /* wgsl */`
struct Light {
  dir : vec3f, kind : f32,            // kind 0 directional, 1 point, 2 spot
  pos : vec3f, radius : f32,
  color : vec3f, beam : f32,          // color = rgb * intensity
  ambient : vec3f, cutoff : f32,      // ambient = rgb * ambientIntensity
  atten : vec3f, pad : f32,
};
struct Frame {
  view : mat4x4f, proj : mat4x4f,
  numLights : u32, headlight : u32, pad0 : u32, pad1 : u32,
  lights : array<Light, ${MAX_LIGHTS + 1}>,
};
struct Item {
  model : mat4x4f, normalModel : mat4x4f,
  diffuse : vec4f,                    // rgb, a = 1 - transparency
  emissive : vec3f, ambientIntensity : f32,
  specular : vec3f, shininess : f32,
  shading : u32, hasColors : u32, lightMask : u32, hasNormals : u32,
  fogColor : vec3f, fogType : f32,    // the item's fog: its LocalFog, else the bound Fog
  fogRange : f32, clipCount : u32, pad0 : u32, pad1 : u32,
  clip : array<vec4f, 6>,             // world planes; visible where dot(plane, (p, 1)) >= 0
};
@group(0) @binding(0) var<uniform> F : Frame;
@group(1) @binding(0) var<uniform> I : Item;

struct VOut {
  @builtin(position) clip : vec4f,
  @location(0) posEye : vec3f,
  @location(1) normalEye : vec3f,
  @location(2) color : vec4f,
  @location(3) posWorld : vec3f,
  @location(4) fogDepth : f32,
};

@vertex fn vs(@location(0) p : vec3f, @location(1) n : vec3f, @location(2) c : vec4f,
              @location(3) fd : f32) -> VOut {
  var o : VOut;
  let world = I.model * vec4f(p, 1.0);
  let eye = F.view * world;
  o.posWorld = world.xyz;
  o.fogDepth = fd;
  o.clip = F.proj * eye;
  o.posEye = eye.xyz;
  o.normalEye = (F.view * vec4f((I.normalModel * vec4f(n, 0.0)).xyz, 0.0)).xyz;
  o.color = c;
  return o;
}

// §17.2.2.3 attenuation and §17.4.3 spot factor; false when the light misses.
fn resolveLight(L : Light, posEye : vec3f, Lout : ptr<function, vec3f>, att : ptr<function, f32>) -> bool {
  if (L.kind == 0.0) { *Lout = normalize(-L.dir); *att = 1.0; return true; }
  let toLight = L.pos - posEye;
  let d = length(toLight);
  *Lout = select(vec3f(0.0, 0.0, 1.0), toLight / d, d > 1e-6);
  if (d > L.radius) { return false; }
  *att = 1.0 / max(L.atten.x + L.atten.y * d + L.atten.z * d * d, 1.0);
  if (L.kind == 2.0 && d > 0.0) {
    let ang = acos(clamp(dot(normalize(L.dir), -toLight) / d, -1.0, 1.0));
    if (ang >= L.cutoff) { return false; }
    if (ang > L.beam && L.cutoff > L.beam) { *att *= (L.cutoff - ang) / (L.cutoff - L.beam); }
  }
  return true;
}

// §24.4.2 fog; §24.4.3 an authored FogCoordinate depth replaces the distance.
fn applyFog(c : vec3f, posEye : vec3f, fogDepth : f32) -> vec3f {
  let V = I.fogRange;
  if (I.fogType == 0.0 || V <= 0.0) { return c; }
  if (fogDepth >= 0.0) { return mix(c, I.fogColor, min(fogDepth, 1.0)); }
  let d = length(posEye);
  var f = 0.0;
  if (d < V) { f = select((V - d) / V, exp(-d / (V - d)), I.fogType == 2.0); }
  return c * f + I.fogColor * (1.0 - f);
}

@fragment fn fs(v : VOut, @builtin(front_facing) front : bool) -> @location(0) vec4f {
  for (var k = 0u; k < I.clipCount; k++) {       // §11.4.1 ClipPlane
    if (dot(I.clip[k], vec4f(v.posWorld, 1.0)) < 0.0) { discard; }
  }
  var base = select(I.diffuse.rgb, v.color.rgb, I.hasColors != 0u);
  let alpha = select(I.diffuse.a, v.color.a, I.hasColors == 2u);
  if (I.shading != 0u) {                       // unlit: emissive, or the vertex colour
    let c = select(I.emissive, v.color.rgb, I.hasColors != 0u);
    return vec4f(clamp(applyFog(c, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
  }
  var N = normalize(v.normalEye);
  if (I.hasNormals == 0u) { N = normalize(cross(dpdx(v.posEye), dpdy(v.posEye))); }
  if (!front) { N = -N; }
  let V = normalize(-v.posEye);
  let ambient = I.ambientIntensity * base;
  let expo = I.shininess * 128.0;
  var lit = vec3f(0.0);
  for (var i = 0u; i < ${MAX_LIGHTS + 1}u; i++) {
    if (i < ${MAX_LIGHTS}u) {
      if (i >= F.numLights || (I.lightMask & (1u << i)) == 0u) { continue; }
    } else if (F.headlight == 0u) { continue; }
    let Lt = F.lights[i];
    var L : vec3f; var att = 1.0;
    if (!resolveLight(Lt, v.posEye, &L, &att)) { continue; }
    lit += ambient * Lt.ambient * att;
    let lc = Lt.color * att;
    lit += base * lc * max(dot(N, L), 0.0);
    let H = L + V;
    let hl = length(H);
    let ndh = select(0.0, max(dot(N, H) / hl, 0.0), hl > 1e-6);
    lit += I.specular * lc * select(1.0, pow(ndh, expo), expo > 0.0);
  }
  lit += I.emissive;
  return vec4f(clamp(applyFog(lit, v.posEye, v.fogDepth), vec3f(0.0), vec3f(1.0)), alpha);
}
`;

// ---- small column-major mat4 helpers ----
const mul = (a, b) => { const o = new Float32Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) {
    let s = 0; for (let k = 0; k < 4; k++) s += a[k * 4 + r] * b[c * 4 + k]; o[c * 4 + r] = s; }
  return o; };
function invert(m) {
  const a = Array.from(m), inv = new Float32Array(16);
  inv[0] = a[5]*a[10]*a[15]-a[5]*a[11]*a[14]-a[9]*a[6]*a[15]+a[9]*a[7]*a[14]+a[13]*a[6]*a[11]-a[13]*a[7]*a[10];
  inv[4] = -a[4]*a[10]*a[15]+a[4]*a[11]*a[14]+a[8]*a[6]*a[15]-a[8]*a[7]*a[14]-a[12]*a[6]*a[11]+a[12]*a[7]*a[10];
  inv[8] = a[4]*a[9]*a[15]-a[4]*a[11]*a[13]-a[8]*a[5]*a[15]+a[8]*a[7]*a[13]+a[12]*a[5]*a[11]-a[12]*a[7]*a[9];
  inv[12] = -a[4]*a[9]*a[14]+a[4]*a[10]*a[13]+a[8]*a[5]*a[14]-a[8]*a[6]*a[13]-a[12]*a[5]*a[10]+a[12]*a[6]*a[9];
  inv[1] = -a[1]*a[10]*a[15]+a[1]*a[11]*a[14]+a[9]*a[2]*a[15]-a[9]*a[3]*a[14]-a[13]*a[2]*a[11]+a[13]*a[3]*a[10];
  inv[5] = a[0]*a[10]*a[15]-a[0]*a[11]*a[14]-a[8]*a[2]*a[15]+a[8]*a[3]*a[14]+a[12]*a[2]*a[11]-a[12]*a[3]*a[10];
  inv[9] = -a[0]*a[9]*a[15]+a[0]*a[11]*a[13]+a[8]*a[1]*a[15]-a[8]*a[3]*a[13]-a[12]*a[1]*a[11]+a[12]*a[3]*a[9];
  inv[13] = a[0]*a[9]*a[14]-a[0]*a[10]*a[13]-a[8]*a[1]*a[14]+a[8]*a[2]*a[13]+a[12]*a[1]*a[10]-a[12]*a[2]*a[9];
  inv[2] = a[1]*a[6]*a[15]-a[1]*a[7]*a[14]-a[5]*a[2]*a[15]+a[5]*a[3]*a[14]+a[13]*a[2]*a[7]-a[13]*a[3]*a[6];
  inv[6] = -a[0]*a[6]*a[15]+a[0]*a[7]*a[14]+a[4]*a[2]*a[15]-a[4]*a[3]*a[14]-a[12]*a[2]*a[7]+a[12]*a[3]*a[6];
  inv[10] = a[0]*a[5]*a[15]-a[0]*a[7]*a[13]-a[4]*a[1]*a[15]+a[4]*a[3]*a[13]+a[12]*a[1]*a[7]-a[12]*a[3]*a[5];
  inv[14] = -a[0]*a[5]*a[14]+a[0]*a[6]*a[13]+a[4]*a[1]*a[14]-a[4]*a[2]*a[13]-a[12]*a[1]*a[6]+a[12]*a[2]*a[5];
  inv[3] = -a[1]*a[6]*a[11]+a[1]*a[7]*a[10]+a[5]*a[2]*a[11]-a[5]*a[3]*a[10]-a[9]*a[2]*a[7]+a[9]*a[3]*a[6];
  inv[7] = a[0]*a[6]*a[11]-a[0]*a[7]*a[10]-a[4]*a[2]*a[11]+a[4]*a[3]*a[10]+a[8]*a[2]*a[7]-a[8]*a[3]*a[6];
  inv[11] = -a[0]*a[5]*a[11]+a[0]*a[7]*a[9]+a[4]*a[1]*a[11]-a[4]*a[3]*a[9]-a[8]*a[1]*a[7]+a[8]*a[3]*a[5];
  inv[15] = a[0]*a[5]*a[10]-a[0]*a[6]*a[9]-a[4]*a[1]*a[10]+a[4]*a[2]*a[9]+a[8]*a[1]*a[6]-a[8]*a[2]*a[5];
  const det = a[0]*inv[0]+a[1]*inv[4]+a[2]*inv[8]+a[3]*inv[12];
  for (let i = 0; i < 16; i++) inv[i] /= det || 1;
  return inv;
}
const transpose = m => { const o = new Float32Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) o[c * 4 + r] = m[r * 4 + c]; return o; };
const xformPoint = (m, p) => [0, 1, 2].map(r => m[r] * p[0] + m[4 + r] * p[1] + m[8 + r] * p[2] + m[12 + r]);
const xformDir = (m, d) => [0, 1, 2].map(r => m[r] * d[0] + m[4 + r] * d[1] + m[8 + r] * d[2]);

export async function requestDevice() {
  if (!navigator.gpu) throw new Error('WebGPU is not available');
  const adapter = await navigator.gpu.requestAdapter();
  if (!adapter) throw new Error('no WebGPU adapter');
  return adapter.requestDevice();
}

export class X3DWebGPUView {
  /** Draws `browser` into colour targets of `format`; `render(view)` encodes one frame. */
  // options.clearColor: the colour without a Background (cpu_raster's 0.10 0.12 0.18).
  // options.fitCamera: frame the scene as cpu_raster does when no Viewpoint is bound.
  constructor(device, browser, format = 'rgba8unorm', options = {}) {
    this.device = device; this.browser = browser; this.format = format;
    this.options = { clearColor: [0.10, 0.12, 0.18], fitCamera: true, ...options };
    this.module = device.createShaderModule({ code: WGSL });
    this.frameBuf = device.createBuffer({ size: FRAME_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    this.frameLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: {} }] });
    this.itemLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { hasDynamicOffset: true, minBindingSize: ITEM_BYTES } }] });
    this.layout = device.createPipelineLayout({ bindGroupLayouts: [this.frameLayout, this.itemLayout] });
    this.frameGroup = device.createBindGroup({ layout: this.frameLayout, entries: [{ binding: 0, resource: { buffer: this.frameBuf } }] });
    this.pipelines = new Map(); this.meshes = new Map(); this.items = new Map();
    this.itemCap = 0; this._ensureItemBuffer(64);
  }

  destroy() {
    for (const g of this.meshes.values()) { g.vb.destroy(); g.ib?.destroy(); }
    this.meshes.clear(); this.items.clear(); this.itemBuf.destroy(); this.frameBuf.destroy();
  }

  _ensureItemBuffer(n) {
    if (n <= this.itemCap) return;
    this.itemCap = Math.max(n, this.itemCap * 2);
    this.itemBuf?.destroy();
    this.itemBuf = this.device.createBuffer({ size: this.itemCap * ITEM_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    this.itemGroup = this.device.createBindGroup({ layout: this.itemLayout, entries: [{ binding: 0, resource: { buffer: this.itemBuf, size: ITEM_BYTES } }] });
  }

  _pipeline(topology, solid, ccw, blend) {
    const key = `${topology}:${solid}:${ccw}:${blend}`;
    let p = this.pipelines.get(key);
    if (p) return p;
    const tris = topology === C.X3D_TRIANGLES;
    p = this.device.createRenderPipeline({
      layout: this.layout,
      vertex: { module: this.module, entryPoint: 'vs', buffers: [{ arrayStride: 44, attributes: [
        { shaderLocation: 0, offset: 0, format: 'float32x3' }, { shaderLocation: 1, offset: 12, format: 'float32x3' },
        { shaderLocation: 2, offset: 24, format: 'float32x4' }, { shaderLocation: 3, offset: 40, format: 'float32' }] }] },
      fragment: { module: this.module, entryPoint: 'fs', targets: [{ format: this.format, blend: blend ? {
        color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' },
        alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } : undefined }] },
      primitive: { topology: tris ? 'triangle-list' : topology === C.X3D_LINES ? 'line-list' : 'point-list',
        cullMode: tris && solid ? 'back' : 'none', frontFace: ccw ? 'ccw' : 'cw' },
      depthStencil: { format: 'depth32float', depthWriteEnabled: !blend, depthCompare: 'less' },
    });
    this.pipelines.set(key, p);
    return p;
  }

  // ---- feed ----
  _readMesh(id) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_mesh(br.session, id, out));
      const mp = b.u32(out), view = a.struct('x3d_mesh_data');
      try {
        br._check(b.fn.x3d_mesh_view(mp, view));
        const m = b.read('x3d_mesh_data', view), n = m.vertex_count;
        const f32 = (p, k) => p ? M.HEAPF32.subarray(p >> 2, (p >> 2) + n * k) : null;
        const P = f32(m.positions, 3), N = f32(m.normals, 3), Cc = f32(m.colors, 4), FD = f32(m.fog_depths, 1);
        const S = 11, v = new Float32Array(n * S);
        for (let i = 0; i < n; i++) {
          v.set(P.subarray(i * 3, i * 3 + 3), i * S);
          if (N) v.set(N.subarray(i * 3, i * 3 + 3), i * S + 3);
          if (Cc) v.set(Cc.subarray(i * 4, i * 4 + 4), i * S + 6); else v.fill(1, i * S + 6, i * S + 10);
          v[i * S + 10] = FD ? FD[i] : -1;
        }
        const idx = m.index_count ? M.HEAPU32.slice(m.indices >> 2, (m.indices >> 2) + m.index_count) : null;
        return { vertices: v, indices: idx, count: idx ? idx.length : n, topology: m.topology,
          ccw: !!m.ccw, solid: !!m.solid, hasNormals: !!N, hasColors: Cc ? (m.color_alpha ? 2 : 1) : 0 };
      } finally { b.fn.x3d_mesh_free(mp); }
    });
  }
  _itemLights(id) {
    const br = this.browser, b = br.b, M = br.M;
    return b.scoped(a => {
      const cnt = a.out(), buf = a.bytes(4 * 64);
      br._check(b.fn.x3d_session_item_lights(br.session, id, buf, 64, cnt));
      return Array.from(M.HEAPU32.subarray(buf >> 2, (buf >> 2) + Math.min(64, b.u32(cnt))));
    });
  }
  _mesh(id) {
    const key = this.browser.itemMeshKey(id);
    let g = this.meshes.get(key);
    if (!g) {
      const m = this._readMesh(id), d = this.device;
      const vb = d.createBuffer({ size: Math.max(16, m.vertices.byteLength), usage: GPUBufferUsage.VERTEX | GPUBufferUsage.COPY_DST });
      d.queue.writeBuffer(vb, 0, m.vertices);
      let ib = null;
      if (m.indices) { ib = d.createBuffer({ size: Math.max(16, m.indices.byteLength), usage: GPUBufferUsage.INDEX | GPUBufferUsage.COPY_DST });
        d.queue.writeBuffer(ib, 0, m.indices); }
      const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
      for (let i = 0; i < m.vertices.length; i += 11) for (let k = 0; k < 3; k++) {
        lo[k] = Math.min(lo[k], m.vertices[i + k]); hi[k] = Math.max(hi[k], m.vertices[i + k]); }
      g = { ...m, vertices: null, indices: null, vb, ib, lo, hi };
      this.meshes.set(key, g);
    }
    return g;
  }

  /** Pull the whole feed (snapshot) or the changes since the last call. */
  sync(full = false) {
    const br = this.browser, d = br.delta(full);
    if (full) this.items.clear();
    for (const id of d.removed) this.items.delete(id);
    const touched = new Set([...d.added, ...d.geometry, ...d.transform, ...d.material, ...d.skin]);
    if (d.lights) for (const id of this.items.keys()) touched.add(id);
    for (const id of touched) {
      const info = br.b.scoped(a => { const s = a.struct('x3d_item_info');
        br._check(br.b.fn.x3d_session_item_info(br.session, id, s)); return br.b.read('x3d_item_info', s); });
      if (info.kind !== C.X3D_ITEM_MESH || info.role !== C.X3D_ITEM_VISUAL) continue;
      this.items.set(id, { id, mesh: this._mesh(id), model: br.itemTransform(id), material: br.itemMaterial(id),
        lights: this._itemLights(id), localFog: info.local_fog,
        clipCount: Math.min(6, info.clip_plane_count), clipPlanes: Float32Array.from(info.clip_planes) });
    }
    if (d.camera || full) { this.camera = br.camera(); this.unbound = !br.viewpoints().some(v => v.bound); }
    if (d.lights || full) this.lights = br.lights();
    if (d.background || d.fog || full) {
      this.env = br.environment();
      this.localFogs = br.b.scoped(a => {
        const n = a.out(); br._check(br.b.fn.x3d_session_local_fog_count(br.session, n));
        const s = a.struct('x3d_local_fog_data'), list = [];
        for (let i = 0; i < br.b.u32(n); i++) { br._check(br.b.fn.x3d_session_local_fog(br.session, i, s)); list.push(br.b.read('x3d_local_fog_data', s)); }
        return list;
      });
    }
  }

  _projection(aspect) {
    const c = this.camera;
    let near = c.near_plane > 0 ? c.near_plane : 0.1, far = c.far_plane > near ? c.far_plane : 1000;
    const p = new Float32Array(16);
    if (c.ortho) {
      let [l, b, r, t] = c.ortho_extent;
      const cx = (l + r) / 2, cy = (b + t) / 2; let hw = (r - l) / 2, hh = (t - b) / 2;
      if (aspect > hw / hh) hw = hh * aspect; else hh = hw / aspect;
      p[0] = 1 / hw; p[5] = 1 / hh; p[12] = -cx / hw; p[13] = -cy / hh;
      p[10] = 1 / (near - far); p[14] = near / (near - far); p[15] = 1;
    } else {
      const f = 1 / Math.tan((c.field_of_view > 0 ? c.field_of_view : Math.PI / 4) / 2);
      p[0] = aspect >= 1 ? f / aspect : f; p[5] = aspect >= 1 ? f : f * aspect;
      p[10] = far / (near - far); p[11] = -1; p[14] = near * far / (near - far);
    }
    return p;
  }

  // examples/cpu_raster SceneRender: fitCamera(sceneWorldBounds, fov, (0.45, 0.35, 1), 1.25)
  // and fitClipPlanes, when no Viewpoint is bound (runtime/extract/CameraFit.hpp).
  _fittedCamera() {
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (const it of this.items.values()) {
      const { lo: a, hi: b } = it.mesh; if (!(a[0] <= b[0])) continue;
      for (let c = 0; c < 8; c++) {
        const p = xformPoint(it.model, [c & 1 ? b[0] : a[0], c & 2 ? b[1] : a[1], c & 4 ? b[2] : a[2]]);
        for (let k = 0; k < 3; k++) { lo[k] = Math.min(lo[k], p[k]); hi[k] = Math.max(hi[k], p[k]); }
      }
    }
    if (!(lo[0] <= hi[0])) return this.camera;
    const fov = this.camera.field_of_view > 0 && this.camera.field_of_view < Math.PI ? this.camera.field_of_view : 0.7854;
    const center = lo.map((v, k) => (v + hi[k]) / 2), size = lo.map((v, k) => hi[k] - v);
    const diag = Math.hypot(...size), radius = diag > 0 ? diag / 2 : 1;
    const distance = radius / Math.sin(Math.max(0.1, fov) / 2) * 1.25;
    const n = Math.hypot(0.45, 0.35, 1), dir = [0.45 / n, 0.35 / n, 1 / n];
    const eye = center.map((c, k) => c + dir[k] * distance);
    const norm = v => { const l = Math.hypot(...v); return v.map(x => x / l); };
    const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
    const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    const f = norm(center.map((c, k) => c - eye[k])), sv = norm(cross(f, [0, 1, 0])), u = cross(sv, f);
    const view = new Float32Array([sv[0], u[0], -f[0], 0, sv[1], u[1], -f[1], 0, sv[2], u[2], -f[2], 0,
      -dot(sv, eye), -dot(u, eye), dot(f, eye), 1]);
    const cam = { ...this.camera, view, field_of_view: fov };
    if (diag > 0) {
      const c = xformPoint(view, center);
      cam.far_plane = Math.max(diag * 100, Math.hypot(...c) + diag);
      cam.near_plane = diag * 0.001;
    }
    return cam;
  }

  _writeFrame(aspect) {
    if (this.options.fitCamera && this.unbound) this.camera = this._fittedCamera();
    const view = new Float32Array(this.camera.view), buf = new ArrayBuffer(FRAME_BYTES);
    const f = new Float32Array(buf), u = new Uint32Array(buf);
    f.set(view, 0); f.set(this._projection(aspect), 16);
    const e = this.env;
    const lights = this.lights.slice(0, MAX_LIGHTS);
    u[32] = lights.length; u[33] = e.headlight ? 1 : 0;
    const put = (slot, kind, dir, pos, color, ambient, radius, beam, cutoff, atten) => {
      const o = 36 + slot * (LIGHT_BYTES / 4);
      f.set(dir, o); f[o + 3] = kind; f.set(pos, o + 4); f[o + 7] = radius;
      f.set(color, o + 8); f[o + 11] = beam; f.set(ambient, o + 12); f[o + 15] = cutoff; f.set(atten, o + 16);
    };
    lights.forEach((l, i) => {
      const kind = l.type === C.X3D_LIGHT_DIRECTIONAL ? 0 : l.type === C.X3D_LIGHT_POINT ? 1 : 2;
      put(i, kind, xformDir(view, l.direction), xformPoint(view, l.location),
        l.color.map(c => c * l.intensity), l.color.map(c => c * l.ambient_intensity),
        l.radius, l.beam_width, l.cut_off_angle, l.attenuation);
    });
    put(MAX_LIGHTS, 0, [0, 0, -1], [0, 0, 0], [1, 1, 1], [0, 0, 0], 0, 0, 0, [1, 0, 0]);   // §23.4.4 headlight
    this.device.queue.writeBuffer(this.frameBuf, 0, buf);
    return view;
  }

  _writeItem(slot, it) {
    const buf = new ArrayBuffer(ITEM_BYTES), f = new Float32Array(buf), u = new Uint32Array(buf), m = it.material;
    f.set(it.model, 0); f.set(transpose(invert(it.model)), 16);
    const unlit = m.model === C.X3D_MATERIAL_UNLIT, phys = m.model === C.X3D_MATERIAL_PHYSICAL;
    f.set(phys ? m.baseColor : m.diffuse, 32); f[35] = 1 - m.transparency;
    f.set(m.emissive, 36); f[39] = phys ? 0 : m.ambientIntensity;
    f.set(phys ? [0, 0, 0] : m.specular, 40); f[43] = m.shininess;
    u[44] = unlit || it.mesh.topology !== C.X3D_TRIANGLES ? 1 : 0;
    u[45] = it.mesh.hasColors;
    let mask = 0; for (const li of it.lights) if (li < MAX_LIGHTS) mask |= 1 << li;
    u[46] = mask; u[47] = it.mesh.hasNormals ? 1 : 0;
    const fog = it.localFog >= 0 ? this.localFogs[it.localFog]
      : { color: this.env.fogColor, fog_type: this.env.fogType, visibility_range: this.env.fogVisibilityRange };
    if (fog && fog.visibility_range > 0) { f.set(fog.color, 48); f[51] = fog.fog_type === C.X3D_FOG_EXPONENTIAL ? 2 : 1; f[52] = fog.visibility_range; }
    u[53] = it.clipCount; f.set(it.clipPlanes.subarray(0, 4 * it.clipCount), 56);
    this.device.queue.writeBuffer(this.itemBuf, slot * ITEM_BYTES, buf);
  }

  _blended(m) {
    if (m.alphaMode === C.X3D_ALPHA_BLEND) return true;
    return m.alphaMode === C.X3D_ALPHA_AUTO && m.transparency > 0;
  }

  /** Encode one frame into `colorView` (and a matching depth view) of size w x h. */
  render(encoder, colorView, depthView, w, h) {
    const view = this._writeFrame(w / h), e = this.env;
    const sky = e.hasBackground && e.skyColor.length >= 3 ? e.skyColor.slice(0, 3) : this.options.clearColor;
    const items = [...this.items.values()];
    this._ensureItemBuffer(items.length);
    const opaque = [], blended = [];
    for (const it of items) (this._blended(it.material) ? blended : opaque).push(it);
    const depthOf = it => xformPoint(view, xformPoint(it.model, [0, 0, 0]))[2];
    blended.sort((a, b) => depthOf(a) - depthOf(b));            // far (more negative z) first
    const order = [...opaque, ...blended];
    order.forEach((it, i) => this._writeItem(i, it));
    const pass = encoder.beginRenderPass({
      colorAttachments: [{ view: colorView, loadOp: 'clear', storeOp: 'store', clearValue: { r: sky[0], g: sky[1], b: sky[2], a: 1 } }],
      depthStencilAttachment: { view: depthView, depthLoadOp: 'clear', depthStoreOp: 'store', depthClearValue: 1 } });
    pass.setBindGroup(0, this.frameGroup);
    order.forEach((it, i) => {
      const g = it.mesh;
      pass.setPipeline(this._pipeline(g.topology, g.solid, g.ccw, this._blended(it.material)));
      pass.setBindGroup(1, this.itemGroup, [i * ITEM_BYTES]);
      pass.setVertexBuffer(0, g.vb);
      if (g.ib) { pass.setIndexBuffer(g.ib, 'uint32'); pass.drawIndexed(g.count); } else pass.draw(g.count);
    });
    pass.end();
  }
}

/** Render the current feed into an offscreen w x h image; resolves to RGBA bytes, top row first. */
export async function renderToPixels(view, w, h) {
  const d = view.device;
  const color = d.createTexture({ size: [w, h], format: view.format, usage: GPUTextureUsage.RENDER_ATTACHMENT | GPUTextureUsage.COPY_SRC });
  const depth = d.createTexture({ size: [w, h], format: 'depth32float', usage: GPUTextureUsage.RENDER_ATTACHMENT });
  const row = Math.ceil(w * 4 / 256) * 256;
  const out = d.createBuffer({ size: row * h, usage: GPUBufferUsage.COPY_DST | GPUBufferUsage.MAP_READ });
  const enc = d.createCommandEncoder();
  view.render(enc, color.createView(), depth.createView(), w, h);
  enc.copyTextureToBuffer({ texture: color }, { buffer: out, bytesPerRow: row }, [w, h]);
  d.queue.submit([enc.finish()]);
  await out.mapAsync(GPUMapMode.READ);
  const src = new Uint8Array(out.getMappedRange()), px = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) px.set(src.subarray(y * row, y * row + w * 4), y * w * 4);
  out.unmap(); out.destroy(); color.destroy(); depth.destroy();
  return px;
}

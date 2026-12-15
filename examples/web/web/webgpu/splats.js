import { f32, mul32, pointCoord32, rowDot3 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';

// X3D 4.1 GaussianSplats (cpu_raster SplatRender.hpp, ADR-0116):
// one quad per sorted index, written back to front; the EWA projection, conic, 3-sigma radius
// and spherical-harmonic colour are evaluated here; depth tested, not written.
const SPLAT_BATCH = 4096;
const SPLAT_WGSL = /* wgsl */`
struct Frame { view : mat4x4f, proj : mat4x4f, counts : vec3u, splatDepth : u32, viewport : vec4f };
@group(0) @binding(0) var<uniform> F : Frame;
struct Shape { s0 : vec4f, s1 : vec2f, placement : u32, sh : u32 };
struct Placement { a0 : vec4f, a1 : vec4f, a2 : vec4f };
@group(1) @binding(0) var<storage, read> order : array<vec2u>;
@group(1) @binding(1) var<storage, read> centres : array<vec4f>;
@group(1) @binding(2) var<storage, read> shapes : array<Shape>;
@group(1) @binding(3) var<storage, read> placements : array<Placement>;
@group(1) @binding(4) var<storage, read> sh : array<f32>;
struct VOut { @builtin(position) pos : vec4f, @location(0) @interpolate(flat) centre : vec2f,
  @location(1) @interpolate(flat) conic : vec3f,
  @location(2) @interpolate(flat) color : vec4f };
fn srgb(c : f32) -> f32 { let x = clamp(c, 0.0, 1.0); return select(1.055 * pow(x, 1.0 / 2.4) - 0.055, 12.92 * x, x <= 0.0031308); }
@vertex fn vs(@builtin(vertex_index) vi : u32, @builtin(instance_index) ii : u32) -> VOut {
  var o : VOut; o.pos = vec4f(2.0, 2.0, 2.0, 1.0);
  let index = order[ii * ${SPLAT_BATCH}u + vi / 4u].y;
  let centre = centres[index];
  let w = F.viewport.x; let h = F.viewport.y;
  let t = (F.view * vec4f(centre.xyz, 1.0)).xyz;
  let z = -t.z;
  if (z <= 1e-4 || centre.w <= 0.0) { return o; }
  let clip = F.proj * vec4f(t, 1.0);
  if (clip.w <= 1e-6) { return o; }
  var ndc = clip.xyz / clip.w;
  if (F.splatDepth != 0u) { ndc.z = ndc.z * 0.5 + 0.5; }
  if (ndc.z < 0.0 || ndc.z > 1.0) { return o; }
  let sx = (ndc.x * 0.5 + 0.5) * w; let sy = (ndc.y * 0.5 + 0.5) * h;
  let V = mat3x3f(F.view[0].xyz, F.view[1].xyz, F.view[2].xyz);
  let sp = shapes[index];
  let Sw = mat3x3f(vec3f(sp.s0.x, sp.s0.y, sp.s0.z), vec3f(sp.s0.y, sp.s0.w, sp.s1.x), vec3f(sp.s0.z, sp.s1.x, sp.s1.y));
  let fx = F.proj[0][0] * w * 0.5; let fy = F.proj[1][1] * h * 0.5;
  let dw = -F.proj[2].w / (clip.w * clip.w); // zero for orthographic views
  let j0 = vec3f(fx / clip.w, 0.0, fx * t.x * dw) * V;
  let j1 = vec3f(0.0, fy / clip.w, fy * t.y * dw) * V;
  let xx = dot(j0, Sw * j0); let b = dot(j0, Sw * j1); let yy = dot(j1, Sw * j1);
  // Convolve once per pixel at either sample count, preserving projected mass.
  let area2 = xx * yy - b * b;
  let a = xx + 0.3; let c = yy + 0.3;
  let det = a * c - b * b;
  if (!(area2 > 0.0 && det > 0.0)) { return o; }
  let opacity = centre.w * sqrt(area2 / det);
  if (!(opacity >= 1.0 / 255.0)) { return o; }
  let mid = 0.5 * (a + c);
  let r = ceil(3.0 * sqrt(mid + sqrt(max(0.0, mid * mid - det))));
  if (sx + r < 0.0 || sx - r > w || sy + r < 0.0 || sy - r > h) { return o; }
  // SplatProjection: the view direction in the splats' local frame (normalised model columns).
  let eye = -(transpose(V) * F.view[3].xyz);
  let placement = placements[sp.placement];
  var dir = vec3f(dot(placement.a0.xyz, centre.xyz - eye), dot(placement.a1.xyz, centre.xyz - eye), dot(placement.a2.xyz, centre.xyz - eye));
  dir = select(vec3f(0.0, 0.0, -1.0), normalize(dir), length(dir) > 0.0);
  let x = dir.x; let y = dir.y; let zz = dir.z;
  var basis = array<f32, 16>();
  basis[0] = 0.2820947917738781;
  let deg = u32(placement.a0.w);
  if (deg >= 1u) { basis[1] = -0.4886025119029199 * y; basis[2] = 0.4886025119029199 * zz; basis[3] = -0.4886025119029199 * x; }
  if (deg >= 2u) { basis[4] = 1.092548430592079 * x * y; basis[5] = -1.092548430592079 * y * zz;
    basis[6] = 0.3153915652525200 * (2.0 * zz * zz - x * x - y * y); basis[7] = -1.092548430592079 * x * zz;
    basis[8] = 0.5462742152960395 * (x * x - y * y); }
  if (deg >= 3u) { basis[9] = -0.5900435899266435 * y * (3.0 * x * x - y * y); basis[10] = 2.890611442640554 * x * y * zz;
    basis[11] = -0.4570457994644657 * y * (4.0 * zz * zz - x * x - y * y);
    basis[12] = 0.3731763325901154 * zz * (2.0 * zz * zz - 3.0 * x * x - 3.0 * y * y);
    basis[13] = -0.4570457994644657 * x * (4.0 * zz * zz - x * x - y * y); basis[14] = 1.445305721320277 * zz * (x * x - y * y);
    basis[15] = -0.5900435899266435 * x * (x * x - 3.0 * y * y); }
  var rgb = vec3f(0.5);
  for (var k = 0u; k < (deg + 1u) * (deg + 1u); k++) {
    let i = sp.sh + 3u * k;
    rgb += basis[k] * vec3f(sh[i], sh[i+1u], sh[i+2u]);
  }
  rgb = min(max(rgb, vec3f(0.0)), vec3f(1.0));
  if (placement.a1.w > 0.0) { rgb = vec3f(srgb(rgb.x), srgb(rgb.y), srgb(rgb.z)); }
  // The quad spans pixels floor(s - r) .. ceil(s + r) inclusive.
  let corner = vec2f(f32(vi & 1u), f32((vi >> 1u) & 1u));
  let lo = floor(vec2f(sx, sy) - r); let hi = ceil(vec2f(sx, sy) + r) + 1.0;
  let px = mix(lo, hi, corner);
  o.pos = vec4f(px.x / w * 2.0 - 1.0, px.y / h * 2.0 - 1.0, ndc.z, 1.0);
  o.centre = vec2f(sx, sy);
  o.conic = vec3f(c / det, -b / det, a / det);
  // Match the reference's byte source-over inputs (no half-byte ties).
  o.color = vec4f(floor(rgb * 255.0 + vec3f(0.5)) / 255.0, opacity);
  return o;
}
// SplatRender.hpp gaussian: native exp can disagree at byte boundaries.
fn gaussian(power : f32) -> f32 {
  const ln2 = 0.69314718056f;
  let k = u32(0.5 - power / ln2);
  let r = power + f32(k) * ln2;
  var p = 1.0f / 5040.0;
  p = p * r + 1.0 / 720.0;
  p = p * r + 1.0 / 120.0;
  p = p * r + 1.0 / 24.0;
  p = p * r + 1.0 / 6.0;
  p = p * r + 0.5;
  p = p * r + 1.0;
  return (p * r + 1.0) / f32(1u << k);
}
@fragment fn fs(v : VOut) -> @location(0) vec4f {
  // Use the pixel centre directly, independent of quad interpolation.
  let pixel = v.pos.xy - F.viewport.zw;
  let d = vec2f(pixel.x, F.viewport.y - pixel.y) - v.centre;
  let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
  if (p > 0.0 || p < -4.5) { discard; }
  let a = min(0.99, v.color.a * gaussian(p));
  if (a < 1.0 / 255.0) { discard; }
  return vec4f(v.color.rgb, floor(a * 255.0 + 0.5) / 255.0);
}
`;

export { SPLAT_BATCH, SPLAT_WGSL };

// ADR-0117. The low n indices are authored leaves. A split between sorted
// positions k-1 and k owns index n+k-1, so the tree needs exactly 2n-1 slots.
function spreadBits(v) {
  v = (v | (v << 16)) & 0x030000ff;
  v = (v | (v << 8)) & 0x0300f00f;
  v = (v | (v << 4)) & 0x030c30c3;
  return (v | (v << 2)) & 0x09249249;
}

function area(c, i) {
  const x = c[i], y = c[i+3], z = c[i+5];
  return Math.sqrt(Math.max(0, x*y + x*z + y*z - c[i+1]**2 - c[i+2]**2 - c[i+4]**2));
}

// The same local, smoothed covariance as splatCovariance in SplatLod.hpp.
function leaf(s, i, c, r) {
  const ax = s.scales[3*i], ay = s.scales[3*i+1], az = s.scales[3*i+2];
  const pitch = Math.min(ax, ay, az), variance = f32(f32(f32(0.2) * pitch) * pitch);
  const smooth = a => f32(Math.sqrt(f32(f32(a * a) + variance)));
  const sx = smooth(ax), sy = smooth(ay), sz = smooth(az);
  const volume = pitch > 0 ? f32(f32(f32(ax/sx) * f32(ay/sy)) * f32(az/sz)) : 1;
  const x = s.rotations[4*i], y = s.rotations[4*i+1], z = s.rotations[4*i+2], w = s.rotations[4*i+3];
  const diag = (a, b) => f32(1 - 2*f32(f32(a*a) + f32(b*b)));
  const off = (a, b, d) => 2*f32(f32(a*b) + f32(w*d));
  r[0] = sx*diag(y,z); r[1] = sy*off(x,y,-z); r[2] = sz*off(x,z,y);
  r[3] = sx*off(x,y,z); r[4] = sy*diag(x,z); r[5] = sz*off(y,z,-x);
  r[6] = sx*off(x,z,-y); r[7] = sy*off(y,z,x); r[8] = sz*diag(x,y);
  let k = 6*i;
  for (let a = 0; a < 9; a += 3) for (let b = a; b < 9; b += 3)
    c[k++] = f32(f32(r[a]*r[b]) + f32(r[a+1]*r[b+1])) + f32(r[a+2]*r[b+2]);
  return f32(s.opacities[i] * volume);
}

function hierarchy(s, { lo, hi }) {
  const n = s.count, total = 2*n-1, stride = 3*s.per;
  if (total > 0xffffffff / Math.max(6, stride)) throw new RangeError('splat hierarchy too large');
  const child = new Uint32Array(2*(n-1)), size = new Uint32Array(total);
  const centres = new Float32Array(3*total), sh = new Float32Array(stride*total);
  const cov = new Float32Array(6*total), opacities = new Float32Array(total);
  const mass = new Float64Array(total), r = new Float32Array(9);
  const key = new Uint32Array(n), order = new Uint32Array(n);
  const extent = Math.max(...hi.map((x, j) => x-lo[j])) || 1;
  centres.set(s.centres); sh.set(s.sh);
  for (let i = 0; i < n; ++i) {
    for (let j = 0; j < 3; ++j) {
      const u = Math.min(1023, (centres[3*i+j]-lo[j])*1024 / extent);
      key[i] |= spreadBits(u | 0) << j;
    }
    order[i] = i;
    size[i] = 1;
    opacities[i] = leaf(s, i, cov, r);
    mass[i] = opacities[i] * area(cov, 6*i);
  }
  order.sort((a, b) => key[a] - key[b] || a - b);

  // Split at the highest differing Morton bit. Equal cells halve the
  // authored range, bounding recursion even for coincident centres.
  function build(begin, end) {
    if (end-begin === 1) return order[begin];
    const diff = key[order[begin]] ^ key[order[end-1]];
    let mid = (begin+end) >>> 1;
    if (diff) {
      const bit = 1 << (31-Math.clz32(diff));
      let l = begin, h = end-1;
      while (l+1 < h) {
        const k = (l+h) >>> 1;
        if (key[order[k]] & bit) h = k; else l = k;
      }
      mid = h;
    }
    const a = build(begin, mid), b = build(mid, end), i = n+mid-1;
    child[2*(mid-1)] = a; child[2*(mid-1)+1] = b;
    size[i] = end-begin;
    mass[i] = mass[a] + mass[b];
    const u = mass[i] > 0 ? mass[a]/mass[i] : 0.5, v = 1-u;
    let k = 0;
    for (let j = 0; j < 3; ++j) {
      centres[3*i+j] = u*centres[3*a+j] + v*centres[3*b+j];
      const d = centres[3*a+j] - centres[3*b+j];
      for (let l = j; l < 3; ++l, ++k)
        cov[6*i+k] = u*cov[6*a+k] + v*cov[6*b+k] + u*v*d*(centres[3*a+l] - centres[3*b+l]);
    }
    const projected = area(cov, 6*i);
    opacities[i] = projected > 0 ? mass[i]/projected : 0;
    for (let j = 0; j < stride; ++j) sh[stride*i+j] = u*sh[stride*a+j] + v*sh[stride*b+j];
    return i;
  }
  return { root: build(0, n), child, size, centres, cov, opacities, sh };
}

// A row of J V M on each side of the packed symmetric covariance.
function product(c, i, x, y, z, a, b, d) {
  return x*(c[i]*a + c[i+1]*b + c[i+2]*d) + y*(c[i+1]*a + c[i+3]*b + c[i+4]*d) +
    z*(c[i+2]*a + c[i+4]*b + c[i+5]*d);
}

function splitBudget(budget, count, left) {
  return Math.max(1, Math.min(budget-1, Math.floor(budget*left/count + 0.5)));
}

function selectSplats(it, view, proj, region, pixels, budget, old) {
  const s = it.splats;
  if (s.count <= 1 || !budget) return budget ? s : { ...s, count: 0 };
  const tree = s.tree ??= hierarchy(s, it.mesh);
  const { centres, cov, child, size } = tree, m = mul32(view, it.model);
  const fx = proj[0] * region.width * 0.5, fy = proj[5] * region.height * 0.5;
  // Translation does not affect an orthographic Jacobian. Both camera types
  // can reuse a cut while sorting independently for the current eye.
  const key = [pixels, budget, fx, fy, proj[11], proj[15], ...m.subarray(0, proj[11] ? 15 : 11)];
  if (old?.tree === tree && old.key?.every((x, i) => x === key[i])) return old;
  function small(i) {
    const w = proj[11]*pointCoord32(m, 2, centres, 3*i) + proj[15];
    if (!(w > 1e-6)) return false;
    const dw = -proj[11]/(w*w);
    const dx = fx*pointCoord32(m, 0, centres, 3*i)*dw, dy = fy*pointCoord32(m, 1, centres, 3*i)*dw;
    const x = fx/w*m[0] + dx*m[2], y = fx/w*m[4] + dx*m[6], z = fx/w*m[8] + dx*m[10];
    const a = fy/w*m[1] + dy*m[2], b = fy/w*m[5] + dy*m[6], d = fy/w*m[9] + dy*m[10];
    const xx = product(cov, 6*i, x,y,z, x,y,z), xy = product(cov, 6*i, x,y,z, a,b,d);
    const yy = product(cov, 6*i, a,b,d, a,b,d);
    return 2*(xx + yy + Math.sqrt((xx-yy)**2 + 4*xy*xy)) <= pixels*pixels;
  }
  const ids = [];
  function visit(i, limit) {
    if (i < s.count || limit === 1 || small(i)) { ids.push(i); return; }
    const k = 2*(i-s.count), a = child[k], b = child[k+1];
    const left = splitBudget(limit, size[i], size[a]);
    visit(a, left); visit(b, limit-left);
  }
  visit(tree.root, budget);
  // With no merges retain the original order, including all distance ties.
  if (ids.length === s.count) return s;
  if (old?.tree === tree && old.count === ids.length && ids.every((id, i) => old.ids[i] === id)) {
    old.key = key;
    return old;
  }
  return { count: ids.length, ids, key, tree, degree: s.degree, per: s.per, linear: s.linear };
}

function selectLayer(renderer, layer) {
  const { items, camera, region } = layer;
  const pixels = renderer.options.splatLod, budget = renderer.options.splatBudget ?? Number.MAX_SAFE_INTEGER;
  if (!pixels && renderer.options.splatBudget == null) return layer;
  const splats = items.filter(it => it.splats);
  if (!splats.length) return layer;
  const proj = renderer._projection.call({ camera }, f32(region.width/region.height));
  const view = new Float32Array(camera.view);
  // Cube faces have the same eye, but may need different cuts in one encoder.
  const target = layer.splatTarget == null ? undefined : `${layer.splatTarget}:${view.subarray(0, 11)}`;
  const previous = renderer.splatPool.get(target ?? layer.ordinal)?.items;
  let remaining = splats.reduce((n, it) => n + it.splats.count, 0);
  let available = Math.min(remaining, budget), j = 0;
  const selected = items.map(it => {
    if (!it.splats) return it;
    const count = it.splats.count, later = splats.length - j - 1;
    let limit = available;
    if (available <= later) limit = Math.min(1, available);
    else if (later) limit = Math.min(available-later, splitBudget(available, remaining, count));
    const cut = selectSplats(it, view, proj, region, pixels ?? 0, limit, previous?.[j]?.splats);
    remaining -= count;
    available = Math.min(remaining, available-cut.count);
    ++j;
    return cut === it.splats ? it : { ...it, splats: cut };
  });
  return { ...layer, items: selected, splatTarget: target };
}

// The frame planner sums counts before requesting a bind group. Stage a cut
// at the layer boundary, after camera fitting, without changing the feed used
// by subsequent views or the original bounds used by the camera.
function enableSplatLod(renderer) {
  const { splatLod = 0, splatBudget = Number.MAX_SAFE_INTEGER } = renderer.options;
  if (!Number.isFinite(splatLod) || splatLod < 0 || !Number.isSafeInteger(splatBudget) || splatBudget < 1)
    throw new RangeError('invalid splatLod or splatBudget');
  const draw = renderer._drawLayers;
  renderer.splatSources = new Map();
  renderer._drawLayers = function (encoder, layers, ...args) {
    const live = new Set(Array.from(this.items.values(), it => it.splats));
    for (const [key, source] of this.splatSources)
      if (!live.has(source.splats)) this.splatSources.delete(key);
    return draw.call(this, encoder, layers.map(l => selectLayer(this, l)), ...args);
  };
}

export const splatMethods = {
  // A GaussianSplats item in mesh order, before placement and projection.
  _readSplats(id, info) {
    const br = this.browser, b = br.b, M = br.M;
    const placement = { id, model: br.itemTransform(id), layer: info.layer, target: info.target,
      viewport: Array.from(info.viewport), tex: { texSlots: [] } };
    let key;
    if ((this.options.splatLod ?? 0) !== 0 || this.options.splatBudget != null) {
      if (!this.splatSources) enableSplatLod(this);
      key = br.itemMeshKey(id);
      const shared = this.splatSources.get(key);
      if (shared) return { ...placement, ...shared };
    }
    const centres = br.itemMesh(id).positions;
    const sp = b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_splats(br.session, id, out));
      const h = b.u32(out), s = a.struct('x3d_splat_data');
      try {
        br._check(b.fn.x3d_splats_view(h, s));
        const d = b.read('x3d_splat_data', s), n = d.count, per = (d.sh_degree + 1) ** 2;
        const f = (p, k) => p ? M.HEAPF32.slice(p >> 2, (p >> 2) + n * k) : new Float32Array(n * k);
        return { count: n, scales: f(d.scales, 3), rotations: f(d.rotations, 4), opacities: f(d.opacities, 1),
          degree: d.sh_degree, per, sh: f(d.sh, 3 * per), linear: !!d.linear_color };
      } finally { b.fn.x3d_splats_free(h); }
    });
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i < centres.length; i++) { lo[i % 3] = Math.min(lo[i % 3], centres[i]); hi[i % 3] = Math.max(hi[i % 3], centres[i]); }
    const source = { splats: { ...sp, centres }, mesh: { lo, hi } };
    if (key != null) this.splatSources.set(key, source);
    return { ...placement, ...source };
  },

  // Flatten one layer in placement and mesh order, including invisible splats.
  // Only the order buffer changes as the eye moves.
  _splatResources(encoder, items, count) {
    const device = this.device, buffers = [];
    const storage = (size, mappedAtCreation = false) => {
      const buf = device.createBuffer({ size, mappedAtCreation, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      buffers.push(buf);
      return buf;
    };
    const coefficients = items.reduce((n, { splats: s }) => n + s.count * 3 * s.per, 0);
    const sizes = [count * 16, count * 32, items.length * 48, coefficients * 4];
    if (sizes.some(n => n > device.limits.maxStorageBufferBindingSize)) throw new RangeError('splat data exceeds storage binding limit');
    const order = storage(count * 8);
    const [centres, shapes, placements, sh] = sizes.map(size => new Float32Array(storage(size, true).getMappedRange()));
    const ids = new Uint32Array(shapes.buffer);
    let k = 0, offset = 0;
    items.forEach(({ splats: s, model: m }, j) => {
      for (let c = 0; c < 3; c++) {
        const a = 4 * c, len = Math.hypot(m[a], m[a+1], m[a+2]);
        for (let r = 0; r < 3; r++) placements[12*j + a+r] = len > 0 ? m[a+r] / len : 0;
      }
      placements[12*j+3] = s.degree;
      placements[12*j+7] = s.linear ? 1 : 0;
      if (!s.count) return;
      if (s.ids) {
        const t = s.tree, stride = 3*s.per;
        for (const i of s.ids) {
          let q = k*8;
          for (let r = 0; r < 3; ++r) {
            centres[k*4+r] = pointCoord32(m, r, t.centres, 3*i);
            for (let l = r; l < 3; ++l)
              shapes[q++] = product(t.cov, 6*i, m[r],m[4+r],m[8+r], m[l],m[4+l],m[8+l]);
          }
          centres[k*4+3] = t.opacities[i];
          ids[q++] = j; ids[q] = offset;
          for (let l = 0; l < stride; ++l) sh[offset++] = t.sh[stride*i+l];
          ++k;
        }
        return;
      }
      sh.set(s.sh, offset);
      for (let i = 0; i < s.count; i++, k++) {
        for (let r = 0; r < 3; r++) centres[k*4+r] = rowDot3(m, r, s.centres, 3*i) + m[12+r];
        // Smooth in the capture frame before placement. Store the volume
        // compensation with opacity so camera motion only changes the 2D filter.
        const ax = s.scales[3*i], ay = s.scales[3*i+1], az = s.scales[3*i+2];
        const pitch = Math.min(ax, ay, az), variance = f32(f32(f32(0.2) * pitch) * pitch);
        const smooth = a => f32(Math.sqrt(f32(f32(a * a) + variance)));
        const sx = smooth(ax), sy = smooth(ay), sz = smooth(az);
        const volume = pitch > 0 ? f32(f32(f32(ax/sx) * f32(ay/sy)) * f32(az/sz)) : 1;
        centres[k*4+3] = s.opacities[i] * volume;
        // World covariance M R S' S'^T R^T M^T.
        const x = s.rotations[4*i], y = s.rotations[4*i+1], z = s.rotations[4*i+2], q = s.rotations[4*i+3];
        const R = [[sx * (1 - 2 * (y * y + z * z)), sy * 2 * (x * y - q * z), sz * 2 * (x * z + q * y)],
          [sx * 2 * (x * y + q * z), sy * (1 - 2 * (x * x + z * z)), sz * 2 * (y * z - q * x)],
          [sx * 2 * (x * z - q * y), sy * 2 * (y * z + q * x), sz * (1 - 2 * (x * x + y * y))]];
        const MR = [0, 1, 2].map(r => [0, 1, 2].map(c => m[r] * R[0][c] + m[4+r] * R[1][c] + m[8+r] * R[2][c]));
        const dt = (a, b) => MR[a][0] * MR[b][0] + MR[a][1] * MR[b][1] + MR[a][2] * MR[b][2];
        shapes.set([dt(0, 0), dt(0, 1), dt(0, 2), dt(1, 1), dt(1, 2), dt(2, 2)], k*8);
        ids[k*8+6] = j; ids[k*8+7] = offset + i * 3 * s.per;
      }
      offset += s.sh.length;
    });
    const group = device.createBindGroup({ layout: this.shared.splatLayout,
      entries: buffers.map((buffer, binding) => ({ binding, resource: { buffer } })) });
    const limits = device.limits;
    const compute = this.options.splatSort !== 'cpu' && device.createComputePipeline && encoder.beginComputePass &&
      limits.maxComputeInvocationsPerWorkgroup >= 256 && limits.maxComputeWorkgroupSizeX >= 256 &&
      limits.maxComputeWorkgroupStorageSize >= 4096 && limits.maxStorageBuffersPerShaderStage >= 7 &&
      limits.maxComputeWorkgroupsPerDimension >= Math.ceil(count / 256);
    const cpu = compute ? null : centres.slice();
    for (const b of buffers.slice(1)) b.unmap();
    let sort;
    if (compute) {
      this.shared.splatSort ??= splatSortPipelines(device);
      sort = gpuSplatSort(device, this.shared.splatSort, count, buffers, storage);
    } else {
      const pairs = new Uint32Array(count * 2);
      sort = (encoder, eye) => {
        cpuSplatOrder(cpu, eye, pairs);
        device.queue.writeBuffer(order, 0, pairs);
      };
    }
    return { group, sort, items: items.map(({ splats, model }) => ({ splats, model })),
      destroy() { for (const b of buffers) b.destroy(); } };
  },

  _splatGroup(encoder, slot, items, count, view) {
    if (!this.splatQuads) {
      // Batch consecutive quads, keeping the same diagonal and primitive order.
      this.splatQuads = this.device.createBuffer({ size: SPLAT_BATCH * 12, usage: GPUBufferUsage.INDEX, mappedAtCreation: true });
      const indices = new Uint16Array(this.splatQuads.getMappedRange());
      for (let i = 0; i < SPLAT_BATCH; i++) indices.set([4*i, 4*i+1, 4*i+2, 4*i+2, 4*i+1, 4*i+3], i*6);
      this.splatQuads.unmap();
    }
    let r = this.splatPool.get(slot);
    if (!r || r.items.length !== items.length || items.some((it, i) =>
        it.splats !== r.items[i].splats || it.model !== r.items[i].model)) {
      r?.destroy();
      this.splatPool.delete(slot);
      r = this._splatResources(encoder, items, count);
      this.splatPool.set(slot, r);
    }
    const eye = splatEye(view);
    if (!r.eye || eye.some((x, i) => x !== r.eye[i])) {
      r.sort(encoder, eye);
      r.eye = eye;
    }
    return r.group;
  }
};

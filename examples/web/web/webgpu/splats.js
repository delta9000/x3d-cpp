import { FULLSCREEN_VS } from './background.js';
import { f32, rowDot3 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';

// The sorted quads mark the tiles they cover. One bit per sorted index lets
// the composite shader visit each tile's splats in order without requiring
// float32-blendable, or rounding the accumulator to the attachment format.
const SPLAT_BATCH = 4096;
const SPLAT_COMMON = /* wgsl */`
struct Frame { view : mat4x4f, proj : mat4x4f, grid : vec2u, tileSize : u32, splatDepth : u32, viewport : vec4f };
@group(0) @binding(0) var<uniform> F : Frame;
struct Projected { centre : vec2f, depth : f32, conic : vec3f, color : vec4f };
fn decode(c : vec3f) -> vec3f {
  return select(pow((c + 0.055) / 1.055, vec3f(2.4)), c / 12.92, c <= vec3f(0.04045));
}
// Each tile starts with one summary bit per nonempty 32-splat word.
fn tileBase(tile : vec2u, words : u32) -> u32 {
  return (tile.y * F.grid.x + tile.x) * (words + (words + 31u) / 32u);
}
`;

export const SPLAT_WGSL = SPLAT_COMMON + /* wgsl */`
struct Shape { s0 : vec4f, s1 : vec2f, placement : u32, sh : u32 };
struct Placement { a0 : vec4f, a1 : vec4f, a2 : vec4f };
@group(1) @binding(0) var<storage, read> order : array<vec2u>;
@group(1) @binding(1) var<storage, read> centres : array<vec4f>;
@group(1) @binding(2) var<storage, read> shapes : array<Shape>;
@group(1) @binding(3) var<storage, read> placements : array<Placement>;
@group(1) @binding(4) var<storage, read> sh : array<f32>;
@group(2) @binding(0) var<storage, read_write> projected : array<Projected>;
@group(2) @binding(1) var<storage, read_write> masks : array<atomic<u32>>;
struct VOut { @builtin(position) pos : vec4f, @location(0) @interpolate(flat) centre : vec2f,
  @location(1) @interpolate(flat) conic : vec3f,
  @location(2) @interpolate(flat) color : vec4f,
  @location(3) @interpolate(flat) depth : f32,
  @location(4) @interpolate(flat) rank : u32,
  @location(5) @interpolate(flat) first : vec2u };
@vertex fn vs(@builtin(vertex_index) vi : u32, @builtin(instance_index) ii : u32) -> VOut {
  var o : VOut; o.pos = vec4f(2.0, 2.0, 2.0, 1.0);
  o.rank = ii * ${SPLAT_BATCH}u + vi / 4u;
  let index = order[o.rank].y;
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
  if (placement.a1.w == 0.0) { rgb = decode(rgb); }
  // Rasterise one pixel per tile. Bounds use the same inclusive pixel
  // rectangle as SplatRender.hpp, in bottom-up viewport coordinates.
  let centrePx = vec2f(sx, sy);
  let lo = max(vec2f(0.0), floor(centrePx - r));
  let hi = min(F.viewport.xy - 1.0, ceil(centrePx + r));
  let tile = f32(F.tileSize);
  let corner = vec2f(f32(vi & 1u), f32((vi >> 1u) & 1u));
  let p = mix(floor(lo / tile), floor(hi / tile) + 1.0, corner);
  o.pos = vec4f((p / vec2f(F.grid)) * vec2f(2.0, -2.0) + vec2f(-1.0, 1.0), 0.0, 1.0);
  o.first = vec2u(lo / tile);
  o.centre = centrePx;
  o.depth = ndc.z;
  o.conic = vec3f(c / det, -b / det, a / det);
  o.color = vec4f(rgb, opacity);
  return o;
}
@fragment fn fs(v : VOut, @builtin(sample_mask) coverage : u32) {
  // On the diagonal of an MSAA quad only one triangle owns sample 0.
  if ((coverage & 1u) == 0u) { return; }
  let tile = vec2u(v.pos.xy);
  if (all(tile == v.first)) {
    projected[v.rank] = Projected(v.centre, v.depth, v.conic, v.color);
  }
  let words = (arrayLength(&projected) + 31u) / 32u;
  let base = tileBase(tile, words);
  let word = v.rank / 32u;
  atomicOr(&masks[base + word / 32u], 1u << (word % 32u));
  atomicOr(&masks[base + (words + 31u) / 32u + word], 1u << (v.rank % 32u));
}
`;

function compositeWGSL(samples) {
  const ms = samples === 4;
  return FULLSCREEN_VS + SPLAT_COMMON + /* wgsl */`
@group(0) @binding(1) var<storage, read> projected : array<Projected>;
@group(0) @binding(2) var<storage, read> masks : array<u32>;
@group(0) @binding(3) var scene : ${ms ? 'texture_multisampled_2d' : 'texture_2d'}<f32>;
@group(0) @binding(4) var depths : ${ms ? 'texture_depth_multisampled_2d' : 'texture_depth_2d'};
fn encode(c : vec3f) -> vec3f {
  let hi = 1.055 * pow(clamp(c, vec3f(0.0), vec3f(1.0)), vec3f(1.0 / 2.4)) - 0.055;
  return select(hi, c * 12.92, c < vec3f(0.0031308));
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
@fragment fn fs(@builtin(position) pos : vec4f${ms ? ', @builtin(sample_index) sample : u32' : ''}) -> @location(0) vec4f {
  let xy = vec2i(pos.xy);
  let k = ${ms ? 'i32(sample)' : '0'};
  let dst = textureLoad(scene, xy, k);
  let local = vec2f(xy) + 0.5 - F.viewport.zw;
  if (any(local < vec2f(0.0)) || any(local >= F.viewport.xy)) { return dst; }
  let pixel = vec2f(local.x, F.viewport.y - local.y);
  let depth = textureLoad(depths, xy, k);
  let words = (arrayLength(&projected) + 31u) / 32u;
  let groups = (words + 31u) / 32u;
  let base = tileBase(vec2u(pixel) / F.tileSize, words);
  var linear = vec4f(0.0);
  for (var i = 0u; i < groups; i++) {
    for (var block = masks[base + i]; block != 0u; block &= block - 1u) {
      let word = i * 32u + firstTrailingBit(block);
      for (var bits = masks[base + groups + word]; bits != 0u; bits &= bits - 1u) {
        let v = projected[word * 32u + firstTrailingBit(bits)];
        if (!(v.depth < depth)) { continue; }
        let d = pixel - v.centre;
        let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
        if (p > 0.0 || p < -4.5) { continue; }
        let a = min(0.99, v.color.a * gaussian(p));
        if (a < 1.0 / 255.0) { continue; }
        linear = vec4f(v.color.rgb * a, a) + linear * (1.0 - a);
      }
    }
  }
  if (linear.a == 0.0) { return dst; }
  let out = linear + vec4f(decode(dst.rgb), dst.a) * (1.0 - linear.a);
  return floor(vec4f(encode(out.rgb), out.a) * 255.0 + 0.5) / 255.0;
}
`;
}

export const splatMethods = {
  _splatPipelines(format, n) {
    const d = this.device, shared = this.shared;
    const pipelines = shared.linearSplats ??= new Map();
    const key = `${format}:${n}`;
    if (pipelines.has(key)) return pipelines.get(key);
    const layout = shared.tileLayout ??= d.createBindGroupLayout({ entries: [0, 1].map(binding =>
      ({ binding, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'storage' } })) });
    const tiles = shared.tileModule ??= d.createShaderModule({ label: 'splat', code: SPLAT_WGSL });
    const output = d.createShaderModule({ label: `splat-composite-${n}`, code: compositeWGSL(n) });
    const bin = d.createRenderPipeline({ multisample: { count: n },
      layout: d.createPipelineLayout({ bindGroupLayouts: [shared.frameLayout, shared.splatLayout, layout] }),
      vertex: { module: tiles, entryPoint: 'vs' },
      fragment: { module: tiles, entryPoint: 'fs', targets: [{ format, writeMask: 0 }] },
      depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'always' } });
    const composite = d.createRenderPipeline({ multisample: { count: n }, layout: 'auto',
      vertex: { module: output, entryPoint: 'vs' },
      fragment: { module: output, entryPoint: 'fs', targets: [{ format }] } });
    pipelines.set(key, { bin, composite });
    return pipelines.get(key);
  },

  _splatTiles(count, region) {
    const d = this.device;
    const words = Math.ceil(count / 32), stride = 4 * (words + Math.ceil(words / 32));
    const limit = Math.min(d.limits.maxStorageBufferBindingSize, d.limits.maxBufferSize);
    if (count * 48 > limit) throw new RangeError('projected splats exceed storage binding limit');
    // A larger tile costs more candidate tests but bounds the bitmap even
    // for a dense point cloud at a large resolution.
    let side = 8;
    while (Math.ceil(region.width / side) * Math.ceil(region.height / side) * stride > Math.min(limit, 64 << 20))
      side *= 2;
    const cols = Math.ceil(region.width / side), rows = Math.ceil(region.height / side);
    const storage = size => {
      const buffer = d.createBuffer({ size, usage: GPUBufferUsage.STORAGE });
      this.frameResources.push(buffer);
      return { buffer };
    };
    const buffers = [storage(count * 48), storage(cols * rows * stride)];
    const group = d.createBindGroup({ layout: this.shared.tileLayout,
      entries: buffers.map((resource, binding) => ({ binding, resource })) });
    return { grid: [cols, rows, side], buffers, group };
  },

  _binSplats(pass, s) {
    const [cols, rows] = s.tiles.grid;
    pass.setViewport(0, 0, cols, rows, 0, 1);
    pass.setScissorRect(0, 0, cols, rows);
    pass.setPipeline(s.bin);
    pass.setBindGroup(0, s.frame); pass.setBindGroup(1, s.group); pass.setBindGroup(2, s.tiles.group);
    pass.setIndexBuffer(this.splatQuads, 'uint16');
    const batches = Math.floor(s.count / SPLAT_BATCH), tail = s.count % SPLAT_BATCH;
    if (batches) pass.drawIndexed(6 * SPLAT_BATCH, batches);
    if (tail) pass.drawIndexed(6 * tail, 1, 0, 0, batches);
  },

  _compositeSplats(encoder, s, scene, depth, view, resolveTarget) {
    const pass = encoder.beginRenderPass({ colorAttachments: [{ view, resolveTarget, loadOp: 'clear', storeOp: 'store' }] });
    pass.setPipeline(s.composite);
    const inputs = [{ buffer: s.fb }, ...s.tiles.buffers, scene, depth];
    pass.setBindGroup(0, this.device.createBindGroup({ layout: s.composite.getBindGroupLayout(0),
      entries: inputs.map((resource, binding) => ({ binding, resource })) }));
    pass.draw(3);
    pass.end();
  },

  // A GaussianSplats item in mesh order, before placement and projection.
  _readSplats(id, info) {
    const br = this.browser, b = br.b, M = br.M;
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
    return { id, splats: { ...sp, centres }, mesh: { lo, hi }, model: br.itemTransform(id), layer: info.layer, target: info.target,
      viewport: Array.from(info.viewport), tex: { texSlots: [] } };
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
    const coefficients = items.reduce((n, it) => n + it.splats.sh.length, 0);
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

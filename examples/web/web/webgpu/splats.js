import { f32, rowDot3 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';

// Project in sorted order. Each bit in a tile marks one candidate in that
// order, so overlapping ellipses never race to update a colour sample.
const projected = `
struct Frame { view : mat4x4f, proj : mat4x4f, counts : vec4u, viewport : vec4f };
@group(0) @binding(0) var<uniform> F : Frame;
struct Splat { centre : vec2f, depth : f32, radius : f32, conic : vec3f, color : vec4f };
fn linear(c : vec3f) -> vec3f {
  // x^2.4 = x² fifthRoot(x²). Refine the native pow estimate once
  // because its error can move a final sRGB byte across a half step.
  let x = (c + 0.055) / 1.055;
  let y = pow(x, vec3f(0.4));
  let root = y + (x * x / (y * y * y * y) - y) * 0.2;
  return select(x * x * root, c / 12.92, c <= vec3f(0.04045));
}
fn tileBase(xy : vec2u, count : u32) -> u32 {
  let tile = xy / F.counts.w;
  let columns = (u32(F.viewport.x) + F.counts.w - 1u) / F.counts.w;
  return (tile.y * columns + tile.x) * ((count + 31u) / 32u);
}
`;

export const SPLAT_WGSL = /* wgsl */`${projected}
struct Shape { s0 : vec4f, s1 : vec2f, placement : u32, sh : u32 };
struct Placement { a0 : vec4f, a1 : vec4f, a2 : vec4f };
@group(0) @binding(1) var<storage, read> order : array<vec2u>;
@group(0) @binding(2) var<storage, read> centres : array<vec4f>;
@group(0) @binding(3) var<storage, read> shapes : array<Shape>;
@group(0) @binding(4) var<storage, read> placements : array<Placement>;
@group(0) @binding(5) var<storage, read> sh : array<f32>;
@group(0) @binding(6) var<storage, read_write> output : array<Splat>;
@group(0) @binding(7) var<storage, read_write> masks : array<atomic<u32>>;
@compute @workgroup_size(64)
fn project(@builtin(global_invocation_id) id : vec3u) {
  let i = id.x + id.y * 65535u * 64u;
  if (i >= arrayLength(&order)) { return; }
  let index = order[i].y;
  let centre = centres[index];
  let w = F.viewport.x; let h = F.viewport.y;
  let t = (F.view * vec4f(centre.xyz, 1.0)).xyz;
  let z = -t.z;
  if (z <= 0.0 || centre.w <= 0.0) { return; }
  let clip = F.proj * vec4f(t, 1.0);
  if (clip.w <= 0.0) { return; }
  // Use the same rounded reciprocal as the triangle's per-sample test.
  let ndc = vec3f(clip.xy / clip.w, clip.z * (1.0 / clip.w));
  if (!(ndc.z > 0.0 && ndc.z <= 1.0)) { return; }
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
  if (!(area2 > 0.0 && det > 0.0)) { return; }
  let opacity = centre.w * sqrt(area2 / det);
  if (!(opacity >= 1.0 / 255.0)) { return; }
  let mid = 0.5 * (a + c);
  let r = ceil(3.0 * sqrt(mid + sqrt(max(0.0, mid * mid - det))));
  if (sx + r < 0.0 || sx - r > w || sy + r < 0.0 || sy - r > h) { return; }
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
  if (placement.a1.w == 0.0) { rgb = linear(rgb); }
  output[i] = Splat(vec2f(sx, sy), ndc.z, r, vec3f(c / det, -b / det, a / det), vec4f(rgb, opacity));
  let lo = vec2u(max(vec2f(0), vec2f(sx, sy) - r)) / F.counts.w;
  let hi = vec2u(min(vec2f(w, h) - 1.0, vec2f(sx, sy) + r)) / F.counts.w;
  for (var y = lo.y; y <= hi.y; y++) {
    for (var x = lo.x; x <= hi.x; x++) {
      let base = tileBase(vec2u(x,y) * F.counts.w, arrayLength(&order));
      atomicOr(&masks[base + i / 32u], 1u << (i % 32u));
    }
  }
}
`;

function compositeShader(msaa) {
  const sample = msaa ? 'multisampled_' : '';
  return /* wgsl */`${projected}
@group(0) @binding(1) var<storage, read> splats : array<Splat>;
@group(0) @binding(2) var<storage, read> masks : array<u32>;
@group(0) @binding(3) var scene : texture_${sample}2d<f32>;
@group(0) @binding(4) var depths : texture_depth_${sample}2d;
@vertex fn vs(@builtin(vertex_index) i : u32) -> @builtin(position) vec4f {
  return vec4f(vec2f(f32((i << 1u) & 2u), f32(i & 2u)) * 2.0 - 1.0, 0.0, 1.0);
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
@fragment fn fs(@builtin(position) pos : vec4f${msaa ? ', @builtin(sample_index) k : u32' : ''}) -> @location(0) vec4f {
  let coord = vec2i(pos.xy);
  let bg = textureLoad(scene, coord, ${msaa ? 'k' : '0'});
  let xy = floor(pos.xy) + 0.5 - F.viewport.zw;
  let pixel = vec2f(xy.x, F.viewport.y - xy.y);
  if (any(pixel < vec2f(0)) || any(pixel >= F.viewport.xy)) { return bg; }
  let depth = textureLoad(depths, coord, ${msaa ? 'k' : '0'});
  var dst = vec4f(linear(bg.rgb), bg.a);
  let count = arrayLength(&splats);
  let base = tileBase(vec2u(pixel), count);
  for (var j = 0u; j < (count + 31u) / 32u; j++) {
    var bits = masks[base + j];
    while (bits != 0u) {
      let v = splats[32u * j + firstTrailingBit(bits)];
      bits &= bits - 1u;
      let d = pixel - v.centre;
      if (v.depth <= depth || any(abs(d) > vec2f(v.radius))) { continue; }
      let p = -0.5 * (v.conic.x * d.x * d.x + 2.0 * v.conic.y * d.x * d.y + v.conic.z * d.y * d.y);
      if (p > 0.0 || p < -4.5) { continue; }
      let a = min(0.99, v.color.a * gaussian(p));
      if (a >= 1.0 / 255.0) { dst = vec4f(v.color.rgb, 1) * a + dst * (1.0 - a); }
    }
  }
  let rgb = select(1.055 * pow(dst.rgb, vec3f(1.0 / 2.4)) - 0.055, 12.92 * dst.rgb, dst.rgb < vec3f(0.0031308));
  return floor(vec4f(rgb, dst.a) * 255.0 + 0.5) / 255.0;
}
`;
}

export const splatMethods = {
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
    const inputs = buffers.slice();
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
    return { inputs, sort, items: items.map(({ splats, model }) => ({ splats, model })),
      destroy() { for (const b of buffers) b.destroy(); } };
  },

  _splatGroup(encoder, slot, items, count, view) {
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
    return r.inputs;
  },

  _compositeSplats(encoder, step, scene, depth, target, resolve, format, n) {
    const device = this.device, { inputs, frame, count, tile } = step.splats;
    const project = this.shared.projectSplats ??= device.createComputePipeline({ layout: 'auto',
      compute: { module: device.createShaderModule({ label: 'splat-project', code: SPLAT_WGSL }), entryPoint: 'project' } });
    const scratch = size => {
      if (size > device.limits.maxStorageBufferBindingSize) throw new RangeError('splat projection exceeds storage binding limit');
      const buffer = device.createBuffer({ size, usage: GPUBufferUsage.STORAGE });
      this.frameResources.push(buffer);
      return buffer;
    };
    const projected = scratch(count * 48);
    const masks = scratch(4 * Math.ceil(count / 32) * Math.ceil(step.region.width / tile) * Math.ceil(step.region.height / tile));
    const bind = (pipeline, buffers, views = []) => device.createBindGroup({ layout: pipeline.getBindGroupLayout(0),
      entries: [...buffers.map(buffer => ({ buffer })), ...views].map((resource, binding) => ({ binding, resource })) });
    const compute = encoder.beginComputePass();
    compute.setPipeline(project);
    compute.setBindGroup(0, bind(project, [frame, ...inputs, projected, masks]));
    const groups = Math.ceil(count / 64);
    compute.dispatchWorkgroups(Math.min(groups, 65535), Math.ceil(groups / 65535));
    compute.end();

    const key = `linear:${format}:${n}`;
    let pipeline = this.shared.splatPipelines.get(key);
    if (!pipeline) {
      const module = device.createShaderModule({ label: 'splat-composite', code: compositeShader(n > 1) });
      pipeline = device.createRenderPipeline({ layout: 'auto', multisample: { count: n },
        vertex: { module, entryPoint: 'vs' }, fragment: { module, entryPoint: 'fs', targets: [{ format }] } });
      this.shared.splatPipelines.set(key, pipeline);
    }
    const pass = encoder.beginRenderPass({ colorAttachments: [{ view: target, resolveTarget: resolve,
      loadOp: 'clear', storeOp: 'store' }] });
    pass.setPipeline(pipeline);
    pass.setBindGroup(0, bind(pipeline, [frame, projected, masks], [scene, depth]));
    pass.draw(3);
    pass.end();
  }
};

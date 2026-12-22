import { SHADERS } from './shaders.js';
import { f32, rowDot3, pointCoord32 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';

// ADR-0121. Keep the hierarchy on the immutable feed, independent of placement.
function spread(x) {
  x = (x | x << 16) & 0x030000ff;
  x = (x | x << 8) & 0x0300f00f;
  x = (x | x << 4) & 0x030c30c3;
  return (x | x << 2) & 0x09249249;
}

// Mirror principalAxes in SplatLod.hpp. Rotate in xy, yz, zx order.
function principalAxes(c, scales, rotations, index) {
  const q = [0, 0, 0, 1];
  for (let sweep = 0; sweep < 6; sweep++) {
    let changed = false;
    for (let i = 0; i < 3; i++) {
      const j = (i+1)%3, k = (i+2)%3, off = c[3*i+j];
      if (Math.abs(off) <= 1e-15*Math.sqrt(Math.abs(c[4*i]*c[4*j]))) continue;
      changed = true;
      const d = (c[4*i]-c[4*j])/(2*off);
      const t = (d < 0 ? -1 : 1)/(Math.abs(d)+Math.sqrt(1+d*d));
      const cos = 1/Math.sqrt(1+t*t), sin = t*cos;
      c[4*i] += t*off;
      c[4*j] -= t*off;
      c[3*i+j] = c[3*j+i] = 0;
      const a = c[3*i+k], b = c[3*j+k];
      c[3*i+k] = c[3*k+i] = cos*a + sin*b;
      c[3*j+k] = c[3*k+j] = cos*b - sin*a;
      const u = Math.sqrt((1+cos)/2), v = sin/(2*u);
      const x = q[i], z = q[k];
      q[i] = u*x + v*q[j];
      q[j] = u*q[j] - v*x;
      q[k] = u*z + v*q[3];
      q[3] = u*q[3] - v*z;
    }
    if (!changed) break;
  }
  for (let i = 0; i < 3; i++) scales[3*index+i] = Math.sqrt(Math.max(0,c[4*i]));
  rotations.set(q,4*index);
}

// Independent views copy the same browser item out of Wasm. IDs can be
// reused, so verify the payload before sharing a live tree across copies.
const browserTrees = new WeakMap();
function prepareTree(view, item) {
  const s = item.splats;
  if (s.tree || !s.count) return;
  let trees = browserTrees.get(view.browser);
  if (!trees) browserTrees.set(view.browser, trees = new Map());
  const old = trees.get(item.id)?.deref();
  if (old && old.linear === s.linear && old.degree === s.degree && old.count === s.count &&
      ['centres','scales','rotations','opacities','sh'].every(key =>
        s[key].every((x,i) => x === old[key][i]))) {
    item.splats = old;
    return;
  }
  const start = performance.now();
  s.tree = splatTree(item);
  view.splatBuildMs = (view.splatBuildMs ?? 0) + performance.now() - start;
  trees.set(item.id, new WeakRef(s));
}

function splatTree({ splats: s, mesh: { lo, hi } }) {
  const n = s.count, stride = 3 * s.per;
  const leaves = new Uint32Array(n), keys = new Uint32Array(n);
  const key = (x, k) => hi[k] > lo[k] ? spread((x-lo[k])*1023/(hi[k]-lo[k])) : 0;
  for (let i = 0; i < n; i++) {
    leaves[i] = i;
    keys[i] = key(s.centres[3*i], 0) | key(s.centres[3*i+1], 1) << 1 | key(s.centres[3*i+2], 2) << 2;
  }
  leaves.sort((a, b) => keys[a]-keys[b] || a-b);
  const p = new Float32Array(6*n), v = new Float64Array(2*n), mass = new Float64Array(2*n);
  const sh = new Float32Array(s.sh.length);
  const cov = new Float64Array(18*n), opacity = new Float64Array(n);
  const area = i => {
    const o = 9*i;
    const xy = cov[o]*cov[o+4]-cov[o+1]*cov[o+1];
    const yz = cov[o+4]*cov[o+8]-cov[o+5]*cov[o+5];
    const zx = cov[o+8]*cov[o]-cov[o+2]*cov[o+2];
    return Math.sqrt(Math.max(0,(xy+yz+zx)/3));
  };
  for (let i = n; i < 2*n; i++) {
    const j = leaves[i-n];
    const x = s.rotations[4*j], y = s.rotations[4*j+1], z = s.rotations[4*j+2], w = s.rotations[4*j+3];
    const r = [1-2*(y*y+z*z), 2*(x*y-w*z), 2*(x*z+w*y),
      2*(x*y+w*z), 1-2*(x*x+z*z), 2*(y*z-w*x),
      2*(x*z-w*y), 2*(y*z+w*x), 1-2*(x*x+y*y)];
    for (let a = 0; a < 3; a++) for (let b = 0; b < 3; b++) for (let k = 0; k < 3; k++) {
      const scale = s.scales[3*j+k];
      cov[9*i+3*a+b] += (r[3*a+k]*scale)*(r[3*b+k]*scale);
    }
    mass[i] = s.opacities[j]*area(i);
    for (let k = 0; k < 3; k++) p[3*i+k] = s.centres[3*j+k];
  }
  const delta = new Float64Array(3);
  const coeff = (i, k) => i < n ? sh[stride*i+k] : s.sh[stride*leaves[i-n]+k];
  for (let i = n-1; i; i--) {
    const a = 2*i, b = a+1;
    const weight = mass[a]+mass[b];
    const t = weight > 0 ? mass[b]/weight : 0.5;
    for (let k = 0; k < 3; k++) {
      const x = p[3*a+k], y = p[3*b+k];
      p[3*i+k] = x*(1-t)+y*t;
      delta[k] = x-y;
    }
    for (let k = 0; k < 9; k++)
      cov[9*i+k] = (1-t)*cov[9*a+k]+t*cov[9*b+k]+t*(1-t)*delta[Math.floor(k/3)]*delta[k%3];
    v[i] = (cov[9*i]+cov[9*i+4]+cov[9*i+8])/3;
    opacity[i] = v[i] > 0 ? Math.min(1,weight/v[i]) : 0;
    mass[i] = opacity[i]*area(i);
    for (let k = 0; k < stride; k++) sh[stride*i+k] = coeff(a,k)*(1-t)+coeff(b,k)*t;
  }
  return { leaves, p, v, cov, opacity, coeff };
}

function cutSplats(items, view, proj, { width, height }, { pixels, budget }) {
  if (!(Number.isFinite(pixels) && pixels > 0 && Number.isInteger(budget) && budget > 0 && budget <= 0xffffffff))
    throw new RangeError('invalid splatLod pixels or budget');
  const focal = Math.max(Math.abs(proj[0])*width, Math.abs(proj[5])*height);
  const groups = items.filter(it => it.splats.count).slice(0, budget).map(it => {
    const m = it.model, tree = it.splats.tree;
    const scale = Math.max(...[0,4,8].map(k => Math.sqrt(m[k]*m[k]+m[k+1]*m[k+1]+m[k+2]*m[k+2])));
    return { it, tree, scale, cut: [] };
  });
  // Max heap, with the same placement and node tie breaks as SplatLod.hpp.
  const heap = [];
  const greater = (a,b) => a.size > b.size || (a.size === b.size && (a.j > b.j || (a.j === b.j && a.i > b.i)));
  function push(j,i) {
    const { it, tree, scale } = groups[j];
    let size = 0;
    if (i < it.splats.count) {
      const world = [0,1,2].map(r => pointCoord32(it.model,r,tree.p,3*i));
      const w = proj[11]*pointCoord32(view,2,world)+proj[15];
      size = w > 0 ? f32(focal*scale*Math.sqrt(tree.v[i])/w) : Infinity;
    }
    const node = { size: Number.isFinite(size) ? size : Infinity, j, i };
    let k = heap.length;
    while (k && greater(node, heap[(k-1)>>1])) {
      heap[k] = heap[(k-1)>>1];
      k = (k-1)>>1;
    }
    heap[k] = node;
  }
  function pop() {
    const root = heap[0], last = heap.pop();
    if (heap.length) {
      let k = 0;
      while (2*k+1 < heap.length) {
        let c = 2*k+1;
        if (c+1 < heap.length && greater(heap[c+1],heap[c])) c++;
        if (!greater(heap[c],last)) break;
        heap[k] = heap[c];
        k = c;
      }
      heap[k] = last;
    }
    return root;
  }
  groups.forEach((_,j) => push(j,1));
  while (heap.length < budget && heap[0].size > pixels) {
    const { j,i } = pop();
    push(j,2*i);
    push(j,2*i+1);
  }
  while (heap.length) {
    const { j,i } = pop();
    groups[j].cut.push(i);
  }
  return groups.map(({ it, tree, cut }) => {
    const s = it.splats, count = cut.length, stride = 3*s.per;
    const centres = new Float32Array(3*count), scales = new Float32Array(3*count);
    const rotations = new Float32Array(4*count), opacities = new Float32Array(count), sh = new Float32Array(count*stride);
    cut.forEach((i,k) => {
      centres.set(tree.p.subarray(3*i,3*i+3),3*k);
      if (i >= s.count) {
        const j = tree.leaves[i-s.count];
        scales.set(s.scales.subarray(3*j,3*j+3),3*k);
        rotations.set(s.rotations.subarray(4*j,4*j+4),4*k);
        opacities[k] = s.opacities[j];
      } else {
        principalAxes(tree.cov.slice(9*i,9*i+9), scales, rotations, k);
        opacities[k] = tree.opacity[i];
      }
      for (let c = 0; c < stride; c++) sh[k*stride+c] = tree.coeff(i,c);
    });
    return { model: it.model, splats: { count, centres, scales, rotations, opacities, sh,
      degree: s.degree, per: s.per, linear: s.linear } };
  });
}

export const splatMethods = {
  // A GaussianSplats item in mesh order, before placement and projection.
  _readSplats(id, info) {
    const br = this.browser, b = br.b, M = br.M;
    const centres = br.itemMesh(id).positions;
    const sp = b.scoped(a => {
      const out = a.out();
      br._check(b.fn.x3d_session_item_splats(br.session, id, out));
      const h = b.u32(out);
      try {
        const d = br._read('x3d_splat_data', b.fn.x3d_splats_view, h), n = d.count, per = (d.sh_degree + 1) ** 2;
        const f = (p, k) => p ? M.HEAPF32.slice(p >> 2, (p >> 2) + n * k) : new Float32Array(n * k);
        return { count: n, scales: f(d.scales, 3), rotations: f(d.rotations, 4), opacities: f(d.opacities, 1),
          degree: d.sh_degree, per, sh: f(d.sh, 3 * per), linear: !!d.linear_color };
      } finally { b.fn.x3d_splats_free(h); }
    });
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    for (let i = 0; i < centres.length; i++) { lo[i % 3] = Math.min(lo[i % 3], centres[i]); hi[i % 3] = Math.max(hi[i % 3], centres[i]); }
    const item = { id, splats: { ...sp, centres }, mesh: { lo, hi }, model: br.itemTransform(id), layer: info.layer, target: info.render_target,
      viewport: Array.from(info.viewport), tex: { texSlots: [] } };
    if (this.options.splatLod) prepareTree(this, item);
    return item;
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
      placements[12*j+7] = s.linear ? 1 : this.options.splatLod ? 2 : 0;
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
    // The layer viewport is available at composition. Capture its camera
    // now because other layers can be planned before this one is drawn.
    if (this.options.splatLod) {
      const camera = this.camera;
      return { items, view, camera };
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
    return r.inputs;
  },

  _compositeSplats(encoder, step, scene, depth, target, resolve, format, n) {
    const device = this.device, { frame, tile } = step.splats;
    let { inputs, count } = step.splats;
    if (inputs.camera) {
      const { items, view, camera } = inputs, region = step.region;
      const proj = this._projection.call({ camera }, region.width / region.height);
      for (const it of items) prepareTree(this, it);
      const cut = cutSplats(items, view, proj, region, this.options.splatLod);
      count = cut.reduce((sum, it) => sum + it.splats.count, 0);
      this.splatSelected = count;
      const resources = this._splatResources(encoder, cut, count);
      this.frameResources.push(resources);
      resources.sort(encoder, splatEye(view));
      inputs = resources.inputs;
    }
    const project = this.shared.projectSplats ??= device.createComputePipeline({ layout: 'auto',
      compute: { module: device.createShaderModule({ label: 'splat-project', code: SHADERS['splat-project'] }), entryPoint: 'project' } });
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

    const lod = !!this.options.splatLod;
    const key = `linear:${format}:${n}:${lod}`;
    let pipeline = this.shared.splatPipelines.get(key);
    if (!pipeline) {
      const module = device.createShaderModule({ label: 'splat-composite', code: SHADERS['splat-composite' + (lod ? '-lod' : '') + (n > 1 ? '-msaa' : '')] });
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

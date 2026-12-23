import { SHADERS } from './shaders.js';
import { f32, rowDot3, pointCoord32 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';
import { splatTilePipelines, listSplatTiles } from './splat-tiles.js';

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
  // Only the shapes of the parents are read again.
  const scales = new Float32Array(3*n), rotations = new Float32Array(4*n), extents = new Float64Array(n);
  for (let i = 1; i < n; i++) {
    principalAxes(cov.subarray(9*i,9*i+9), scales, rotations, i);
    extents[i] = Math.sqrt(v[i]);
  }
  return { leaves, p, extents, scales, rotations, opacities: Float32Array.from(opacity), sh };
}

function cutSplats(items, view, proj, { width, height }, { pixels, budget }) {
  if (!(Number.isFinite(pixels) && pixels > 0 && Number.isInteger(budget) && budget > 0 && budget <= 0xffffffff))
    throw new RangeError('invalid splatLod pixels or budget');
  const focal = Math.max(Math.abs(proj[0])*width, Math.abs(proj[5])*height);
  items = items.filter(it => it.splats.count).slice(0, budget);
  // Node i of placement j is number starts[j] + i, so numbers order ties as (j, i).
  const starts = [], world = [0, 0, 0];
  let nodes = 0;
  const scales = items.map(({ model: m, splats }) => {
    starts.push(nodes);
    nodes += 2*splats.count;
    return Math.max(...[0,4,8].map(k => Math.sqrt(m[k]*m[k]+m[k+1]*m[k+1]+m[k+2]*m[k+2])));
  });
  if (nodes > 0xffffffff) throw new RangeError('too many splats');
  const owner = id => {
    let j = 0;
    for (let k = starts.length; k - j > 1;) {
      const mid = (j+k)>>1;
      if (starts[mid] <= id) j = mid; else k = mid;
    }
    return j;
  };
  function diameter(j, i) {
    const { model, splats: { count, tree } } = items[j];
    if (i >= count) return 0;
    for (let r = 0; r < 3; r++) world[r] = pointCoord32(model,r,tree.p,3*i);
    const w = proj[11]*pointCoord32(view,2,world)+proj[15];
    const size = w > 0 ? f32(focal*scales[j]*tree.extents[i]/w) : Infinity;
    return Number.isFinite(size) ? size : Infinity;
  }
  // A key orders nodes by diameter, then number: the diameter's bits are the high
  // word of a positive double. A max heap holds the keys above the threshold.
  const key = new Float64Array(1), word = new Uint32Array(key.buffer), diameters = new Float32Array(word.buffer, 4, 1);
  const heap = [], small = [];
  function push(id, j) {
    const size = diameter(j, id-starts[j]);
    diameters[0] = size; word[0] = id;
    const x = key[0];
    if (!(size > pixels)) { small.push(x); return; }
    let k = heap.length;
    for (let up; k && x > heap[up = (k-1)>>1]; k = up) heap[k] = heap[up];
    heap[k] = x;
  }
  function pop() {
    const root = heap[0], last = heap.pop(), n = heap.length;
    let k = 0;
    for (let c = 1; c < n; c = 2*k+1) {
      if (c+1 < n && heap[c+1] > heap[c]) c++;
      if (heap[c] <= last) break;
      heap[k] = heap[c];
      k = c;
    }
    if (n) heap[k] = last;
    key[0] = root;
    return word[0];
  }
  starts.forEach((start, j) => push(start+1, j));
  while (heap.length && heap.length+small.length < budget) {
    const id = pop(), j = owner(id), child = 2*id-starts[j];
    push(child, j);
    push(child+1, j);
  }
  const cut = Float64Array.from(small.concat(heap)).sort().reverse(), ids = new Uint32Array(cut.buffer);
  const sizes = items.map(() => 0);
  for (let k = 0; k < cut.length; k++) sizes[owner(ids[2*k])]++;
  const out = items.map(({ model, splats: { degree, per, linear } }, j) => {
    const count = sizes[j];
    return { model, splats: { count, degree, per, linear, centres: new Float32Array(3*count), scales: new Float32Array(3*count),
      rotations: new Float32Array(4*count), opacities: new Float32Array(count), sh: new Float32Array(3*per*count) } };
  });
  const at = items.map(() => 0);
  const copy = (to, k, from, i, n) => { for (let c = 0; c < n; c++) to[n*k+c] = from[n*i+c]; };
  for (let c = 0; c < cut.length; c++) {
    const j = owner(ids[2*c]), k = at[j]++, { splats: s } = items[j], { splats: o } = out[j];
    // Selected leaves retain their authored values.
    let from = s.tree, i = ids[2*c]-starts[j];
    copy(o.centres, k, from.p, i, 3);
    if (i >= s.count) { i = from.leaves[i-s.count]; from = s; }
    copy(o.scales, k, from.scales, i, 3);
    copy(o.rotations, k, from.rotations, i, 4);
    copy(o.sh, k, from.sh, i, 3*s.per);
    o.opacities[k] = from.opacities[i];
  }
  return out;
}

// World centres with opacity, and world covariances M R S' S'^T R^T M^T with
// the placement and the first SH coefficient of each splat.
function placeSplats({ count, per, centres, scales, rotations, opacities }, m, placement, base) {
  const outCentres = new Float32Array(4 * count), shapes = new Float32Array(8 * count), ids = new Uint32Array(shapes.buffer);
  const [m0, m1, m2, , m4, m5, m6, , m8, m9, m10] = m;
  for (let i = 0, a = 0, b = 0, c = 0, d = 0; i < count; i++, a += 3, b += 4, c += 4, d += 8) {
    for (let r = 0; r < 3; r++) outCentres[c+r] = rowDot3(m, r, centres, a) + m[12+r];
    // Smooth in the capture frame before placement. Store the volume
    // compensation with opacity so camera motion only changes the 2D filter.
    const ax = scales[a], ay = scales[a+1], az = scales[a+2];
    const pitch = Math.min(ax, ay, az), variance = f32(f32(f32(0.2) * pitch) * pitch);
    const sx = f32(Math.sqrt(f32(f32(ax * ax) + variance)));
    const sy = f32(Math.sqrt(f32(f32(ay * ay) + variance)));
    const sz = f32(Math.sqrt(f32(f32(az * az) + variance)));
    const volume = pitch > 0 ? f32(f32(f32(ax/sx) * f32(ay/sy)) * f32(az/sz)) : 1;
    outCentres[c+3] = opacities[i] * volume;
    const x = rotations[b], y = rotations[b+1], z = rotations[b+2], q = rotations[b+3];
    const xx = sx * (1 - 2 * (y * y + z * z)), yx = sy * 2 * (x * y - q * z), zx = sz * 2 * (x * z + q * y);
    const xy = sx * 2 * (x * y + q * z), yy = sy * (1 - 2 * (x * x + z * z)), zy = sz * 2 * (y * z - q * x);
    const xz = sx * 2 * (x * z - q * y), yz = sy * 2 * (y * z + q * x), zz = sz * (1 - 2 * (x * x + y * y));
    const ux = m0 * xx + m4 * xy + m8 * xz, uy = m0 * yx + m4 * yy + m8 * yz, uz = m0 * zx + m4 * zy + m8 * zz;
    const vx = m1 * xx + m5 * xy + m9 * xz, vy = m1 * yx + m5 * yy + m9 * yz, vz = m1 * zx + m5 * zy + m9 * zz;
    const wx = m2 * xx + m6 * xy + m10 * xz, wy = m2 * yx + m6 * yy + m10 * yz, wz = m2 * zx + m6 * zy + m10 * zz;
    shapes[d] = ux * ux + uy * uy + uz * uz;
    shapes[d+1] = ux * vx + uy * vy + uz * vz;
    shapes[d+2] = ux * wx + uy * wy + uz * wz;
    shapes[d+3] = vx * vx + vy * vy + vz * vz;
    shapes[d+4] = vx * wx + vy * wy + vz * wz;
    shapes[d+5] = wx * wx + wy * wy + wz * wz;
    ids[d+6] = placement; ids[d+7] = base + i * 3 * per;
  }
  return { centres: outCentres, shapes };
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
  // A camera move only changes the order buffer.
  _splatResources(encoder, items, count) {
    const device = this.device, { limits, queue } = device, buffers = [];
    const storage = size => {
      const buf = device.createBuffer({ size, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      buffers.push(buf);
      return buf;
    };
    const coefficients = items.reduce((n, it) => n + it.splats.sh.length, 0);
    const sizes = [count * 8, count * 16, count * 32, items.length * 48, coefficients * 4];
    if (sizes.some(n => n > Math.min(limits.maxStorageBufferBindingSize, limits.maxBufferSize)))
      throw new RangeError('splat data exceeds storage binding limit');
    const inputs = sizes.map(storage);
    const [order, centres, shapes, placements, sh] = inputs;
    const compute = this.options.splatSort !== 'cpu' && device.createComputePipeline && encoder.beginComputePass &&
      limits.maxComputeInvocationsPerWorkgroup >= 256 && limits.maxComputeWorkgroupSizeX >= 256 &&
      limits.maxComputeWorkgroupStorageSize >= 4096 && limits.maxStorageBuffersPerShaderStage >= 7 &&
      limits.maxComputeWorkgroupsPerDimension >= Math.ceil(count / 256);
    const cpu = compute ? null : new Float32Array(count * 4);
    const starts = [];
    let first = 0, offset = 0;
    for (const { splats: s } of items) {
      starts.push([first, offset]);
      queue.writeBuffer(sh, offset * 4, s.sh);
      first += s.count; offset += s.sh.length;
    }
    // Write the placement of item j. Its splats keep their place and coefficients.
    const place = j => {
      const { model: m, splats: s } = items[j], [at, base] = starts[j];
      const axes = new Float32Array(12);
      for (let c = 0; c < 3; c++) {
        const a = 4 * c, len = Math.hypot(m[a], m[a+1], m[a+2]);
        for (let r = 0; r < 3; r++) axes[a+r] = len > 0 ? m[a+r] / len : 0;
      }
      axes[3] = s.degree;
      axes[7] = s.linear ? 1 : this.options.splatLod ? 2 : 0;
      queue.writeBuffer(placements, 48 * j, axes);
      const world = placeSplats(s, m, j, base);
      queue.writeBuffer(centres, 16 * at, world.centres);
      queue.writeBuffer(shapes, 32 * at, world.shapes);
      cpu?.set(world.centres, 4 * at);
    };
    items.forEach((_, j) => place(j));
    let sort;
    if (compute) {
      this.shared.splatSort ??= splatSortPipelines(device);
      sort = gpuSplatSort(device, this.shared.splatSort, count, [order, centres], storage, buffers);
    } else {
      const pairs = new Uint32Array(count * 2);
      sort = (encoder, eye) => {
        cpuSplatOrder(cpu, eye, pairs);
        queue.writeBuffer(order, 0, pairs);
      };
    }
    items = items.map(({ splats, model }) => ({ splats, model }));
    let sorted;
    return { inputs, count, items,
      // Rewrite the placements that moved, then sort for this view when it needs it.
      update(encoder, next, view) {
        next.forEach(({ model }, j) => {
          if (model === items[j].model) return;
          items[j].model = model;
          place(j);
          sorted = null;
        });
        const eye = splatEye(view);
        if (sorted && eye.every((x, i) => x === sorted[i])) return;
        sort(encoder, eye);
        sorted = eye;
      },
      destroy() { for (const b of buffers) b.destroy(); } };
  },

  _splatGroup(encoder, slot, items, count, view) {
    // The layer viewport is available at composition. Capture its camera
    // now because other layers can be planned before this one is drawn.
    if (this.options.splatLod) return { slot, items, view, camera: this.camera };
    let r = this.splatPool.get(slot);
    if (!r || r.items.length !== items.length || items.some((it, i) => it.splats !== r.items[i].splats)) {
      r?.destroy();
      this.splatPool.delete(slot);
      this.splatPool.set(slot, r = this._splatResources(encoder, items, count));
    }
    r.update(encoder, items, view);
    return r.inputs;
  },

  // The LOD cut of one view, kept while its camera, viewport and placements stay.
  _splatCut(encoder, { slot, items, view, camera }, region) {
    const proj = this._projection.call({ camera }, region.width / region.height);
    const { pixels, budget } = this.options.splatLod;
    const key = [...view, ...proj, region.width, region.height, pixels, budget];
    const old = this.splatPool.get(slot);
    if (old && old.items.length === items.length && key.every((x, i) => x === old.key[i]) &&
        items.every((it, i) => it.splats === old.items[i].splats && it.model === old.items[i].model)) return old;
    for (const it of items) prepareTree(this, it);
    const cut = cutSplats(items, view, proj, region, this.options.splatLod);
    const r = this._splatResources(encoder, cut, cut.reduce((sum, it) => sum + it.splats.count, 0));
    r.update(encoder, cut, view);
    // A face of a cube replaces the cut that this encoder drew the last face with.
    if (old) this.frameResources.push(old);
    r.key = key;
    r.items = items.map(({ splats, model }) => ({ splats, model }));
    this.splatPool.set(slot, r);
    return r;
  },

  // Layers and frames share one buffer per name: each composite reads its lists
  // before the next overwrites them. A buffer grows, and is freed with the view.
  _splatScratch(name, size) {
    const { maxStorageBufferBindingSize, maxBufferSize } = this.device.limits;
    if (size > Math.min(maxStorageBufferBindingSize, maxBufferSize)) throw new RangeError('splat data exceeds storage binding limit');
    let buffer = this.splatScratch.get(name);
    if (!buffer || buffer.size < size) {
      if (buffer) this.frameResources.push(buffer);
      buffer = this.device.createBuffer({ size, usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_DST });
      this.splatScratch.set(name, buffer);
    }
    return { buffer, size };
  },

  _compositeSplats(encoder, step, scene, depth, target, resolve, format, n) {
    const device = this.device, { frame } = step.splats;
    let { inputs, count } = step.splats;
    if (inputs.camera) {
      ({ inputs, count } = this._splatCut(encoder, inputs, step.region));
      this.splatSelected = count;
    }
    const project = this.shared.projectSplats ??= device.createComputePipeline({ layout: 'auto',
      compute: { module: device.createShaderModule({ label: 'splat-project', code: SHADERS['splat-project'] }), entryPoint: 'project' } });
    const bind = (pipeline, buffers, views = []) => device.createBindGroup({ layout: pipeline.getBindGroupLayout(0),
      entries: [...buffers, ...views].map((resource, binding) => ({ binding, resource })) });
    const projected = this._splatScratch('projected', count * 48);
    const pass = encoder.beginComputePass();
    pass.setPipeline(project);
    pass.setBindGroup(0, bind(project, [frame, ...inputs].map(buffer => ({ buffer })).concat(projected)));
    const groups = Math.ceil(count / 64);
    pass.dispatchWorkgroups(Math.min(groups, 65535), Math.ceil(groups / 65535));
    pass.end();
    this.shared.splatTiles ??= splatTilePipelines(device);
    const lists = listSplatTiles(device, encoder, this.shared.splatTiles, frame, projected, count, step.region,
      (name, size) => this._splatScratch(name, size));

    const lod = !!this.options.splatLod;
    const key = `linear:${format}:${n}:${lod}`;
    let pipeline = this.shared.splatPipelines.get(key);
    if (!pipeline) {
      const module = device.createShaderModule({ label: 'splat-composite', code: SHADERS['splat-composite' + (lod ? '-lod' : '') + (n > 1 ? '-msaa' : '')] });
      pipeline = device.createRenderPipeline({ layout: 'auto', multisample: { count: n },
        vertex: { module, entryPoint: 'vs' }, fragment: { module, entryPoint: 'fs', targets: [{ format }] } });
      this.shared.splatPipelines.set(key, pipeline);
    }
    const draw = encoder.beginRenderPass({ colorAttachments: [{ view: target, resolveTarget: resolve,
      loadOp: 'clear', storeOp: 'store' }] });
    draw.setPipeline(pipeline);
    draw.setBindGroup(0, bind(pipeline, [{ buffer: frame }, projected, ...lists], [scene, depth]));
    draw.draw(3);
    draw.end();
  }
};

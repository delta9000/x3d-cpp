import { STRUCTS } from '../x3d_c.js';
import { SHADERS } from './shaders.js';
import { f32, rowDot3 } from './math.js';
import { splatSortPipelines, gpuSplatSort, splatEye, cpuSplatOrder } from './splat-sort.js';
import { splatTilePipelines, listSplatTiles } from './splat-tiles.js';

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
  // A GaussianSplats item in mesh order, before placement and projection. Its
  // attributes stay in the runtime until a pass without LOD needs them.
  _readSplats(id, info) {
    const { M } = this.browser;
    const lo = [Infinity, Infinity, Infinity], hi = [-Infinity, -Infinity, -Infinity];
    const splats = this._withSplats([id], ([h]) => {
      const d = this._viewSplats(h), at = d.positions >> 2;
      for (let i = 0; i < 3 * d.count; i++) {
        const x = M.HEAPF32[at + i];
        lo[i % 3] = Math.min(lo[i % 3], x); hi[i % 3] = Math.max(hi[i % 3], x);
      }
      return { count: d.count };
    });
    return { id, splats, mesh: { lo, hi }, model: this.browser.itemTransform(id), layer: info.layer, target: info.render_target,
      viewport: Array.from(info.viewport), tex: { texSlots: [] } };
  },

  _viewSplats(handle) { return this.browser._read('x3d_splat_data', this.browser.b.fn.x3d_splats_view, handle); },

  // Call f with an x3d_splats handle per item id, freed when it returns.
  _withSplats(ids, f) {
    const br = this.browser, { b } = br, handles = [];
    try {
      for (const id of ids) handles.push(b.scoped(a => {
        const out = a.out();
        br._check(b.fn.x3d_session_item_splats(br.session, id, out));
        return b.u32(out);
      }));
      return f(handles);
    } finally { handles.forEach(h => b.fn.x3d_splats_free(h)); }
  },

  // Copy the arrays of a handle out of Wasm.
  _copySplats(handle) {
    const d = this._viewSplats(handle), n = d.count, per = (d.sh_degree + 1) ** 2, { HEAPF32 } = this.browser.M;
    const f = (p, k) => p ? HEAPF32.slice(p >> 2, (p >> 2) + n * k) : new Float32Array(n * k);
    return { count: n, centres: f(d.positions, 3), scales: f(d.scales, 3), rotations: f(d.rotations, 4), opacities: f(d.opacities, 1),
      degree: d.sh_degree, per, sh: f(d.sh, 3 * per), linear: !!d.linear_color };
  },

  // ADR-0121: the runtime's merged splats for one view, a set per placement.
  _cutSplats(items, view, projection, { width, height }) {
    const { pixels, budget } = this.options.splatLod;
    if (!(Number.isFinite(pixels) && pixels > 0 && Number.isInteger(budget) && budget > 0 && budget <= 0xffffffff))
      throw new RangeError('invalid splatLod pixels or budget');
    const br = this.browser, { b, M } = br, n = items.length;
    return this._withSplats(items.map(it => it.id), handles => b.scoped(a => {
      const sources = a.bytes(4 * n), worlds = a.bytes(64 * n), out = a.bytes(4 * n);
      const lod = a.struct('x3d_splat_lod', { struct_size: STRUCTS.x3d_splat_lod.size, budget, pixels, view, projection, width, height });
      M.HEAPU32.set(handles, sources >> 2);
      items.forEach(({ model }, i) => M.HEAPF32.set(model, (worlds >> 2) + 16 * i));
      br._check(b.fn.x3d_splats_cut(sources, worlds, n, lod, out));
      const cut = Array.from(M.HEAPU32.subarray(out >> 2, (out >> 2) + n));
      try { return items.map(({ model }, i) => ({ model, splats: this._copySplats(cut[i]) })); }
      finally { cut.forEach(h => b.fn.x3d_splats_free(h)); }
    }));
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
    for (const it of items) if (!it.splats.centres)
      it.splats = this._withSplats([it.id], ([h]) => this._copySplats(h));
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
    const start = performance.now();
    const cut = this._cutSplats(items, view, proj, region);
    this.splatCutMs = performance.now() - start;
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

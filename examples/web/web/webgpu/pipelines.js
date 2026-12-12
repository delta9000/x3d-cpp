import { C } from '../x3d_c.js';
import { ITEM_BYTES, SLOTS, STRIDE } from './layout.js';
import { WGSL } from './surface.js';
import { BG_WGSL, CLEAR_WGSL } from './background.js';
import { SPLAT_WGSL } from './splats.js';
import { VOL_WGSL } from './volumes.js';

const SHARED = new WeakMap();         // device -> shader module, layouts, pipelines

export function sharedPipelines(device) {
  // Shader module, layouts and pipelines are shared by every view on a device.
  let shared = SHARED.get(device);
  if (!shared) {
    const frameLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: {} },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } },
      { binding: 3, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
      { binding: 4, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
      { binding: 5, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float', viewDimension: '2d-array' } },
      { binding: 6, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'depth', viewDimension: '2d-array' } },
      { binding: 7, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
      { binding: 8, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
      { binding: 9, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } }] });
    const itemLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.VERTEX | GPUShaderStage.FRAGMENT, buffer: { hasDynamicOffset: true, minBindingSize: ITEM_BYTES } }] });
    const texLayout = device.createBindGroupLayout({ entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: {} },
      ...Array.from({ length: SLOTS }, (_, i) => ({ binding: i + 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float', viewDimension: '2d-array' } }))] });
    const primLayout = device.createBindGroupLayout({ entries: [0, 1, 2].map(binding => ({ binding,
      visibility: GPUShaderStage.VERTEX | (binding === 0 ? GPUShaderStage.FRAGMENT : 0), buffer: { type: 'read-only-storage' } })) });
    shared = { module: device.createShaderModule({ label: 'surface', code: WGSL }), frameLayout, itemLayout, texLayout, primLayout,
      primPipelineLayout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, itemLayout, texLayout, primLayout] }),
      layout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, itemLayout, texLayout] }), pipelines: new Map() };
    const bgModule = device.createShaderModule({ label: 'background', code: BG_WGSL });
    shared.bgLayout = device.createBindGroupLayout({ entries: [{ binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: {} },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'unfilterable-float' } }] });
    shared.bgPipelines = new Map();
    const clearModule = device.createShaderModule({ label: 'clear', code: CLEAR_WGSL });
    shared.clearPipelines = new Map();
    shared.clearPipeline = (fmt, n) => {
      let p = shared.clearPipelines.get(`${fmt}:${n}`);
      if (!p) shared.clearPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n }, layout: 'auto',
        vertex: { module: clearModule, entryPoint: 'vs' },
        fragment: { module: clearModule, entryPoint: 'fs', targets: [{ format: fmt, writeMask: 0 }] },
        primitive: { topology: 'triangle-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: true, depthCompare: 'always' } }));
      return p;
    };
    shared.bgPipeline = (fmt, n) => {
      let p = shared.bgPipelines.get(`${fmt}:${n}`);
      if (!p) shared.bgPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
        layout: device.createPipelineLayout({ bindGroupLayouts: [shared.bgLayout] }),
        vertex: { module: bgModule, entryPoint: 'vs' },
        fragment: { module: bgModule, entryPoint: 'fs', targets: [{ format: fmt, blend: {
          color: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
        primitive: { topology: 'triangle-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'always' } }));
      return p;
    };
    const splatModule = device.createShaderModule({ label: 'splat', code: SPLAT_WGSL });
    shared.splatLayout = device.createBindGroupLayout({ entries: [0, 1, 2, 3, 4].map(binding =>
      ({ binding, visibility: GPUShaderStage.VERTEX, buffer: { type: 'read-only-storage' } })) });
    shared.splatPipelines = new Map();
    shared.splatPipeline = (fmt, n) => {
      let p = shared.splatPipelines.get(`${fmt}:${n}`);
      if (!p) shared.splatPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
        layout: device.createPipelineLayout({ bindGroupLayouts: [frameLayout, shared.splatLayout] }),
        vertex: { module: splatModule, entryPoint: 'vs' },
        fragment: { module: splatModule, entryPoint: 'fs', targets: [{ format: fmt, blend: {
          color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
        primitive: { topology: 'triangle-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'less' } }));
      return p;
    };
    // Volumes read the depth buffer; with MSAA they read sample 0 of the multisampled depth.
    const volModule = { 1: device.createShaderModule({ label: 'volume', code: VOL_WGSL }),
      4: device.createShaderModule({ label: 'volume-msaa', code: VOL_WGSL.replace('texture_depth_2d', 'texture_depth_multisampled_2d') }) };
    const volLayout = multisampled => device.createBindGroupLayout({ entries: [
      { binding: 0, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } },
      { binding: 1, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'float', viewDimension: '2d-array' } },
      { binding: 2, visibility: GPUShaderStage.FRAGMENT, texture: { sampleType: 'depth', multisampled } },
      ...[3, 4, 5, 6].map(binding => ({ binding, visibility: GPUShaderStage.FRAGMENT, buffer: { type: 'read-only-storage' } }))] });
    shared.volLayout = { 1: volLayout(false), 4: volLayout(true) };
    shared.volPipelines = new Map();
    shared.volPipeline = (fmt, n) => {
      let p = shared.volPipelines.get(`${fmt}:${n}`);
      if (!p) shared.volPipelines.set(`${fmt}:${n}`, p = device.createRenderPipeline({ multisample: { count: n },
        layout: device.createPipelineLayout({ bindGroupLayouts: [shared.volLayout[n]] }),
        vertex: { module: volModule[n], entryPoint: 'vs' },
        fragment: { module: volModule[n], entryPoint: 'fs', constants: { byteTarget: fmt === 'rgba8unorm' || fmt === 'bgra8unorm' },
          targets: [{ format: fmt, blend: {
          color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' }, alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } }] },
        primitive: { topology: 'triangle-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: false, depthCompare: 'always' } }));
      return p;
    };
    SHARED.set(device, shared);
  }
  return shared;
}

export const pipelineMethods = {
  _frameGroup(buf, lighting) {
    return this.device.createBindGroup({ layout: this.frameLayout, entries: [{ binding: 0, resource: { buffer: buf } },
      { binding: 1, resource: this.projectorAtlas.createView() }, { binding: 2, resource: this.glyphAtlas.createView() },
      { binding: 3, resource: { buffer: this.envData || this.emptyEnvironment } },
      { binding: 4, resource: { buffer: this.envIndices || this.emptyEnvironment } },
      { binding: 5, resource: (this.specularAtlas || this.white).createView({ dimension: '2d-array' }) },
      { binding: 6, resource: (lighting?.depth || this.emptyDepth).createView({ dimension: '2d-array' }) },
      { binding: 7, resource: { buffer: lighting?.buffer || this.emptyEnvironment } },
      { binding: 8, resource: { buffer: this.lightIndices || this.emptyEnvironment } },
      { binding: 9, resource: lighting?.occluders?.binding || { buffer: this.emptyEnvironment } }] });
  },

  _ensureItemBuffer(n) {
    if (n <= this.itemCap) return;
    this.itemCap = Math.max(n, this.itemCap * 2);
    this.itemBuf?.destroy();
    this.itemBuf = this.device.createBuffer({ size: this.itemCap * ITEM_BYTES, usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST });
    this.itemGroup = this.device.createBindGroup({ layout: this.itemLayout, entries: [{ binding: 0, resource: { buffer: this.itemBuf, size: ITEM_BYTES } }] });
  },

  _pipeline(topology, solid, ccw, blend, wideLine, format, samples, captureCoordinates, environmentLighting) {
    const key = `${topology}:${solid}:${ccw}:${blend}:${wideLine}:${format}:${samples}:${captureCoordinates}:${environmentLighting}`;
    let p = this.pipelines.get(key);
    if (p) return p;
    const tris = topology === C.X3D_TRIANGLES;
    const blendState = blend ? { color: { srcFactor: 'src-alpha', dstFactor: 'one-minus-src-alpha' },
      alpha: { srcFactor: 'one', dstFactor: 'one-minus-src-alpha' } } : undefined;
    if (!tris) {
      p = this.device.createRenderPipeline({ layout: this.shared.primPipelineLayout, multisample: { count: samples },
        vertex: { module: this.module, entryPoint: topology === C.X3D_LINES ? 'vsLine' : 'vsPoint', constants: { wideLine, environmentLighting } },
        fragment: { module: this.module, entryPoint: 'fsStamp', constants: { environmentLighting }, targets: [{ format, blend: blendState }] },
        primitive: { topology: topology === C.X3D_POINTS ? 'triangle-strip' : wideLine ? 'triangle-list' : 'point-list' },
        depthStencil: { format: 'depth32float', depthWriteEnabled: !blend, depthCompare: 'less' } });
      this.pipelines.set(key, p);
      return p;
    }
    const shadowPass = format === 'depth32float';
    p = this.device.createRenderPipeline({
      layout: captureCoordinates ? this.shared.primPipelineLayout : this.layout, multisample: { count: samples },
      vertex: captureCoordinates ? { module: this.module, entryPoint: 'vsCapture', constants: { environmentLighting } } :
        { module: this.module, entryPoint: 'vs', constants: { environmentLighting, shadowPass }, buffers: [{ arrayStride: STRIDE * 4, attributes: [
        { shaderLocation: 0, offset: 0, format: 'float32x3' }, { shaderLocation: 1, offset: 12, format: 'float32x3' },
        { shaderLocation: 2, offset: 24, format: 'float32x4' }, { shaderLocation: 3, offset: 40, format: 'float32' },
        { shaderLocation: 4, offset: 44, format: 'float32x4' }, { shaderLocation: 5, offset: 60, format: 'float32x4' },
        { shaderLocation: 6, offset: 76, format: 'float32x3' }] }] },
      fragment: { module: this.module, entryPoint: shadowPass ? 'fsShadow' : captureCoordinates ? 'fsCapture' : 'fs',
        constants: { environmentLighting, shadowPass, msaa: samples === 4, byteTarget: format === 'rgba8unorm' || format === 'bgra8unorm' },
        targets: shadowPass ? [] : [{ format, blend: blendState }] },
      primitive: { topology: tris ? 'triangle-list' : topology === C.X3D_LINES ? 'line-list' : 'point-list',
        cullMode: tris && solid ? 'back' : 'none', frontFace: ccw ? 'ccw' : 'cw' },
      depthStencil: { format: 'depth32float', depthWriteEnabled: !blend, depthCompare: 'less', depthBiasSlopeScale: shadowPass ? 1 : 0 },
    });
    this.pipelines.set(key, p);
    return p;
  }
};

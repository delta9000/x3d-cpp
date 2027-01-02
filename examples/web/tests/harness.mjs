// harness.mjs — loads the staged browser page modules in Node against the real wasm runtime, with
// a WebGPU device whose every call is a no-op. The page modules and the runtime are the shipped
// ones; only the GPU and the DOM are stand-ins. X3D_WEB_SITE names a staged site (default
// build-web/compile/site from `mise run web-compile`).
import { existsSync } from 'node:fs';
import { readFile } from 'node:fs/promises';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';

export const site = resolve(process.env.X3D_WEB_SITE || 'build-web/compile/site');
if (!existsSync(resolve(site, 'x3d_viewer.js'))) throw new Error(`no staged site at ${site}: run mise run web-compile`);

// Any property is another stand-in and any call returns one. `then` is absent so a stand-in
// awaits as a resolved value, and numbers read as 1 (sizes, limits, sample counts).
export function standIn(log = null, path = 'gpu') {
  const fn = function () {};
  return new Proxy(fn, {
    get(_, key) {
      if (key === 'then') return undefined;
      if (key === Symbol.toPrimitive) return () => 1;
      if (key === Symbol.iterator) return function* () {};
      return standIn(log, `${path}.${String(key)}`);
    },
    apply() { log?.push(path); return standIn(log, `${path}()`); },
    construct() { return standIn(log, `new ${path}`); },
  });
}

// WebGPU's default limits for the ones the renderer sizes buffers by; any other limit reads as 1.
const DEFAULT_LIMITS = { maxBufferSize: 268435456, maxStorageBufferBindingSize: 134217728,
  maxUniformBufferBindingSize: 65536, minUniformBufferOffsetAlignment: 256, maxTextureDimension2D: 8192, maxTextureDimension3D: 2048,
  maxTextureArrayLayers: 256, maxStorageBuffersPerShaderStage: 8, maxStorageBuffersInFragmentStage: 8 };
const limits = new Proxy(DEFAULT_LIMITS, { get: (t, k) => (k in t ? t[k] : 1) });

// A device whose textures and buffers are plain objects (the renderer reads their fields) and
// whose every other call is a stand-in, or one of `overrides`. It finds no validation errors.
export function fakeDevice(overrides = {}) {
  const texture = d => {
    const [width = 1, height = 1, layers = 1] = Array.isArray(d.size) ? d.size : [d.size.width, d.size.height, d.size.depthOrArrayLayers];
    return { width, height, depthOrArrayLayers: layers, mipLevelCount: d.mipLevelCount || 1, format: d.format,
      sampleCount: d.sampleCount || 1, createView: () => standIn(), destroy() {} };
  };
  const buffer = d => {
    const bytes = new ArrayBuffer(Math.max(4, Math.ceil(d.size / 4) * 4));
    return { size: d.size, getMappedRange: () => bytes, mapAsync: async () => {}, unmap() {}, destroy() {} };
  };
  const base = standIn();
  return new Proxy({}, {
    get(_, key) {
      if (Object.hasOwn(overrides, key)) return overrides[key];
      if (key === 'createTexture') return texture;
      if (key === 'popErrorScope') return async () => null;
      if (key === 'createRenderPipelineAsync') return async () => ({});
      if (key === 'createBuffer') return buffer;
      if (key === 'limits') return limits;
      if (key === 'webgl2') return undefined;
      if (key === 'then') return undefined;
      return base[key];
    },
  });
}

// Animation frames run only when the test pumps them.
const frames = [];
globalThis.requestAnimationFrame = cb => frames.push(cb);
globalThis.cancelAnimationFrame = () => {};   // WebGPUCanvas.dispose() also stops its loop itself
export function pumpFrame() { const cbs = frames.splice(0); for (const cb of cbs) cb(performance.now()); }
for (const name of ['GPUTextureUsage', 'GPUBufferUsage', 'GPUShaderStage', 'GPUMapMode', 'GPUColorWrite'])
  globalThis[name] = new Proxy({}, { get: () => 1 });
globalThis.devicePixelRatio = 1;
Object.defineProperty(globalThis.navigator, 'gpu', { configurable: true,
  value: { getPreferredCanvasFormat: () => 'bgra8unorm', requestAdapter: async () => null } });

// Node's fetch has no file: URLs, which page modules use for the files staged beside them.
const { fetch } = globalThis;
globalThis.fetch = async (url, ...rest) => String(url).startsWith('file:') ? new Response(await readFile(new URL(url))) : fetch(url, ...rest);

export const page = name => import(pathToFileURL(resolve(site, name)).href);

export function fakeCanvas(width = 64, height = 64) {
  return { clientWidth: width, clientHeight: height, width, height, style: {},
    getContext: () => standIn(), addEventListener() {}, removeEventListener() {}, focus() {},
    hasAttribute: () => false, setAttribute() {}, setPointerCapture() {}, releasePointerCapture() {}, getBoundingClientRect: () => ({ left: 0, top: 0, width, height }) };
}

// Run the real shader constructors, including the lazy paths. No browser,
// wasm runtime or GPU is involved. Only the build directory gets a JS tree.
import { cpSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

const out = process.argv[2];
const site = join(out, 'web');
const source = '../web/web';
cpSync(join(source, 'webgpu'), join(site, 'webgpu'), { recursive: true });
for (const file of ['x3d-webgpu.js', 'builtin-font.js'])
  cpSync(join(source, file), join(site, file));
writeFileSync(join(site, 'package.json'), '{"type":"module"}');
const load = file => import(pathToFileURL(join(site, file)));
const { builtinFont } = await load('builtin-font.js');
writeFileSync(join(out, 'atlas.rgba'), builtinFont().atlas.rgba);

const { renderToPixels, X3DWebGPUView } = await load('x3d-webgpu.js');
const { sharedPipelines } = await load('webgpu/pipelines.js');
const { splatSortPipelines } = await load('webgpu/splat-sort.js');
globalThis.GPUShaderStage = { VERTEX: 1, FRAGMENT: 2, COMPUTE: 4 };
globalThis.GPUTextureUsage = { RENDER_ATTACHMENT: 16, COPY_SRC: 1, TEXTURE_BINDING: 4 };
globalThis.GPUBufferUsage = { COPY_DST: 8, MAP_READ: 1 };

const modules = new Map();
const captured = Symbol('captured');
let lazy = false;
const device = {
  createShaderModule({ label, code }) {
    if (modules.has(label)) throw Error('duplicate shader: ' + label);
    modules.set(label, code);
    if (lazy) throw captured;
  },
  createBindGroupLayout() {}, createPipelineLayout() {},
  createTexture() { return { createView() {} }; },
  createBuffer() {}, createCommandEncoder() {},
};
const shared = sharedPipelines(device);
const view = { device, shared, samples: 4, format: 'rgba8unorm', render() {} };
lazy = true;
for (const run of [
  () => splatSortPipelines(device),
  () => X3DWebGPUView.prototype._storeCapture.call(view),
  () => X3DWebGPUView.prototype._projectIrradiance.call(view),
  () => renderToPixels(view, 1, 1),
]) {
  try { await run(); } catch (e) { if (e === captured) continue; throw e; }
  throw Error('lazy shader was not reached');
}

// Same coverage guard as scripts/check_wgsl.mjs.
const files = ['x3d-webgpu.js', ...readdirSync(join(source, 'webgpu')).filter(f => f.endsWith('.js')).map(f => 'webgpu/' + f)];
const sites = files.reduce((n, f) => n + (readFileSync(join(source, f), 'utf8').match(/\.createShaderModule\s*\(/g) || []).length, 0);
if (sites !== new Set(modules.values()).size) throw Error('shader creation sites and captured sources disagree');
for (const name of ['surface', 'background', 'clear', 'splat', 'volume', 'volume-msaa',
  'splat-sort', 'capture', 'irradiance', 'resolve']) {
  if (!modules.has(name)) throw Error('missing shader: ' + name);
}
for (const [label, code] of modules) writeFileSync(join(out, label + '.wgsl'), code);
console.log([...modules.keys()].join(' '));

const layout = await load('webgpu/layout.js');
const { BG_BYTES } = await load('webgpu/background.js');
const { SPLAT_BATCH } = await load('webgpu/splats.js');
writeFileSync(join(out, 'layout.rs'), Object.entries({ ...layout, BG_BYTES, SPLAT_BATCH })
  .map(([name, n]) => `pub const ${name}: usize = ${n};\n`).join(''));
writeFileSync(join(out, 'modes.rs'), `const MODES: &[&str] = &${JSON.stringify(X3DWebGPUView.MODES)};\n`);

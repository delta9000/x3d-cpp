// Read the page modules' glyph atlas, buffer layout and stage modes. No browser,
// wasm runtime or GPU is involved. Only the build directory gets a JS tree.
import { cpSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';

const out = process.argv[2];
const site = join(out, 'web');
const source = '../web/web';
cpSync(join(source, 'webgpu'), join(site, 'webgpu'), { recursive: true });
for (const file of ['x3d-webgpu.js', 'builtin-font.js'])
  cpSync(join(source, file), join(site, file));
writeFileSync(join(site, 'package.json'), '{"type":"module"}');
// The page modules import the browser's shaders. build.rs compiles this host's own.
writeFileSync(join(site, 'webgpu/shaders.js'), 'export const SHADERS = {};\n');
const load = file => import(pathToFileURL(join(site, file)));
const { builtinFont } = await load('builtin-font.js');
writeFileSync(join(out, 'atlas.rgba'), builtinFont().atlas.rgba);

const { X3DWebGPUView } = await load('x3d-webgpu.js');
const layout = await load('webgpu/layout.js');
const { BG_BYTES } = await load('webgpu/background.js');
writeFileSync(join(out, 'layout.rs'), Object.entries({ ...layout, BG_BYTES })
  .map(([name, n]) => `pub const ${name}: usize = ${n};\n`).join(''));
writeFileSync(join(out, 'modes.rs'), `const MODES: &[&str] = &${JSON.stringify(X3DWebGPUView.MODES)};\n`);

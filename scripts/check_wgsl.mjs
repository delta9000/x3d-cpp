// Validate what Chromium receives, including WGSL assembled at run time.
// Run after `mise run web` with naga-cli on PATH or NAGA set to its binary.
import { execFileSync, spawnSync } from 'node:child_process';
import fs from 'node:fs';
import http from 'node:http';
import { createRequire } from 'node:module';
import path from 'node:path';

const naga = process.env.NAGA || 'naga';
const version = execFileSync(naga, ['--version'], { encoding: 'utf8' }).trim();
if (version !== '31.0.1') throw new Error(`Expected naga-cli 31.0.1, got ${version}`);

const site = path.resolve(process.env.X3D_WEB_SITE || new URL('../build-web/site', import.meta.url).pathname);
const web = new URL('../examples/web/web/', import.meta.url);
const modules = new Set([...fs.readdirSync(new URL('webgpu/', web)), ...fs.readdirSync(path.join(site, 'webgpu'))]);
const files = ['x3d-webgpu.js'];
for (const name of modules) if (name.endsWith('.js')) files.push(`webgpu/${name}`);
const renderer = files.map(file => {
  const source = fs.readFileSync(new URL(file, web), 'utf8');
  if (source !== fs.readFileSync(path.join(site, file), 'utf8'))
    throw new Error(`Stale ${file}, run mise run web`);
  return source;
}).join('\n');

// Use a fresh page and device. The persistent pixel server caches modules across scenes.
const { chromium } = createRequire(import.meta.url)('playwright');
const mime = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm' };
const server = http.createServer((req, res) => {
  const file = new URL(req.url, 'http://localhost').pathname.slice(1);
  fs.readFile(path.join(site, file), (err, data) => {
    if (err) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': mime[path.extname(file)] || 'application/octet-stream' });
    res.end(data);
  });
});

async function capture() {
  const browser = await chromium.launch({ headless: true,
    args: ['--enable-unsafe-webgpu', '--use-webgpu-adapter=swiftshader', '--enable-features=Vulkan'] });
  try {
    await new Promise((resolve, reject) => {
      server.once('error', reject);
      server.listen(Number(process.env.X3D_WEBGPU_PORT || 0), '127.0.0.1', resolve);
    });
    const page = await browser.newPage();
    page.on('pageerror', e => console.error(e.message));
    await page.addInitScript(() => {
      window.capturedWGSL = [];
      const create = GPUDevice.prototype.createShaderModule;
      GPUDevice.prototype.createShaderModule = function (descriptor) {
        window.capturedWGSL.push({ label: descriptor.label, code: descriptor.code });
        return create.call(this, descriptor);
      };
    });
    await page.goto(`http://127.0.0.1:${server.address().port}/render.html`);
    await page.waitForFunction(() => window.rendererReady === true);
    return await page.evaluate(async () => {
      // The generated diffuse cube triggers capture and irradiance projection.
      // Splats trigger the compute sort. A humanoid's skin triggers the skin pass.
      // MSAA changes volume depth and adds byte resolve.
      // Other pipeline states and entry points reuse these same module sources.
      const scene = `<X3D profile="Full" version="4.1"><Scene>
        <Background skyColor="0 1 0"/>
        <EnvironmentLight><GeneratedCubeMapTexture containerField="diffuseTexture" update="ALWAYS" size="4"/></EnvironmentLight>
        <Shape><Appearance><Material/></Appearance><Box/></Shape>
        <GaussianSplats positions="0 0 0" orientations="0 0 0 1" scales="1 1 1"
          opacities="0.5" sphericalHarmonicsDegree0Coef0="0.25 0.5 0.75"/>
        <VolumeData><PixelTexture3D containerField="voxels" image="1 1 1 1 255"/></VolumeData>
        <HAnimHumanoid name="h"><HAnimJoint DEF="R" name="humanoid_root" containerField="skeleton"
          skinCoordIndex="0 1 2" skinCoordWeight="1 1 1"/><HAnimJoint USE="R" containerField="joints"/>
          <Coordinate DEF="S" containerField="skinCoord" point="0 0 0 1 0 0 0 1 0"/>
          <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2"><Coordinate USE="S"/></IndexedFaceSet></Shape>
        </HAnimHumanoid>
      </Scene></X3D>`;
      for (const samples of [1, 4]) await window.renderScene(scene, location.href, 8, 8, samples);
      return window.capturedWGSL;
    });
  } finally {
    server.close();
    await browser.close();
  }
}

const required = new Set(['surface', 'background', 'clear', 'splat', 'volume', 'volume-msaa',
  'splat-sort', 'capture', 'irradiance', 'resolve', 'skin']);
const sources = new Map();
let failed = 0;
for (const { label, code } of await capture()) {
  if (sources.has(code)) continue;
  sources.set(code, label);
  required.delete(label);
  const result = spawnSync(naga, ['--stdin-file-path', `${label}.wgsl`], { input: code, encoding: 'utf8' });
  if (result.error) throw result.error;
  if (result.status !== 0) {
    console.error(`${label}.wgsl: ${result.stdout}${result.stderr}`);
    failed++;
  }
}
console.log(`Captured: ${[...sources.values()].join(', ')}`);
if (required.size) throw new Error(`Missing distinct WGSL sources: ${[...required].join(', ')}`);
// Each call site currently emits a distinct source. Flag new lazy paths the scene misses.
const sites = renderer.match(/\.createShaderModule\s*\(/g).length;
if (sources.size < sites) throw new Error(`Captured ${sources.size} sources from ${sites} shader creation sites`);
console.log(`naga ${version}: ${sources.size} distinct WGSL modules, ${failed} failed`);
if (failed) process.exitCode = 1;

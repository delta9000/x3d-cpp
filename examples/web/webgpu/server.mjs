// Persistent render server on WebGPU, or on WebGL2 with X3D_WEB_RENDERER=webgl2: one headless Chromium page with the wasm
// runtime loaded; POST /render?w=W&h=H&base=URL with the scene text answers a P6 PPM,
// GET /info the adapter (vendor architecture) and the browser version.
// Serves the staged site (X3D_WEB_SITE, default build-web/site that `mise run web`
// writes); /fs/<absolute path> serves scene resources from disk.
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import { createRequire } from 'node:module';
const require = createRequire(import.meta.url);
const { chromium } = require('playwright');

const WEB = path.resolve(process.env.X3D_WEB_SITE || new URL('../../../build-web/site', import.meta.url).pathname);
const PORT = Number(process.env.X3D_WEBGPU_PORT || 8790);
const MIME = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.wasm': 'application/wasm' };

const RENDERER = process.env.X3D_WEB_RENDERER || 'webgpu';
const ARGS = { webgpu: ['--enable-unsafe-webgpu', '--use-webgpu-adapter=swiftshader', '--enable-features=Vulkan'],
  webgl2: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'] };

const browser = await chromium.launch({ headless: true, args: ARGS[RENDERER] });
browser.on('disconnected', () => { console.error('chromium went away'); process.exit(1); });
const LOCK = `/tmp/x3d_webgpu_${PORT}.lock`;
process.on('exit', () => { try { fs.unlinkSync(LOCK); } catch {} });
for (const sig of ['SIGTERM', 'SIGINT']) process.on(sig, () => process.exit(0));
const page = await browser.newPage();
page.on('console', m => { if (m.type() === 'error' || m.type() === 'warning') console.error('[page]', m.text()); });
page.on('pageerror', e => console.error('[page]', e.message));
// Renders wait until the page has loaded the runtime: the port opens first.
let markReady;
let queue = new Promise(resolve => { markReady = resolve; });
let adapter = '';

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, `http://localhost:${PORT}`);
  if (req.method === 'POST' && url.pathname === '/render') {
    const chunks = []; for await (const c of req) chunks.push(c);
    const text = Buffer.concat(chunks).toString('utf8');
    const w = Number(url.searchParams.get('w') || 64), h = Number(url.searchParams.get('h') || 64);
    const samples = Number(url.searchParams.get('samples') || 1);
    const base = url.searchParams.get('base') || `http://localhost:${PORT}/`;
    const numbers = name => url.searchParams.get(name)?.trim().split(/\s+/).map(Number) ?? null;
    const camera = numbers('camera'), lod = numbers('splatLod');
    const splatLod = lod && { pixels: lod[0], budget: lod[1] };
    const job = queue.then(() => page.evaluate(args => window.renderScene(...args), [text, base, w, h, samples, camera, splatLod]));
    queue = job.catch(() => {});
    try {
      const rgba = Buffer.from(await job, 'base64'), rgb = Buffer.alloc(w * h * 3);
      for (let i = 0, j = 0; i < rgba.length; i += 4, j += 3) { rgb[j] = rgba[i]; rgb[j + 1] = rgba[i + 1]; rgb[j + 2] = rgba[i + 2]; }
      res.writeHead(200, { 'content-type': 'image/x-portable-pixmap' });
      res.end(Buffer.concat([Buffer.from(`P6\n${w} ${h}\n255\n`), rgb]));
    } catch (e) { res.writeHead(500); res.end(String(e.message || e)); }
    return;
  }
  if (url.pathname === '/info') {
    res.writeHead(200, { 'content-type': 'application/json' });
    res.end(JSON.stringify({ adapter, browser: browser.version() }));
    return;
  }
  let file = url.pathname.startsWith('/fs/') ? decodeURIComponent(url.pathname.slice(3))
    : path.join(WEB, decodeURIComponent(url.pathname === '/' ? '/render.html' : url.pathname));
  fs.readFile(file, (err, data) => {
    if (err) { res.writeHead(404); res.end(); return; }
    res.writeHead(200, { 'content-type': MIME[path.extname(file)] || 'application/octet-stream' });
    res.end(data);
  });
});
server.listen(PORT, '127.0.0.1', async () => {
  await page.goto(`http://localhost:${PORT}/render.html?renderer=${RENDERER}`);
  await page.waitForFunction(() => window.rendererReady === true, null, { timeout: 60000 });
  adapter = await page.evaluate(async renderer => {
    if (renderer === 'webgl2') { const gl = new OffscreenCanvas(1, 1).getContext('webgl2'); return gl.getParameter(gl.getExtension('WEBGL_debug_renderer_info').UNMASKED_RENDERER_WEBGL); }
    const a = await navigator.gpu.requestAdapter(); return `${a.info.vendor} ${a.info.architecture}`;
  }, RENDERER);
  markReady();
  console.log(`ready on ${PORT} (${adapter})`);
});

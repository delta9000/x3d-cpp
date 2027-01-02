// Authors' shader programs from the scene to the device: which shader is selected once the GLSL
// has compiled, the WGSL and the uniforms that reach WebGPU, and what happens to refused text.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { fakeCanvas, fakeDevice, page, pumpFrame, standIn } from './harness.mjs';

const { loadRuntime } = await page('x3d.js');
const { WebGPUCanvas } = await page('x3d-webgpu-canvas.js');
const { indexRuns, packAttributes } = await page('webgpu/programs.js');
const { loadGlsl } = await page('webgpu/glsl.js');
const runtime = await loadRuntime();

const VERTEX = `uniform mat4 x3d_ModelViewMatrix, x3d_ProjectionMatrix; attribute vec4 x3d_Vertex;
void main() { gl_PointSize = 8.0; gl_Position = x3d_ProjectionMatrix * x3d_ModelViewMatrix * x3d_Vertex; }`;
const shader = (fragment, fields = '') => `<ComposedShader DEF='S' language='GLSL'>${fields}
  <ShaderPart type='VERTEX'><![CDATA[${VERTEX}]]></ShaderPart>
  <ShaderPart DEF='F' type='FRAGMENT'><![CDATA[${fragment}]]></ShaderPart></ComposedShader>`;
const GAIN = "<field name='gain' type='SFFloat' accessType='inputOutput' value='0.375'/>";
const TINTED = 'uniform float gain; uniform sampler2D image; void main() { gl_FragColor = vec4(gain) + texture2D(image, vec2(0.5)); }';
const world = (shaders, geometry = '<Box/>') =>
  `<X3D profile='Full' version='4.1'><Scene><Shape><Appearance><Material/>${shaders}</Appearance>${geometry}</Shape></Scene></X3D>`;

// Load a world and draw frames until its programs are compiled and selected.
async function show(text, use) {
  const modules = [], pipelines = [], writes = [], errors = [];
  const queue = standIn(), compiler = { done: null };
  const device = fakeDevice({
    createRenderPipelineAsync: async () => compiler.done,
    createShaderModule: d => { modules.push(d); return standIn(); },
    createRenderPipeline: d => { pipelines.push(d); return standIn(); },
    queue: new Proxy({}, { get: (_, key) => key === 'writeBuffer'
      ? (buffer, offset, data, start = 0, size = undefined) => {
        const unit = data.BYTES_PER_ELEMENT ?? 1, bytes = data.buffer ?? data;
        writes.push(new Uint8Array(bytes.slice((data.byteOffset ?? 0) + start * unit, size === undefined ? undefined : (data.byteOffset ?? 0) + (start + size) * unit)));
      } : queue[key] }) });
  const browser = runtime.createBrowser();
  browser.addEventListener('shader', e => errors.push(e.detail.error));
  const canvas = new WebGPUCanvas(fakeCanvas(), device, browser, {});
  try {
    await browser.loadString(text, 'http://localhost/', 'http://localhost/world.x3d');
    for (let i = 0; i < 4; i++) { pumpFrame(); await canvas.view.programsReady(); }
    writes.length = 0;
    pumpFrame();
    const item = [...canvas.view.items.values()][0];
    await use({ item, view: canvas.view, browser, modules, pipelines, writes, errors, compiler });
  } finally { canvas.dispose(); }
}
const floats = bytes => new Float32Array(bytes.buffer, 0, bytes.length >> 2);

test('a program draws once compiled, with its field in the uniforms', () => show(world(shader(TINTED, GAIN)), async t => {
  assert.equal(t.item.program?.program.state, 'valid');
  assert.deepEqual(t.errors, []);
  const authored = t.modules.filter(m => m.label.startsWith('author'));
  assert.deepEqual(authored.map(m => m.label).sort(), ['author fragment', 'author vertex']);
  for (const m of authored) assert.match(m.code, /^diagnostic\(off, derivative_uniformity\);/);
  const { uniformBytes } = t.item.program.program.text;
  const uniforms = t.writes.filter(w => w.length === uniformBytes);
  assert.ok(uniforms.some(w => floats(w).includes(0.375)));
  // Reverse-Z like every other surface.
  assert.ok(t.pipelines.some(p => p.vertex.buffers?.length === 4 && p.depthStencil.depthCompare === 'greater'));

  t.browser.node('S').set('gain', 0.625);
  t.writes.length = 0;
  pumpFrame();
  assert.ok(t.writes.some(w => w.length === uniformBytes && floats(w).includes(0.625)));
}));

test('a refused program reports why and the next shader draws', () =>
  show(world(shader('void main() { gl_FragColor = nope; }').replace("DEF='S'", '') + shader(TINTED, GAIN)), async t => {
    assert.equal(t.item.program?.program.state, 'valid');
    assert.ok(floats(t.writes.find(w => w.length === t.item.program.program.text.uniformBytes)).includes(0.375));
    assert.match(t.errors.join('\n'), /nope/);
  }));

test('without a usable shader the material draws', () => show(world(shader('void main() { gl_FragColor = nope; }')), async t => {
  assert.equal(t.item.program, null);
}));

test('sized points draw as instanced squares', () =>
  show(world(shader(TINTED, GAIN), "<PointSet><Coordinate point='0 0 0 1 0 0 0 1 0'/></PointSet>"), async t => {
    assert.ok(t.item.program.program.text.pointVertex);
    assert.deepEqual(t.item.mesh.runs, [[0, 3]]);
    assert.ok(t.pipelines.some(p => p.primitive.topology === 'triangle-strip' && p.vertex.buffers?.[0]?.stepMode === 'instance'));
  }));

test('a one-shot capture is drawn again once an edited program is compiled', () =>
  show(world(`<RenderedTexture DEF='T' update='NEXT_FRAME_ONLY'><Group containerField='scene'><Shape><Appearance>${
    shader(TINTED, GAIN)}</Appearance><Sphere/></Shape></Group></RenderedTexture>`), async ({ view, browser, compiler }) => {
    const drawn = [], store = view._storeCapture;
    view._storeCapture = function (...args) {
      drawn.push([...this.items.values()].find(it => it.target).program.program.text.fragment.includes('0.25'));
      return store.apply(this, args);
    };
    const { promise, resolve } = Promise.withResolvers();
    compiler.done = promise;
    browser.node('F').set('sourceCode', TINTED.replace('0.5', '0.25'));
    browser.node('S').post('activate', true);
    browser.node('T').set('update', 'NEXT_FRAME_ONLY');
    pumpFrame();
    resolve(null);
    // The part compiles first, then the program.
    for (let i = 0; i < 4; i++) { await view.programsReady(); pumpFrame(); }
    assert.equal(drawn.filter(edited => edited).length, 1);
  }));

test('text the compiler cannot survive is refused and the next one compiles', async () => {
  const wgsl = await loadGlsl({});
  const deep = `#version 450\nvoid main() { float a = ${'('.repeat(100000)}1.0${')'.repeat(100000)}; }`;
  assert.throws(() => wgsl(deep, true), /too large or too deeply nested/);
  assert.match(wgsl('#version 450\nlayout(location = 0) out vec4 c;\nvoid main() { c = vec4(1.0); }', true), /@fragment/);
});

test('attributes interleave up to the vertex size and index lists become runs', () => {
  const packed = packAttributes([
    { name: 'a', components: 1, values: [1, 2] },
    { name: 'a', components: 3, values: [9, 9, 9, 9, 9, 9] },
    { name: 'm', components: 9, values: Array.from({ length: 18 }, (_, i) => i) },
    { name: 'wide', components: 600, values: [] }], 2);
  assert.equal(packed.attributeStride, 10);
  assert.deepEqual([...packed.attributes.keys()], ['a', 'm']);
  assert.deepEqual([...packed.attributeData], [1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 2, 9, 10, 11, 12, 13, 14, 15, 16, 17]);
  assert.deepEqual(packAttributes([], 2), {});
  assert.deepEqual(indexRuns([4, 5, 6, 1, 2, 9]), [[4, 3], [1, 2], [9, 1]]);
});

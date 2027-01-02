// webgl/device.js — the part of the WebGPU API that web/webgpu uses, over WebGL2.
//
// The renderer is the same code on both. Its shaders come from webgl/shaders.js, which
// gen_shaders.py writes from the same Slang source (examples/web/glsl/src/gles.rs lists how each
// WebGPU resource appears in the GLSL). What differs here from a WebGPU device:
// - `webgl2` is true, and there is no compute: the renderer then poses skins, sorts splats and
//   projects irradiance on the CPU, and draws splats as quads.
// - Commands run as they are encoded. The renderer never writes a buffer that an earlier pass of
//   the same frame has read.
// - All storage buffers are ranges of one integer texture, which bounds what they hold together.
// - A multisampled texture can be drawn to, resolved and copied. A shader sees its resolved image.
import { StorageTexture } from './storage.js';
import { ProgramCache } from './programs.js';
import { SHADERS } from './shaders.js';

// Browsers without WebGPU lack its flag objects.
globalThis.GPUBufferUsage ??= { MAP_READ: 1, MAP_WRITE: 2, COPY_SRC: 4, COPY_DST: 8, INDEX: 16, VERTEX: 32, UNIFORM: 64, STORAGE: 128, INDIRECT: 256, QUERY_RESOLVE: 512 };
globalThis.GPUTextureUsage ??= { COPY_SRC: 1, COPY_DST: 2, TEXTURE_BINDING: 4, STORAGE_BINDING: 8, RENDER_ATTACHMENT: 16 };
globalThis.GPUShaderStage ??= { VERTEX: 1, FRAGMENT: 2, COMPUTE: 4 };
globalThis.GPUMapMode ??= { READ: 1, WRITE: 2 };

// Bytes in a texel, and the WebGL internal format, format and type.
const FORMATS = { rgba8unorm: ['RGBA8', 'RGBA', 'UNSIGNED_BYTE'], rgba16float: ['RGBA16F', 'RGBA', 'HALF_FLOAT'],
  rgba32float: ['RGBA32F', 'RGBA', 'FLOAT'],
  depth32float: ['DEPTH_COMPONENT32F', 'DEPTH_COMPONENT', 'FLOAT'] };
const COMPARE = { never: 'NEVER', less: 'LESS', equal: 'EQUAL', 'less-equal': 'LEQUAL', greater: 'GREATER',
  'not-equal': 'NOTEQUAL', 'greater-equal': 'GEQUAL', always: 'ALWAYS' };
const FACTOR = { zero: 'ZERO', one: 'ONE', 'src-alpha': 'SRC_ALPHA', 'one-minus-src-alpha': 'ONE_MINUS_SRC_ALPHA' };
const TOPOLOGY = { 'triangle-list': 'TRIANGLES', 'triangle-strip': 'TRIANGLE_STRIP', 'line-list': 'LINES', 'point-list': 'POINTS' };
const ADDRESS = { repeat: 'REPEAT', 'mirror-repeat': 'MIRRORED_REPEAT', 'clamp-to-edge': 'CLAMP_TO_EDGE' };
const SCALARS = { float32: 'FLOAT', sint32: 'INT', uint32: 'UNSIGNED_INT' };

const extent = ([width, height = 1, layers = 1]) => ({ width, height, layers });
let serial = 0;

class Buffer {
  constructor(device, { size, usage }) {
    const { gl } = device;
    Object.assign(this, { device, size, usage, id: ++serial });
    // A storage buffer's words stay here: the storage texture takes them when a draw needs them.
    if (usage & GPUBufferUsage.STORAGE) this.words = new Uint8Array(Math.ceil(size / 16) * 16);
    this.target = usage & GPUBufferUsage.INDEX ? gl.ELEMENT_ARRAY_BUFFER : usage & GPUBufferUsage.VERTEX ? gl.ARRAY_BUFFER
      : usage & GPUBufferUsage.UNIFORM ? gl.UNIFORM_BUFFER : usage & GPUBufferUsage.MAP_READ ? gl.PIXEL_PACK_BUFFER : 0;
    if (!this.target) return;
    this.handle = gl.createBuffer();
    device._bindBuffer(this);
    // A uniform block reads whole 16-byte rows. New storage is zero.
    gl.bufferData(this.target, Math.ceil(size / 16) * 16, this.target === gl.PIXEL_PACK_BUFFER ? gl.STREAM_READ : gl.DYNAMIC_DRAW);
    device._unbindPack(this);
  }
  async mapAsync() { await this.device._finished(); }
  getMappedRange() {
    const { gl } = this.device, bytes = new Uint8Array(this.size);
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, this.handle);
    gl.getBufferSubData(gl.PIXEL_PACK_BUFFER, 0, bytes);
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
    return bytes.buffer;
  }
  unmap() {}
  destroy() {
    if (this.destroyed) return;
    this.destroyed = true;
    if (this.handle) this.device._forgetBuffer(this);
    if (this.range) this.device.storage.release(this);
    this.words = null;
  }
}

class Texture {
  constructor(device, d) {
    const { gl } = device, { width, height, layers } = extent(d.size);
    if (!FORMATS[d.format]) throw new TypeError(`no texture format ${d.format}`);
    Object.assign(this, { device, width, height, depthOrArrayLayers: layers, format: d.format, mipLevelCount: d.mipLevelCount || 1,
      sampleCount: d.sampleCount || 1, usage: d.usage, id: ++serial, framebuffers: new Set(), depth: d.format === 'depth32float' });
    if (this.sampleCount > 1) {
      this.renderbuffer = gl.createRenderbuffer();
      gl.bindRenderbuffer(gl.RENDERBUFFER, this.renderbuffer);
      gl.renderbufferStorageMultisample(gl.RENDERBUFFER, this.sampleCount, gl[FORMATS[d.format][0]], width, height);
      return;
    }
    // The shaders read every flat texture as an array of layers.
    this.target = d.dimension === '3d' ? gl.TEXTURE_3D : d.textureBindingViewDimension === 'cube' ? gl.TEXTURE_CUBE_MAP : gl.TEXTURE_2D_ARRAY;
    this._allocate(gl[FORMATS[d.format][0]]);
  }
  _allocate(internal) {
    const { device, target } = this, { gl } = device;
    this.handle = gl.createTexture();
    device._bindTexture(0, this);
    if (target === gl.TEXTURE_CUBE_MAP) gl.texStorage2D(target, this.mipLevelCount, internal, this.width, this.height);
    else gl.texStorage3D(target, this.mipLevelCount, internal, this.width, this.height, this.depthOrArrayLayers);
    gl.texParameteri(target, gl.TEXTURE_MIN_FILTER, gl.NEAREST_MIPMAP_NEAREST);
    gl.texParameteri(target, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    this.mips = [0, this.mipLevelCount - 1];   // what TEXTURE_BASE_LEVEL and TEXTURE_MAX_LEVEL are
  }
  createView({ dimension, format = this.format, baseMipLevel = 0, mipLevelCount = this.mipLevelCount - baseMipLevel, baseArrayLayer = 0 } = {}) {
    return { texture: this, dimension, format, baseMipLevel, mipLevelCount, baseArrayLayer };
  }
  destroy() {
    if (this.destroyed) return;
    this.destroyed = true;
    this.device._forgetTexture(this);
    for (const t of [this.resolved, this.srgb]) t?.destroy();
  }
}

class RenderPass {
  constructor(device, { colorAttachments, depthStencilAttachment: depth }) {
    const { gl } = device, [color] = colorAttachments;
    const { texture, baseMipLevel } = (color ?? depth).view;
    Object.assign(this, { device, color, groups: [], offsets: [], vertices: [], width: Math.max(1, texture.width >> baseMipLevel), height: Math.max(1, texture.height >> baseMipLevel) });
    // A pass that only reads the depth samples it, so it is not attached.
    const attached = depth && !depth.depthReadOnly ? depth : null;
    device._bindFramebuffer(gl.DRAW_FRAMEBUFFER, device._framebuffer(color?.view, attached?.view));
    for (const a of [color, attached]) if (a) a.view.texture.drawn = true;
    device._scissor(0, 0, this.width, this.height);
    device._viewport(0, 0, this.width, this.height);
    device.state.pipeline = null;       // the clears below set its masks
    if (color?.loadOp === 'clear') {
      const c = color.clearValue ?? { r: 0, g: 0, b: 0, a: 0 };
      device._colorMask(true);
      gl.clearBufferfv(gl.COLOR, 0, [c.r, c.g, c.b, c.a]);
    }
    if (attached?.depthLoadOp === 'clear') {
      device._depthMask(true);
      gl.clearBufferfv(gl.DEPTH, 0, [attached.depthClearValue]);
    }
  }
  setViewport(x, y, w, h) { this.device._viewport(x, y, w, h); }
  setScissorRect(x, y, w, h) { this.device._scissor(x, y, w, h); }
  setPipeline(p) { this.pipeline = p; }
  setBindGroup(i, group, offsets, start = 0) { this.groups[i] = group; this.offsets[i] = offsets ? offsets[start] : 0; }
  setVertexBuffer(i, buffer) { this.vertices[i] = buffer; }
  setIndexBuffer(buffer) { this.indices = buffer; }
  draw(count, instances = 1, first = 0, firstInstance = 0) {
    if (!count || !instances) return;
    const { gl } = this.device;
    this.device._prepare(this, firstInstance);
    gl.drawArraysInstanced(this.pipeline.topology, first, count, instances);
  }
  drawIndexed(count, instances = 1, first = 0, base = 0, firstInstance = 0) {
    if (!count || !instances) return;
    const { device } = this, { gl } = device;
    device._prepare(this, firstInstance);
    device._bindBuffer(this.indices);
    gl.drawElementsInstanced(this.pipeline.topology, count, gl.UNSIGNED_INT, 4 * first, instances);
  }
  end() {
    const { device, color } = this;
    if (color?.resolveTarget) device._blit(color.view.texture, color.resolveTarget);
  }
}

class CommandEncoder {
  constructor(device) { this.device = device; }
  beginRenderPass(d) { return new RenderPass(this.device, d); }
  copyBufferToBuffer(from, at, to, offset, size) { this.device.queue.writeBuffer(to, offset, from.words, at, size); }
  copyTextureToTexture({ texture: from }, { texture: to, origin = [0, 0, 0] }, size) {
    const { device } = this, { gl } = device, { width, height, layers } = extent(size);
    for (let i = 0; i < layers; i++) {
      device._bindFramebuffer(gl.READ_FRAMEBUFFER, device._framebuffer(from.createView({ baseArrayLayer: i, mipLevelCount: 1 })));
      device._bindTexture(0, to);
      gl.copyTexSubImage3D(to.target, 0, origin[0], origin[1], origin[2] + i, 0, 0, width, height);
    }
  }
  copyTextureToBuffer({ texture }, { buffer, bytesPerRow }, size) {
    const { device } = this, { gl } = device, { width, height } = extent(size);
    device._bindFramebuffer(gl.READ_FRAMEBUFFER, device._framebuffer(texture.createView({ mipLevelCount: 1 })));
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, buffer.handle);
    gl.pixelStorei(gl.PACK_ROW_LENGTH, bytesPerRow / 4);
    gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, 0);
    gl.pixelStorei(gl.PACK_ROW_LENGTH, 0);
    gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
  }
  finish() { return null; }
}

class Queue {
  constructor(device) { this.device = device; }
  /** As in WebGPU, `start` and `length` count elements of a typed array. */
  writeBuffer(buffer, offset, data, start = 0, length = undefined) {
    const { device } = this, { gl } = device, unit = data.BYTES_PER_ELEMENT ?? 1;
    const bytes = data.buffer ? new Uint8Array(data.buffer, data.byteOffset + start * unit, (length ?? data.length - start) * unit)
      : new Uint8Array(data, start, length ?? data.byteLength - start);
    if (!bytes.length) return;
    if (offset + bytes.length > buffer.size) return device._error('a write past the end of a buffer');
    if (buffer.words) {
      buffer.words.set(bytes, offset);
      if (buffer.range) device.storage.write(buffer, offset, bytes.length);
    }
    if (!buffer.handle) return;
    device._bindBuffer(buffer);
    gl.bufferSubData(buffer.target, offset, bytes);
  }
  writeTexture({ texture: t, mipLevel = 0, origin = [0, 0, 0] }, data, { bytesPerRow, rowsPerImage }, size) {
    const { device } = this, { gl } = device, { width, height, layers } = extent(size), [x, y, z = 0] = origin;
    const [, format, type] = FORMATS[t.format], bytes = data instanceof Uint8Array ? data : new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
    device._bindTexture(0, t);
    gl.pixelStorei(gl.UNPACK_ROW_LENGTH, bytesPerRow / 4);
    if (t.target === gl.TEXTURE_CUBE_MAP) for (let i = 0; i < layers; i++)
      gl.texSubImage2D(gl.TEXTURE_CUBE_MAP_POSITIVE_X + z + i, mipLevel, x, y, width, height, gl[format], gl[type], bytes, i * bytesPerRow * (rowsPerImage ?? height));
    else {
      gl.pixelStorei(gl.UNPACK_IMAGE_HEIGHT, rowsPerImage ?? 0);
      gl.texSubImage3D(t.target, mipLevel, x, y, z, width, height, layers, gl[format], gl[type], bytes);
      gl.pixelStorei(gl.UNPACK_IMAGE_HEIGHT, 0);
    }
    gl.pixelStorei(gl.UNPACK_ROW_LENGTH, 0);
  }
  copyExternalImageToTexture({ source }, { texture: t }, size) {
    const { device } = this, { gl } = device, { width, height } = extent(size);
    device._bindTexture(0, t);
    gl.texSubImage3D(t.target, 0, 0, 0, 0, width, height, 1, gl.RGBA, gl.UNSIGNED_BYTE, source);
  }
  submit() { this.device._present(); this.device._check(); }
  onSubmittedWorkDone() { return this.device._finished(); }
}

/** A WebGL2 context with the interface of a GPUDevice. */
export class WebGL2Device extends EventTarget {
  constructor(gl) {
    super();
    if (!gl.getExtension('EXT_color_buffer_float') && !gl.getExtension('EXT_color_buffer_half_float'))
      throw new Error('its WebGL2 cannot draw to floating-point textures');
    Object.assign(this, { gl, webgl2: true, queue: new Queue(this), scopes: [], framebuffers: new Map(), state: {}, units: [], blocks: [], samplers: [] });
    gl.getExtension('OES_texture_float_linear');
    this.anisotropic = gl.getExtension('EXT_texture_filter_anisotropic');
    // Depth runs from 1 at the near plane to 0. Only with this does it keep its precision.
    this.features = new Set(gl.getExtension('EXT_color_buffer_float') && gl.getExtension('EXT_float_blend') ? ['float32-blendable'] : []);
    this.clip = gl.getExtension('EXT_clip_control');
    this.clip?.clipControlEXT(this.clip.LOWER_LEFT_EXT, this.clip.ZERO_TO_ONE_EXT);
    const get = name => gl.getParameter(gl[name]);
    for (const row of ['PACK', 'UNPACK']) gl.pixelStorei(gl[`${row}_ALIGNMENT`], 1);
    gl.pixelStorei(gl.UNPACK_COLORSPACE_CONVERSION_WEBGL, gl.NONE);
    this.storage = new StorageTexture(this);
    this.programs = new ProgramCache(gl, !!this.clip);
    const storage = this.storage.maxBytes, side = get('MAX_TEXTURE_SIZE');
    this.limits = { maxBufferSize: storage, maxStorageBufferBindingSize: storage, maxStorageBuffersPerShaderStage: 16,
      maxTextureDimension2D: Math.min(side, get('MAX_RENDERBUFFER_SIZE')), maxTextureDimension3D: get('MAX_3D_TEXTURE_SIZE'),
      maxTextureArrayLayers: get('MAX_ARRAY_TEXTURE_LAYERS') };
    this.vertexArray = gl.createVertexArray();
    gl.bindVertexArray(this.vertexArray);
    this.enabled = new Set(); this.divisors = [];
    gl.enable(gl.SCISSOR_TEST); gl.enable(gl.DEPTH_TEST);
    this.lost = new Promise(resolve => gl.canvas.addEventListener('webglcontextlost', () => {
      this.gone = true;
      resolve({ reason: this.destroyed ? 'destroyed' : 'unknown', message: 'the browser dropped the WebGL2 context' });
    }, { once: true }));
  }
  destroy() {
    if (this.destroyed) return;
    this.destroyed = true;
    this.gl.getExtension('WEBGL_lose_context')?.loseContext();
  }

  // ---- objects ----
  createBuffer(d) { return new Buffer(this, d); }
  createTexture(d) { return new Texture(this, d); }
  createBindGroupLayout() { return {}; }
  createPipelineLayout() { return {}; }
  createBindGroup({ entries }) { const group = []; for (const { binding, resource } of entries) group[binding] = resource; return group; }
  createCommandEncoder() { return new CommandEncoder(this); }
  /** `label` names one of the renderer's modules. An author's stage has its GLSL in `code`.
   *  A shader reads a multisampled texture resolved, so an -msaa module is the one without. */
  createShaderModule({ label, code }) {
    const module = SHADERS[label?.replace('-msaa', '')];
    return { text: entry => module ? module[entry] : code };
  }
  createSampler(d) {
    const { gl, anisotropic } = this, s = gl.createSampler();
    const set = (name, value) => gl.samplerParameteri(s, gl[name], value);
    for (const [axis, k] of [['S', 'U'], ['T', 'V'], ['R', 'W']]) set(`TEXTURE_WRAP_${axis}`, gl[ADDRESS[d[`addressMode${k}`] ?? 'clamp-to-edge']]);
    set('TEXTURE_MAG_FILTER', gl[(d.magFilter ?? 'nearest').toUpperCase()]);
    set('TEXTURE_MIN_FILTER', gl[`${d.minFilter ?? 'nearest'}_MIPMAP_${d.mipmapFilter ?? 'nearest'}`.toUpperCase()]);
    if (anisotropic && d.maxAnisotropy > 1)
      gl.samplerParameterf(s, anisotropic.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(d.maxAnisotropy, gl.getParameter(anisotropic.MAX_TEXTURE_MAX_ANISOTROPY_EXT)));
    return { sampler: s };
  }
  _describe({ vertex, fragment, primitive = {}, depthStencil }) {
    const { gl } = this, target = fragment?.targets[0], blend = target?.blend;
    const stage = s => s && this.programs.text(s.module.text(s.entryPoint), s.constants);
    const factors = blend && [blend.color, blend.alpha].flatMap(b => [gl[FACTOR[b.srcFactor]], gl[FACTOR[b.dstFactor]]]);
    return { program: this.programs.start(stage(vertex), stage(fragment)), blend: factors, colors: !!target && target.writeMask !== 0,
      topology: gl[TOPOLOGY[primitive.topology ?? 'triangle-list']], cull: primitive.cullMode === 'back',
      // The image is upside down to WebGL, which turns every triangle around.
      front: primitive.frontFace === 'cw' ? gl.CCW : gl.CW,
      compare: gl[COMPARE[depthStencil?.depthCompare ?? 'always']], depthWrite: !!depthStencil?.depthWriteEnabled,
      slope: depthStencil?.depthBiasSlopeScale ?? 0, buffers: (vertex.buffers ?? []).map(b => b && { stride: b.arrayStride,
        divisor: b.stepMode === 'instance' ? 1 : 0, attributes: b.attributes.map(({ shaderLocation, offset, format }) => {
          const [scalar, count = '1'] = format.split('x');
          return { location: shaderLocation, offset, size: Number(count), type: gl[SCALARS[scalar]], integer: scalar !== 'float32' };
        }) }), getBindGroupLayout: () => ({}) };
  }
  createRenderPipeline(d) { return this._describe(d); }
  async createRenderPipelineAsync(d) {
    const pipeline = this._describe(d);
    await this.programs.ready(pipeline.program);
    return pipeline;
  }

  // ---- errors ----
  pushErrorScope() { this.scopes.push(null); }
  async popErrorScope() { return this.scopes.pop(); }
  _error(message) {
    if (this.scopes.length) this.scopes[this.scopes.length - 1] ??= { message };
    else this.dispatchEvent(Object.assign(new Event('uncapturederror'), { error: { message } }));
  }
  /** With `checked`, reports WebGL errors after each submit. Asking for them waits for the GPU process. */
  _check() {
    if (!this.checked) return;
    const error = this.gl.getError();
    if (error && error !== this.gl.CONTEXT_LOST_WEBGL) this._error(`WebGL error 0x${error.toString(16)}`);
  }

  // ---- state, set only where it changes ----
  _bindBuffer(b) {
    if (b.target !== this.gl.ELEMENT_ARRAY_BUFFER && b.target !== this.gl.ARRAY_BUFFER) return this.gl.bindBuffer(b.target, b.handle);
    if (this.state[b.target] === b.id) return;
    this.state[b.target] = b.id;
    this.gl.bindBuffer(b.target, b.handle);
  }
  _unbindPack(b) { if (b.target === this.gl.PIXEL_PACK_BUFFER) this.gl.bindBuffer(b.target, null); }
  _forgetBuffer(b) {
    if (this.state[b.target] === b.id) this.state[b.target] = 0;
    this.blocks.forEach((bound, i) => { if (bound?.buffer === b) this.blocks[i] = null; });
    this.gl.deleteBuffer(b.handle);
  }
  _bindTexture(unit, t) {
    const { gl } = this;
    if (this.units[unit] === t) { if (unit === 0) this._activate(0); return; }
    this._activate(unit);
    const previous = this.units[unit];
    if (previous && previous.target !== t.target) gl.bindTexture(previous.target, null);
    this.units[unit] = t;
    gl.bindTexture(t.target, t.handle);
  }
  _activate(unit) { if (this.state.unit !== unit) { this.state.unit = unit; this.gl.activeTexture(this.gl.TEXTURE0 + unit); } }
  _forgetTexture(t) {
    const { gl } = this;
    for (const key of t.framebuffers) {
      const f = this.framebuffers.get(key);
      if (!f) continue;
      this.framebuffers.delete(key);
      for (const target of [gl.READ_FRAMEBUFFER, gl.DRAW_FRAMEBUFFER]) if (this.state[target] === f) this.state[target] = undefined;
      gl.deleteFramebuffer(f);
    }
    this.units.forEach((bound, i) => { if (bound === t) this.units[i] = undefined; });
    if (t.renderbuffer) gl.deleteRenderbuffer(t.renderbuffer); else gl.deleteTexture(t.handle);
  }
  _bindFramebuffer(target, f) { if (this.state[target] !== f) { this.state[target] = f; this.gl.bindFramebuffer(target, f); } }
  _framebuffer(color, depth) {
    const { gl } = this, name = v => v ? `${v.texture.id}.${v.baseMipLevel}.${v.baseArrayLayer}` : '';
    const key = `${name(color)},${name(depth)}`;
    let f = this.framebuffers.get(key);
    if (f) return f;
    this.framebuffers.set(key, f = gl.createFramebuffer());
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, f);
    for (const v of [color, depth]) if (v) {
      const { texture: t, baseMipLevel, baseArrayLayer } = v, at = t.depth ? gl.DEPTH_ATTACHMENT : gl.COLOR_ATTACHMENT0;
      t.framebuffers.add(key);
      if (t.renderbuffer) gl.framebufferRenderbuffer(gl.DRAW_FRAMEBUFFER, at, gl.RENDERBUFFER, t.renderbuffer);
      else if (t.target === gl.TEXTURE_CUBE_MAP) gl.framebufferTexture2D(gl.DRAW_FRAMEBUFFER, at, gl.TEXTURE_CUBE_MAP_POSITIVE_X + baseArrayLayer, t.handle, baseMipLevel);
      else gl.framebufferTextureLayer(gl.DRAW_FRAMEBUFFER, at, t.handle, baseMipLevel, baseArrayLayer);
    }
    return f;
  }
  _viewport(x, y, w, h) {
    const s = this.state;
    if (s.vx === x && s.vy === y && s.vw === w && s.vh === h) return;
    s.vx = x; s.vy = y; s.vw = w; s.vh = h;
    this.gl.viewport(x, y, w, h);
  }
  _scissor(x, y, w, h) {
    const s = this.state;
    if (s.sx === x && s.sy === y && s.sw === w && s.sh === h) return;
    s.sx = x; s.sy = y; s.sw = w; s.sh = h;
    this.gl.scissor(x, y, w, h);
  }
  _colorMask(on) { if (this.state.colors !== on) { this.state.colors = on; this.gl.colorMask(on, on, on, on); } }
  _depthMask(on) { if (this.state.depthWrite !== on) { this.state.depthWrite = on; this.gl.depthMask(on); } }
  _usePipeline(p) {
    const { gl, state: s } = this;
    if (s.pipeline === p) return;
    s.pipeline = p;
    if (s.program !== p.program) { s.program = p.program; gl.useProgram(p.program.handle); }
    this._colorMask(p.colors); this._depthMask(p.depthWrite);
    gl.depthFunc(p.compare);
    if (p.cull) { gl.enable(gl.CULL_FACE); gl.frontFace(p.front); } else { gl.disable(gl.CULL_FACE); gl.frontFace(p.front); }
    if (p.blend) { gl.enable(gl.BLEND); gl.blendFuncSeparate(...p.blend); } else gl.disable(gl.BLEND);
    if (p.slope) { gl.enable(gl.POLYGON_OFFSET_FILL); gl.polygonOffset(p.slope, 0); } else gl.disable(gl.POLYGON_OFFSET_FILL);
  }

  // ---- a draw ----
  _prepare({ pipeline: p, groups, offsets, vertices }, firstInstance) {
    const { gl } = this, { program } = p;
    const error = this.programs.link(program);
    if (error) { if (!program.reported) { program.reported = true; this._error(error); } }
    // Storage first: a buffer that moves to a larger texture changes what the uniforms say.
    for (const s of program.storage) this.storage.place(groups[s.group][s.binding].buffer);
    this._usePipeline(p);
    for (const s of program.storage) {
      const { buffer, size } = groups[s.group][s.binding], bytes = size ?? buffer.size;
      if (s.texel !== buffer.range.start) gl.uniform1ui(s.texelAt, s.texel = buffer.range.start);
      if (s.bytes !== bytes) gl.uniform1ui(s.bytesAt, s.bytes = bytes);
    }
    for (const { group, binding, point } of program.blocks) {
      const { buffer, offset = 0, size } = groups[group][binding], at = offset + offsets[group], bound = this.blocks[point];
      const bytes = Math.ceil((size ?? buffer.size - at) / 16) * 16;
      if (bound && bound.buffer === buffer && bound.at === at && bound.bytes === bytes) continue;
      this.blocks[point] = { buffer, at, bytes };
      gl.bindBufferRange(gl.UNIFORM_BUFFER, point, buffer.handle, at, bytes);
    }
    for (const { group, binding, unit } of program.textures) this._sample(unit, groups[group][binding], groups[group][binding + 1]?.sampler ?? null);
    if (program.storage.length) this.storage.bind(program.storageUnit);
    if (program.firstInstance) gl.uniform1ui(program.firstInstance, firstInstance);
    this._attributes(p, vertices, firstInstance);
  }
  _sample(unit, view, sampler) {
    const { gl } = this;
    let { texture: t } = view;
    if (t.sampleCount > 1) t = this._resolved(t);
    else if (view.format === 'rgba8unorm-srgb') t = this._srgb(t);
    this._bindTexture(unit, t);
    const first = view.baseMipLevel, last = first + view.mipLevelCount - 1;
    if (t.mips[0] !== first || t.mips[1] !== last) {
      this._activate(unit);
      t.mips = [first, last];
      gl.texParameteri(t.target, gl.TEXTURE_BASE_LEVEL, first);
      gl.texParameteri(t.target, gl.TEXTURE_MAX_LEVEL, last);
    }
    if (this.samplers[unit] !== sampler) gl.bindSampler(unit, this.samplers[unit] = sampler);
  }
  _attributes({ buffers, program }, vertices, firstInstance) {
    const { gl, state: s } = this;
    // The layout of the last draw holds for this one when its buffers and first instance do.
    if (s.layout === buffers && s.first === firstInstance && s.streams.every((b, i) => b === (buffers[i] ? vertices[i] : null)) && s.attributes === program.attributes) return;
    s.layout = buffers; s.first = firstInstance; s.attributes = program.attributes;
    s.streams = buffers.map((b, i) => b ? vertices[i] : null);
    const used = new Set();
    buffers.forEach((b, i) => {
      if (!b) return;
      for (const { location, offset, size, type, integer } of b.attributes) {
        if (!program.attributes.has(location)) continue;
        // A stream without a stride is the renderer's zeros.
        if (!b.stride) { if (integer) gl[type === gl.INT ? 'vertexAttribI4i' : 'vertexAttribI4ui'](location, 0, 0, 0, 0); else gl.vertexAttrib4f(location, 0, 0, 0, 0); continue; }
        used.add(location);
        this._bindBuffer(vertices[i]);
        const at = offset + (b.divisor ? firstInstance * b.stride : 0);
        if (integer) gl.vertexAttribIPointer(location, size, type, b.stride, at); else gl.vertexAttribPointer(location, size, type, false, b.stride, at);
        if (this.divisors[location] !== b.divisor) gl.vertexAttribDivisor(location, this.divisors[location] = b.divisor);
        if (!this.enabled.has(location)) { this.enabled.add(location); gl.enableVertexAttribArray(location); }
      }
    });
    for (const location of this.enabled) if (!used.has(location)) { this.enabled.delete(location); gl.disableVertexAttribArray(location); }
  }

  // ---- images ----
  _blit(from, view) {
    const { gl } = this, { width, height } = from, mask = from.depth ? gl.DEPTH_BUFFER_BIT : gl.COLOR_BUFFER_BIT;
    const plain = { texture: from, baseMipLevel: 0, baseArrayLayer: 0 };
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, from.depth ? this._framebuffer(null, view) : this._framebuffer(view));
    this._bindFramebuffer(gl.READ_FRAMEBUFFER, from.depth ? this._framebuffer(null, plain) : this._framebuffer(plain));
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, from.depth ? this._framebuffer(null, view) : this._framebuffer(view));
    this._scissor(0, 0, width, height);
    gl.blitFramebuffer(0, 0, width, height, 0, 0, width, height, mask, gl.NEAREST);
    view.texture.drawn = true;
  }
  /** What a shader sees of a multisampled texture. */
  _resolved(t) {
    const { gl } = this, draw = this.state[gl.DRAW_FRAMEBUFFER], { sx, sy, sw, sh } = this.state;
    t.resolved ??= this.createTexture({ size: [t.width, t.height], format: t.format, usage: t.usage });
    if (!t.drawn) return t.resolved;
    this._blit(t, t.resolved.createView());
    t.drawn = false;
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, draw);
    this._scissor(sx, sy, sw, sh);
    return t.resolved;
  }
  /** The same bytes in a texture that decodes them from sRGB. */
  _srgb(t) {
    if (t.srgb && !t.drawn) return t.srgb;
    const { gl } = this, draw = this.state[gl.DRAW_FRAMEBUFFER];
    if (!t.srgb) {
      t.srgb = Object.assign(Object.create(Texture.prototype), { ...t, srgb: null, id: ++serial, framebuffers: new Set() });
      t.srgb._allocate(gl.SRGB8_ALPHA8);
    }
    const copy = t.srgb;
    t.drawn = false;
    const bytes = gl.createBuffer();
    for (let level = 0; level < t.mipLevelCount; level++) for (let layer = 0; layer < t.depthOrArrayLayers; layer++) {
      const w = Math.max(1, t.width >> level), h = Math.max(1, t.height >> level);
      this._bindFramebuffer(gl.READ_FRAMEBUFFER, this._framebuffer({ texture: t, baseMipLevel: level, baseArrayLayer: layer }));
      gl.bindBuffer(gl.PIXEL_PACK_BUFFER, bytes);
      gl.bufferData(gl.PIXEL_PACK_BUFFER, 4 * w * h, gl.STREAM_COPY);
      gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, 0);
      gl.bindBuffer(gl.PIXEL_PACK_BUFFER, null);
      gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, bytes);
      this._bindTexture(0, copy);
      if (t.target === gl.TEXTURE_CUBE_MAP) gl.texSubImage2D(gl.TEXTURE_CUBE_MAP_POSITIVE_X + layer, level, 0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, 0);
      else gl.texSubImage3D(t.target, level, 0, 0, layer, w, h, 1, gl.RGBA, gl.UNSIGNED_BYTE, 0);
      gl.bindBuffer(gl.PIXEL_UNPACK_BUFFER, null);
    }
    gl.deleteBuffer(bytes);
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, draw);
    return copy;
  }
  /** The RGBA bytes of one layer, now. Waits for the GPU. */
  readLayer(texture, layer, width, height) {
    const { gl } = this, bytes = new Uint8Array(4 * width * height);
    this._bindFramebuffer(gl.READ_FRAMEBUFFER, this._framebuffer({ texture, baseMipLevel: 0, baseArrayLayer: layer }));
    gl.readPixels(0, 0, width, height, gl.RGBA, gl.UNSIGNED_BYTE, bytes);
    return bytes;
  }

  // ---- the canvas ----
  /** The interface of a GPUCanvasContext on the canvas of this device's context. */
  canvasContext() {
    const { canvas } = this.gl;
    return { configure() {}, getCurrentTexture: () => {
      if (!this.image || this.image.width !== canvas.width || this.image.height !== canvas.height) {
        this.image?.destroy();
        this.image = this.createTexture({ size: [canvas.width, canvas.height], format: 'rgba8unorm', usage: GPUTextureUsage.RENDER_ATTACHMENT });
      }
      this.acquired = true;
      return this.image;
    } };
  }
  // The first row of the image is the top of the canvas and the last row of its framebuffer.
  _present() {
    if (!this.acquired) return;
    this.acquired = false;
    const { gl, image: { width: w, height: h } } = this;
    this._bindFramebuffer(gl.READ_FRAMEBUFFER, this._framebuffer(this.image.createView()));
    this._bindFramebuffer(gl.DRAW_FRAMEBUFFER, null);
    this._scissor(0, 0, w, h); this._colorMask(true); this.state.pipeline = null;
    gl.blitFramebuffer(0, 0, w, h, 0, h, w, 0, gl.COLOR_BUFFER_BIT, gl.NEAREST);
  }
  /** Resolves when the GPU has run every command so far. */
  async _finished() {
    const { gl } = this, sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
    gl.flush();
    while (!this.gone) {
      const status = gl.clientWaitSync(sync, 0, 0);
      if (status !== gl.TIMEOUT_EXPIRED) break;
      await new Promise(resolve => setTimeout(resolve, 1));
    }
    gl.deleteSync(sync);
  }
}

/** A device that draws in `canvas`, or only offscreen without one. */
export function createWebGL2Device(canvas = new OffscreenCanvas(1, 1)) {
  const gl = canvas.getContext('webgl2', { alpha: false, antialias: false, depth: false, powerPreference: 'high-performance' });
  if (!gl) throw new Error('it offers no WebGL2 either');
  return new WebGL2Device(gl);
}

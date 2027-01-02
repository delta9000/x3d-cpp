// webgl/programs.js — compiled and linked GLSL. The names in the text say where its resources are
// bound (examples/web/glsl/src/gles.rs).

const EMPTY_FRAGMENT = '#version 300 es\nvoid main() {}\n';
const ADJUSTED = 'gl_Position.yz = vec2(-gl_Position.y, gl_Position.z * 2.0 - gl_Position.w);';

export class ProgramCache {
  /** With `zeroToOne` the context keeps WebGPU's depth range, and the shaders need not convert it. */
  constructor(gl, zeroToOne) {
    Object.assign(this, { gl, zeroToOne, stages: new Map(), programs: new Map(), parallel: gl.getExtension('KHR_parallel_shader_compile') });
  }
  /** The text with the pipeline's constants, which are overrides in WGSL. */
  text(source, constants = {}) {
    for (const [name, value] of Object.entries(constants))
      source = source.replace(new RegExp(`(\\bspec_${name}_value = )[^;]+;`), `$1${value};`);
    return this.zeroToOne ? source.replaceAll(ADJUSTED, 'gl_Position.y = -gl_Position.y;') : source;
  }
  _stage(type, text) {
    let shader = this.stages.get(text);
    if (shader) return shader;
    const { gl } = this;
    this.stages.set(text, shader = gl.createShader(type));
    gl.shaderSource(shader, text); gl.compileShader(shader);
    return shader;
  }
  /** Starts a program. Asking WebGL about it waits for the compiler, so that is left to `link`. */
  start(vertex, fragment = EMPTY_FRAGMENT) {
    const { gl } = this, key = `${vertex}\0${fragment}`;
    let p = this.programs.get(key);
    if (p) return p;
    const shaders = [this._stage(gl.VERTEX_SHADER, vertex), this._stage(gl.FRAGMENT_SHADER, fragment)];
    this.programs.set(key, p = { handle: gl.createProgram(), shaders, texts: [vertex, fragment], storage: [], blocks: [], textures: [], attributes: new Set() });
    for (const s of shaders) gl.attachShader(p.handle, s);
    gl.linkProgram(p.handle);
    return p;
  }
  /** Resolves when `p` has linked, or rejects with the compiler's messages. */
  async ready(p) {
    const { gl, parallel } = this;
    while (parallel && !gl.isContextLost() && !gl.getProgramParameter(p.handle, parallel.COMPLETION_STATUS_KHR)) await new Promise(resolve => setTimeout(resolve, 4));
    const error = this.link(p);
    if (error) throw new Error(error);
  }
  /** Finds the resources of `p` once. Returns what is wrong with it, if anything. */
  link(p) {
    if (p.linked) return p.error;
    const { gl } = this, { handle } = p;
    p.linked = true;
    if (!gl.getProgramParameter(handle, gl.LINK_STATUS)) {
      const logs = p.shaders.map(s => gl.getShaderInfoLog(s)).filter(Boolean);
      return p.error = (logs.join('\n') || gl.getProgramInfoLog(handle) || 'the program does not link').replaceAll('\0', '').trim();
    }
    gl.useProgram(handle);
    const place = name => name.match(/_group_(\d+)_binding_(\d+)_/)?.slice(1).map(Number);
    let unit = 1;   // unit 0 is where textures are written
    for (let i = 0; i < gl.getProgramParameter(handle, gl.ACTIVE_UNIFORMS); i++) {
      const { name } = gl.getActiveUniform(handle, i), at = gl.getUniformLocation(handle, name), texel = name.match(/^storage_(\d+)_(\d+)_(?:texel|bytes)$/);
      if (name === 'storage_words') { p.storageUnit = unit; gl.uniform1i(at, unit++); }
      else if (name.startsWith('naga_vs_first_instance')) p.firstInstance = at;
      else if (texel) {
        const [group, binding] = texel.slice(1).map(Number);
        if (!p.storage.some(s => s.group === group && s.binding === binding))
          p.storage.push({ group, binding, texel: 0, bytes: 0, ...Object.fromEntries(['texel', 'bytes'].map(k => [`${k}At`, gl.getUniformLocation(handle, `storage_${group}_${binding}_${k}`)])) });
      } else if (at && place(name)) {
        const [group, binding] = place(name);
        // The stages have a name each for a texture they share.
        const shared = p.textures.find(t => t.group === group && t.binding === binding);
        gl.uniform1i(at, shared?.unit ?? unit);
        if (!shared) p.textures.push({ group, binding, unit: unit++ });
      }
    }
    for (const text of p.texts) for (const [, block, instance] of text.matchAll(/uniform (\w+) \{ uvec4 (\w+)\[/g)) {
      const index = gl.getUniformBlockIndex(handle, block);
      if (index === gl.INVALID_INDEX) continue;
      const [group, binding] = place(instance), point = p.blocks.length;
      gl.uniformBlockBinding(handle, index, point);
      p.blocks.push({ group, binding, point });
    }
    for (let i = 0; i < gl.getProgramParameter(handle, gl.ACTIVE_ATTRIBUTES); i++) {
      const { name, type } = gl.getActiveAttrib(handle, i), location = gl.getAttribLocation(handle, name);
      const columns = { [gl.FLOAT_MAT2]: 2, [gl.FLOAT_MAT3]: 3, [gl.FLOAT_MAT4]: 4 }[type] ?? 1;
      if (location >= 0) for (let c = 0; c < columns; c++) p.attributes.add(location + c);
    }
    return undefined;
  }
}

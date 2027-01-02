// glsl.js — GLSL to WGSL for authors' shaders, by naga compiled to WebAssembly (examples/web/glsl),
// or to GLSL ES for a WebGL2 device. Fetched when the first world with a shader asks for it.
const compiled = {};

async function fetchModule(path) {
  const url = new URL(path, import.meta.url), response = await fetch(url);
  if (!response.ok) throw new Error(`${url.pathname}: HTTP ${response.status}`);
  return WebAssembly.compile(await response.arrayBuffer());
}

/** Resolves to `translate(text, fragment)`, which returns what createShaderModule takes for one
 *  stage or throws its error. */
export async function loadGlsl(device) {
  const path = device.webgl2 ? '../webgl/glsl.wasm' : './glsl.wasm';
  // texture() and dFdx() are allowed anywhere in GLSL. WGSL wants uniform control flow or this line.
  const header = device.webgl2 ? '' : 'diagnostic(off, derivative_uniformity);\n';
  // A failed download is tried again by the next program.
  const module = await (compiled[path] ??= fetchModule(path).catch(e => { compiled[path] = undefined; throw e; }));
  let instance = await WebAssembly.instantiate(module);
  return (text, fragment) => {
    const bytes = new TextEncoder().encode(text);
    instance ??= new WebAssembly.Instance(module);
    const { memory, input, translate, output, output_length } = instance.exports;
    try {
      const at = input(bytes.length);      // first: it can grow the memory, which replaces the buffer
      new Uint8Array(memory.buffer, at, bytes.length).set(bytes);
      const ok = translate(fragment ? 1 : 0);
      const result = new TextDecoder().decode(new Uint8Array(memory.buffer, output(), output_length()));
      if (ok) return header + result;
      throw new Error(result);
    } catch (e) {
      // A trap leaves the instance unusable.
      if (!(e instanceof WebAssembly.RuntimeError)) throw e;
      instance = undefined;
      throw new Error('the shader is too large or too deeply nested to compile');
    }
  };
}

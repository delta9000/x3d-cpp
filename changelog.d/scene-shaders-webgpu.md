### Added

- The browser and native wgpu renderers draw authors' GLSL shaders
  (ComposedShader and ProgramShader). A shader that does not compile, or that has
  geometry or tessellation parts, gives way to the next shader in the Appearance or to
  the material. The browser downloads 0.28 MB more for worlds with shaders. Building the
  browser viewer now needs Rust with the `wasm32-unknown-unknown` target.
- `x3d_shader_translate` (C API 7.9) and `translateShader` rewrite authors' GLSL for
  WebGPU, wgpu and Vulkan, and `x3d_session_shader_uniforms` fills the uniform buffer.
  A shader validator can answer `X3D_SHADER_PENDING` while its compiler works.
- Shaders written for X_ITE, Castle Model Viewer and X3DOM find their uniforms and
  vertex attributes under the names those browsers use.

### Changed

- Textures in shader fields are sampled as stored. The CPU and OpenGL example
  renderers decoded them from sRGB, which darkened colours and changed data such as normal maps.

### Fixed

- The OpenGL example renderer transposed SFMatrix3f and SFMatrix4f shader fields.

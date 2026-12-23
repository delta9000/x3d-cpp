### Changed

- The shaders of the WebGPU and native wgpu renderers are written in Slang and
  compiled to WGSL at build time. A host selects options in
  `examples/web/shaders/modules.json` instead of patching shader text. Building
  either renderer needs `slangc`, which `mise install` provides.

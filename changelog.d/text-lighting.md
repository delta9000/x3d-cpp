### Fixed

- Text takes lights, `emissiveColor`, specular, fog and `backMaterial` in the CPU, WebGPU
  and wgpu renderers. Untextured Text was drawn in its flat diffuse colour, so letters with
  only an emissive colour were black.

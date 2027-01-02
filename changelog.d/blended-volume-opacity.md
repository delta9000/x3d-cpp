### Fixed

- A `BlendedVolumeStyle` with no style before it blends the volume's own voxels
  with the default `OpacityMapVolumeStyle` applied, as the standard says. It
  used their alpha, so a volume without an alpha channel counted as opaque
  everywhere. The CPU, OpenGL, WebGPU and wgpu renderers all follow.

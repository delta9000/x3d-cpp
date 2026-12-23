### Added

- `x3d2svg` draws through an OrthoViewpoint and follows an animated Viewpoint
  with `--animate`. It used a perspective view fixed at the first frame.
- `x3d_poc_renderer --help` and `x3d-wgpu --help`.
- `X3D_POC_OSMESA=1` works with `x3d_poc_renderer --animate`, so frames can be
  captured without a display.

### Changed

- `examples/02_extract_render_feed.cpp` attaches the built-in behaviors and
  animates its scene, so its deltas show a change.

### Fixed

- `x3d_cpu_raster` and `x3d_poc_renderer` load the textures of an Inline from
  the Inline's own directory. They looked beside the main scene. The CPU
  rasterizer names each texture that does not load.
- The skybox gallery scenes of the CPU rasterizer show their skybox again. They
  moved to `examples/cpu_raster/assets/skybox_pbr.x3d` and
  `lion_head_garden.x3d`, above the images they use.
- `x3d_poc_renderer` rejects unknown options and exits 1 when it cannot write a
  screenshot or frame. `x3d_cpu_raster` names the reason when it rejects
  `--camera` or `--splat-lod` values.

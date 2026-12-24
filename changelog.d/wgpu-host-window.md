### Added

- The [native wgpu host](docs/wiki/reference/examples/wgpu-host.md#drawing-a-window)
  draws a world in a window: `WorldView` gives every layer the world's own
  camera in the shape of its viewport, and takes images that arrive late.
  `Mode::Smooth` draws live frames with four samples per pixel.

### Changed

- The wgpu host runs worlds with the `x3d` crate. `Document::parse` and
  `Document::start` are safe and take `x3d::Cancel` and `x3d::SessionOptions`,
  and building it needs `X3D_C_LIB_DIR`.

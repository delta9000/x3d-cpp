### Changed

- `x3d-wgpu` and the desktop browser build without the Slang compiler, Node and Python. The native
  host's compiled shaders are in the repository; `mise run wgpu-gen` writes them again after a
  shader change.

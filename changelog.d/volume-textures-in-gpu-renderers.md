### Added

- The web viewer reads the volume files of an `ImageTexture3D` (NRRD, DICOM,
  `.vol` and DDS), on a material, in an author's shader and as the voxels of a
  volume. It used to draw them white, or draw no volume.

### Fixed

- The OpenGL, WebGPU and native wgpu renderers read the 3D texture coordinates
  that a texture names. They used the first set of the mesh for every texture.
- The WebGPU and native wgpu renderers draw a 3D texture whose stacked slices
  are taller than one GPU texture can be.

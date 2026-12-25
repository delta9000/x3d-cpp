### Added

- The desktop browser comes with 17 [example worlds](docs/wiki/reference/desktop-browser.md#example-worlds),
  from materials and shadows to physics, volumes, splats and a globe. They are on the start
  page and in the Menu, and a row above each leads to the next.
- The desktop browser runs rigid body physics.
- `x3d_voxels_decode` reads NRRD, DDS, DICOM and `.vol` volume files (C ABI minor 27).

### Fixed

- In the desktop browser the keys move the user as soon as a world opens, and after a click on
  a button, without a click on the world first.
- The wgpu renderer and the desktop browser show the volume files of an ImageTexture3D.

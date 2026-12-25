### Added

- `x3d_mesh_texcoord_weights_at` in the C API (minor 29), and
  `MeshData::texcoordWeights` in C++: the fourth component of a
  `TextureCoordinate4D` where it varies within a face.

### Fixed

- A `TextureCoordinate4D` whose fourth component differs between the vertices of
  a face draws the projected image in every renderer, and `TouchSensor` and
  `LinePickSensor` report the coordinate under the pointer or line. The
  division was made at the vertices only.
- A sensor directly in an `Anchor` works together with it: a press activates
  both. The sensor used to take the press from the `Anchor`.
- The `Text` of an `InlineGeometry` uses the `FontLibrary` fonts of its own
  file.

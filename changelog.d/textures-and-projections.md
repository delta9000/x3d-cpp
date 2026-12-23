### Fixed

- `TextureTransformMatrix3D.matrix` is read by rows: a translation in its fourth
  row moves the texture, and rotations turn the right way.
- The example renderers apply every `TextureProperties` boundary mode and
  `borderColor` to 3D textures. Renderers built on the SDK can use the new
  `volumeLookup` in `runtime/events/Texture3D.hpp`.
- MultiTexture stages with a `source`: `OFF` leaves the current colour and
  `BLENDCURRENTALPHA` uses the previous stage's alpha. `ALPHAREPLICATE` copies
  the alpha that a separate alpha mode gave.
- The WebGPU and native wgpu renderers orient a normal map by the coordinates
  its TextureCoordinateGenerator gives.

### Added

- Pixel models for MultiTexture blending, material texture mappings, 3D
  textures and the light and shadow fields of texture projectors.

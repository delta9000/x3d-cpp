### Added

- glTF import reads the factors of `KHR_materials_specular`. X3D materials cannot hold them, so they
  reach `x3d import --emit-glsl` and `materialGlsl()`, as clearcoat does. The loss report lists them
  and names the specular images, which are not read.

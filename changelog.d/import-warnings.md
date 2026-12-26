### Fixed

- Model imports through the C API, Python and Rust now report every import warning, including
  values that were clamped or dropped and textures that could not be read or written. Only the
  reader's own warnings were passed on before.

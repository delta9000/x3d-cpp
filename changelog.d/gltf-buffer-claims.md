### Fixed

- A glTF file whose data URI is shorter than the `byteLength` of its buffer is refused before the
  claimed size is allocated.

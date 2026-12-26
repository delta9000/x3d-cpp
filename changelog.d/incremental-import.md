### Fixed

- Reconfiguring CMake with unchanged glTF sources now preserves the
  generated import header, avoiding a rebuild of the importer and a
  relink of every dependent program.

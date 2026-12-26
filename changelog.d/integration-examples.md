### Added

- Thirteen small host programs in `examples/integrations/`, such as a touchscreen, asset loading with fallbacks, a glTF
  round trip, undo in an editor and a C API render loop. Each checks its own result and runs as a ctest.

### Fixed

- Configuring again without changes no longer rebuilds the glTF importer and relinks every program that uses it.

### Fixed

- When you switch UOM versions in the same output directory, `x3d-cpp-gen`
  removes obsolete bindings from the preceding run. It keeps edited obsolete
  files and warns about them. A failed smoke test leaves earlier output intact.

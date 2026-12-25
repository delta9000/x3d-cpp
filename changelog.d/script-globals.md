### Added

- Scripts can use `print`, `println`, `trace`, `TRUE`, `FALSE` and `NULL` as globals, and
  construct `SFMatrix3f`, `SFMatrix3d`, `SFMatrix4f` and `SFMatrix4d`. They raised errors.
- `SFMatrix` values in Scripts have the matrix functions, such as `inverse` and
  `multVecMatrix`.

### Changed

- An `SFMatrix` value in a Script turns into text with spaces between its elements,
  as the other field types do. It had commas.
- A Script's `Browser.print` and `Browser.println` write all their arguments, joined by
  spaces. They wrote only the first.

### Fixed

- `Browser.println` ends the line. It behaved like `Browser.print`.

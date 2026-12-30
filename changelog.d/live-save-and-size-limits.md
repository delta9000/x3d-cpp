### Changed

- **Breaking:** a value above the size limits of a 4.0 profile, such as 15,000 indices, is a warning
  of the new category `limit` (`DiagnosticCategory::ProfileLimit`) instead of an error. The file is
  valid: `x3d validate` exits 0 and `--json` has `"valid": true`. In the C API it is a warning of
  `X3D_DIAGNOSTIC_CATEGORY_PROFILE`.

### Added

- X3DRC `scene.export` with `check`, and the MCP tool `x3d_save`, also answer whether the text is
  `valid`, with the `findings` of `x3d validate`.
- `ValidationReport::valid()`.

### Fixed

- Saving a running 4.0 scene that was given 4.1 nodes or fields declares version 4.1. The file was
  declared 4.0, which `x3d validate` rejects.
- The XML and ClassicVRML writers put IMPORT before ROUTE. A ROUTE from an imported node was written
  before the IMPORT, which `x3d validate` rejects.
- The version check finds newer content in a PROTO declared inside another and in the default nodes of
  PROTO fields.

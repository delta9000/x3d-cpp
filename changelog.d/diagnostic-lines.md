### Added

- Diagnostics give their line as a number. C API 7.29 adds `line` to `x3d_diagnostic` and
  `x3d_resource_diagnostic`, and `x3d_last_error_line()` for text that does not parse. C++ has
  `Diagnostic::line`, `LoadResult::line` and `sdk::ParseError`; the Python, Rust and JavaScript
  bindings and `x3d validate --json` have it too.
- A Script program that does not compile is reported with the line of its Script.

### Fixed

- The desktop browser no longer leads from a Script's error to a line of the world's file because the
  error's text mentions a line.

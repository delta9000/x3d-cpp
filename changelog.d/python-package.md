### Added

- Python: a [reference page](docs/wiki/reference/python-api.md), a how-to and three example
  programs; docstrings on every class and method; `Status` for `X3DError.status`; and
  `item_mesh(item, deformed=True)` for an H-Anim skin in its current pose.

### Changed

- Python: `Library.cancel()` is `Library.create_cancel()`.
- Python: errors name the field, option or type that was wrong, and `X3DError` starts with its
  status name.
- C API: an unknown DEF name or field is named in `x3d_last_error()`.

### Fixed

- Python: an unknown encoding raised `KeyError` and a wrong string type `AttributeError`. They
  raise `ValueError` and `TypeError`.
- Python: `X3DError` and the records copied from C structs can be pickled.

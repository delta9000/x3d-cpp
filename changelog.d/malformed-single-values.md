### Changed

- A single value that is short a number, or has a word where a number belongs, leaves the field at
  its default: `scale='2'` is no longer read as `2 0 0`, which flattened the object, and
  `radius='big'` no longer also reports a radius of 0. The warning says that the default is kept,
  and for `scale` how to write a uniform scale. In a PROTO, Script or shader field declaration the
  field gets its type's default.
- `True` and `False`, as Python writes them, are read as booleans, still with a warning. `loop='True'`
  used to be read as false.

### Fixed

- In ClassicVRML a value that is short a number no longer takes the name of the next field:
  `scale 2 translation 1 0 0` keeps the translation, and `scale 2 children [ ]` parses.
- Text at an angle in the CPU, WebGPU and native wgpu renderers has no specks from the glyphs beside
  it in the built-in font's atlas.
- The FontStyle and ScreenFontStyle reference pages list `style`.
- `x3d run --help` says that `viewer` is relative to the bound Viewpoint.

### Changed

- Parse, validation, PROTO, Inline and ROUTE messages end with the source line,
  in every encoding, and name the node's DEF, for example
  `Sphere.radius: radius is 0, must be greater than 0 (DEF 'Ball', line 8)`.
  Warnings also hold the line as a number, and nodes return it from
  `sourceLine()`.
- JSON and ClassicVRML syntax errors give a line and column, as XML errors do.
- Validation messages give the values and counts they are about.

### Fixed

- `x3d validate` reports a PROTO field value the interface does not declare, an
  interface field with an unknown type or access type, and a ROUTE without a
  node name. They were dropped or replaced without a word.

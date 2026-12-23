### Changed

- Parse, validation, PROTO, Inline and ROUTE messages end with the source line,
  in every encoding, and name the node's DEF, for example
  `Sphere.radius: radius is 0, must be greater than 0 (DEF 'Ball', line 8)`.
  Warnings also hold the line as a number, and nodes return it from
  `sourceLine()`.
- JSON and ClassicVRML syntax errors give a line and column, as XML errors do.
- Validation messages give the values and counts they are about.

### Fixed

- The readers report what they used to drop without a word: a USE of an unknown
  name, a token an enumerated field does not allow, a PROTO field value the
  interface does not declare, an unparsable PROTO or Script default value, and a
  ROUTE without a node name.
- A recovered XML attribute quote is a reader warning instead of a line on
  standard error.

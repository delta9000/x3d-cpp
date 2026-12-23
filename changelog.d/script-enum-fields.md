### Fixed

- A Script reads and writes node fields with a fixed set of values, such as
  `FontStyle.style`, `Layout.align` and `Contact.appliedParameters`. They read
  as `undefined` before.
- Events and field writes accept the X3D 4.0 spelling of a value that 4.1
  spells differently (`SPHERE-LOCAL`, `SLIP-2`), as files do.

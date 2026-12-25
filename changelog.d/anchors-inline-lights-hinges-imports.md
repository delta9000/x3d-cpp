### Fixed

- An Anchor works below a group that holds a TouchSensor or a drag sensor. The
  sensor took every press.
- `Inline.global` takes effect. With FALSE, the default, the global lights and
  texture projectors of the Inline scene no longer light the scene around it. Files
  that declare a version before 4.0 look as they did.
- A SingleAxisHingeJoint with an `axis` of 0 0 0 does not turn. It turned about Y.
- An XML `IMPORT` written with `exportedDEF`, the attribute name in ISO/IEC 19776-1,
  is connected.

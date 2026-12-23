### Changed

- Scalar, color, 2D, spline, Squad and eased animation tracks, and tracks that
  drive a Transform's or HAnimJoint's `scale`, `center` or `scaleOrientation`,
  a material's colors and factors, or a TextureTransform, now take the unboxed
  event path that position and rotation tracks already had. Their event routing
  is about two to three times faster.
- An animated Transform `scale` no longer recomputes the bounds below it.
- IntegerTrigger, BooleanToggle and sequencer nodes no longer add a check to
  every other field write in the scene.

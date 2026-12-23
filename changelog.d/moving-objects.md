### Changed

- A light that moves or changes color no longer tags every placement again. One
  delta with 100 moving lights over 5,000 moving Shapes takes 1.1 ms instead of
  100 ms. Lights that turn on and off cost less too.
- Extraction is faster for moving objects under a Switch, Collision, Anchor or
  StaticGroup, and the bounds pass is about twice as fast in deep moving
  hierarchies.

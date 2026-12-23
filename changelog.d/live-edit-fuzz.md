### Fixed

- A late Inline under a Transform that an `HAnimHumanoid` does not place (in `segments` or `children`) no longer
  throws out of the session.
- A node of the wrong type in a slot, such as a `Coordinate` in `texCoord`, reads as an absent field in builds with
  asserts too, instead of aborting them.
- Collision between a scene edit and the next tick picks the same `LOD` level in a layer as after the tick.

### Fixed

- `viewAll`, View All, `x3d render --fit` and the other uses of a shape's bounds
  leave out Coordinate points that the shape does not draw. One stray point used
  to push the camera far away, as did a Coordinate shared by many shapes.

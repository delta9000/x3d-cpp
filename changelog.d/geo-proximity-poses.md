### Fixed

- GeoProximitySensor reports `position_changed`, `orientation_changed` and
  `centerOfRotation_changed` in its own coordinate system, matching
  `geoCoord_changed`. They were in the axes of its box, which is turned to the
  tangent plane at `geoCenter`.

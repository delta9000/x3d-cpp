### Fixed

- A VisibilitySensor with a zero `size` component reports when its rectangle, line or point is in view. It never
  became active. This includes the default size 0 0 0: set `enabled` to FALSE to turn such a sensor off.
- With a GeoViewpoint bound, the viewer moves at 1 m/s times `speedFactor` or faster. At or below sea level it
  could not move.

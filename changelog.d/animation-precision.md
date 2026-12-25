### Fixed

- `TimeSensor` counts a cycle that ends exactly at `stopTime`, including when a
  tick passes the stop. A decimal `cycleInterval` such as 0.1 now sends the
  final animation frame at each exact boundary. Changing `cycleInterval` while
  paused preserves completed cycles and their timestamps. Turning off looping
  during a pause lets the sensor finish its current cycle after resuming.
- `OrientationInterpolator` preserves small rotations. Linear scalar, position
  and coordinate interpolation stays finite between opposite float extremes.

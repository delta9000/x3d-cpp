### Fixed

- `addGeometry` and `removeGeometry` of a NurbsSet change its `geometry`. They did nothing.
- An event to `load` of a Script reads a program that was deferred, or stops the refreshes. It did nothing.
- A Script with `autoRefresh` is read again also when the host's clock starts far from 0.
- The model of a DIS entity follows `load`, `autoRefresh` and `autoRefreshTimeLimit` of its DISEntityTypeMapping.
- `normalizeVelocity` of a SquadOrientationInterpolator keeps a steady turn steady. It bent one before.
- `viewAll` on a GeoViewpoint that moves the eye up keeps the near plane in front of the scene. It could cut it off.

### Fixed

- `addGeometry` and `removeGeometry` of a NurbsSet change its `geometry`. They did nothing.
- Setting `Script.load` to TRUE starts a deferred program or retries a failed or cancelled load from the first URL. FALSE stops refreshes.
- A Script with `autoRefresh` is read again also when the host's clock starts far from 0.
- The model of a DIS entity follows `load`, `autoRefresh` and `autoRefreshTimeLimit` of its DISEntityTypeMapping.
- `normalizeVelocity` of a SquadOrientationInterpolator keeps a steady turn steady. It bent one before.
- `viewAll` on a GeoViewpoint that moves the eye up keeps the near plane in front of the scene. It could cut it off.

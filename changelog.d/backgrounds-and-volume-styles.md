### Added

- `fogOfItem()` returns the fog that applies to a placement, its LocalFog or
  the layer's bound Fog.
- Pixel models for Background and TextureBackground, and for blended, boundary,
  composed, iso-surface and shaded volume styles.

### Fixed

- A Background under a non-uniform scale with a rotation inside it is turned by
  the rotations alone. The scale skewed it.
- A lit ShadedVolumeStyle is mixed with the fog. Hosts that call `traceVolume`
  pass it in `VolumeTraceOptions::fog` and `eye`.
- Volume shadows use the voxels' own alpha when no OpacityMapVolumeStyle sets
  it. Dark opaque voxels let the light through.
- A segment, an iso-surface or the second volume of a BlendedVolumeStyle is not
  drawn when its style is disabled. It was drawn with the default style.

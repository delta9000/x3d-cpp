### Fixed

- PointPickSensor, PrimitivePickSensor and VolumePickSensor tell small shapes
  apart. Shapes of a centimetre or less could be picked without touching.
- A LinePickSensor with `intersectionType` BOUNDS reports the facing normal of a
  flat target. It reported one in the target's plane.
- Writing `avatarSize` or `visibilityLimit` while a GeoViewpoint is bound no
  longer scales the other field again.

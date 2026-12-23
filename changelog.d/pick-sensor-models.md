### Added

- Spec models for what the four pick sensors pick (`LinePickTargets`, `PointPickTargets`,
  `PrimitivePickTargets`, `VolumePickTargets`): `pickedGeometry`, `sortOrder`,
  `intersectionType` BOUNDS and GEOMETRY, label filters, and children added to and removed from a
  PickableGroup. `LinePickSensor` checks `pickedTextureCoordinate`, and `SensorLabels` checks
  `description` and `metadata` on the pointing, key, environmental and pick sensors.
  `GroupingTree` includes PickableGroup.

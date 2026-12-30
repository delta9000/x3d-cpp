### Fixed

- A skinned character exported to GLB and imported again passes `x3d import --verify`. Joints come back
  with their `center` and `scaleOrientation`, one joint for each original, where Sites used to stand
  between them.
- `x3d import --hanim` writes valid skeletons for rotated, scaled and mirrored rigs. An uneven rig scale
  takes an extra joint above the skeleton, with a warning and an `loa` of −1.

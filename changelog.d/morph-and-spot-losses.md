### Changed

- `x3d import --report` lists morph targets as approximated, because the document holds the morphed points
  and no weights, and lists the target names it drops. With `--fail-on-loss`, a model that names its
  morph targets now exits 4.
- `x3d import` and `x3d extract -f glb` report a spot light with a soft edge as approximated: X3D and glTF
  fade it on different curves.

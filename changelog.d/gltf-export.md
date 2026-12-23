### Fixed

- glTF export includes animation whose ROUTEs are inside PROTO instances and
  Inlines or reach a PROTO interface field. It was dropped without a count.
- An interpolator that only an EaseInEaseOut, Script or other node drives is
  counted in `skippedAnimationRoutes`. It was exported with a made-up
  one-second clock.
- Shapes, lights and cameras under a rotation inside a non-uniform scale keep
  their shape in other programs. glTF allows no sheared matrix, so the export
  writes two nodes.
- glTF export writes TextureProperties filters and the DEF names of materials
  and geometry, percent-encodes image urls, and keeps vertex colours and spot
  cones in glTF's range.
- A PointLight or SpotLight with `radius` 0 no longer lights everything after
  glTF export, and an `emissiveTexture` under a black `emissiveColor` no longer
  glows.

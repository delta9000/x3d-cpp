### Added

- USD import turns a dome light without an image into an `EnvironmentLight`, applies the scale and
  bias of a normal map, such as one that turns green over, and reads `ShadowAPI`.

### Fixed

- `x3d import` names the images dropped with a glTF clearcoat, the image of a USD dome light, and
  says that it does not read whether FBX lights cast shadows.
- `--report` lists a node that the reader moved to another field, with the effect `approximated`.
- The version check finds newer nodes that a PROTO body passes to the fields of another PROTO.

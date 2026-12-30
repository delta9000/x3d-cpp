### Fixed

- USD import keeps a texture that is connected beside a fallback value, gives small meshes correct
  normals, follows `leftHanded` meshes and keeps rotations of more than 180° between two keys. Clipping
  distances and the size of orthographic cameras follow the unit of USD, FBX and Collada files.
- `FontStyle.justify` and other enumerated string lists are written with quotes in XML, and all
  enumerated values in ClassicVRML. Other X3D readers could reject or misread the files.
- Imported skins pass `x3d import --verify`.
- `x3d validate --assets` reports missing sound files, with the line of the node.

### Changed

- **Breaking:** FBX models come out in metres. One unit is the file's `UnitScaleFactor` in centimetres,
  or one centimetre without it, where it used to be one metre. A model in centimetres is 100 times
  smaller than before, also in an Inline: remove a `scale` of 0.01 that made up for it.
- `x3d import` warns about a dropped clearcoat or index of refraction, names the USD and glTF
  variants it leaves out and every missing image, and keeps the glTF copyright notice as a `rights`
  meta. `--profile auto` also looks at the size limits of each profile.
- `x3d convert` points out Inline urls that still name `.wrl` files.

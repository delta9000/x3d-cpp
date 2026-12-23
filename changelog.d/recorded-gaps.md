### Added

- `CollisionCollection.surfaceSpeed`, `slipFactors` and the second of
  `frictionCoefficients` act on the engine's contacts: a collider can be a
  conveyor belt, or slip in one direction only.
- Text made with `createX3DFromString`, `createX3DFromURL` and
  `RuntimeSession::createNodes` loads its EXTERNPROTOs, and its ROUTEs reach
  IMPORTed nodes. A created scene has `getImportedNode` and `getExportedNode`.

### Fixed

- A Script that reads an array element it never assigned gets the default of
  the element's type instead of `undefined`.
- Relative urls in text a Script creates resolve against its document, and in
  a file `createX3DFromURL` loads against that file.
- ClassicVRML keeps the `dir`, `http-equiv`, `lang` and `scheme` of a `meta`,
  in a comment other readers skip.

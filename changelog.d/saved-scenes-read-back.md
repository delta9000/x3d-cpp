### Fixed

- A scene with a node placed directly inside a Script or shader could be saved
  as ClassicVRML but not read back.
- A field of an unknown node holding `-inf` or `-nan` was saved to ClassicVRML
  as a bare word, which read back as another field. It is now saved as text.
- Saving a version 3 or VRML97 scene as XML dropped one Script field when the
  Script declared a field named `description`, which X3D 4 made a built-in.

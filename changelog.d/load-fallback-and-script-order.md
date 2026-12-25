### Changed

- A Script's own output events are sent in the order in which the script wrote the
  fields. They followed the declaration order.
- `NULL` in a ClassicVRML or VRML97 list of nodes gives a warning. It is still
  skipped.

### Fixed

- An Inline tries its next url when a file is not X3D, such as an HTML error page
  served under an `.x3d` name. It showed an empty world.
- A LoadSensor sends `isLoaded` FALSE for an Inline whose file cannot be parsed.

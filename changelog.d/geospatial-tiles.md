### Fixed

- GeoLOD tiles that load, swap or leave attach each node once and detach it once.
  Nested GeoLODs, shared nodes and removed GeoLODs left sensors and clocks
  attached, or attached them twice. A system may edit the scene while a tile's
  nodes join or leave.
- A GeoLOD tile whose file names itself is refused with a warning. It loaded
  without end.
- A GeoLOD tile follows the UNIT statements of its own file, and the hidden
  nodes of its PROTO instances run while it is displayed.
- A GeoLOD with neither `rootNode` nor `rootUrl` shows nothing outside `range`.
  Its children stayed.
- Nodes in a GeoLOD's `rootNode` keep running while its tiles are displayed.
- A GeoTransform without a GeoOrigin no longer moves its content by up to 2.5 m.
- GeoElevationGrid meshes and bounds build about ten times faster: the fields are read
  once, not once per point.

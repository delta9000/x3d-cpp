### Fixed

- The Viewpoint, NavigationInfo, Background and Fog bound while a file is read
  send their `isBound` and `bindTime` events, so ROUTEs and Scripts that wait
  for them run. They only had the values before.
- A prototype instance in a Script or shader field is expanded, so a Script can
  read and set its interface fields.
- Scripts have `VrmlMatrix`, `X3DMatrix3`, `X3DMatrix4`, `new SFNode(text)` and
  the `SFString`, `SFFloat`, `SFDouble`, `SFInt32` and `SFTime` constructors.
- Array elements a Script never assigned, such as those a larger `length` adds,
  reach the field as the type's default. The whole value was lost before.
- A SpotLight without `beamWidth` in an X3D 3.x file gets that version's
  default, pi/4. The X3D writers always write `beamWidth`.

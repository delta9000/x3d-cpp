### Fixed

- SquadOrientationInterpolator keeps turning smoothly when the heading wraps.
  A lookup converts at most four rotations, even in a track with thousands of keys.
- Hermite position and scalar splines use the same logarithmic segment search
  as Squad, preserving jumps at repeated interior keys.
- Collision and pick sensor reports alone no longer replace every placement in
  a render delta. A ROUTE from a sensor can still change what is drawn.
- Closing a Python session releases its field callbacks even if the host keeps
  a Listener. Calling remove() afterwards is harmless.

### Added

- C and Python field listeners accept the ROUTE source name of an inputOutput
  field, such as translation_changed. Declared field names take precedence.
- Python hosts can pass validate=True to Library.load_file, Library.load_string
  or Document.open to reject validation errors before a session starts.

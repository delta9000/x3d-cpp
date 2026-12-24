### Changed

- The desktop browser and the web viewer run worlds on the time of day, as X3D
  defines it. One-shot TimeSensors, sounds and movies with the default
  `startTime` wait for their event instead of running as the world opens, and
  Scripts read today's date.

### Added

- `x3d_session_options.start_time` (C ABI minor 16) and
  `SessionOptions::startTime`: the time at which a session starts, which a
  Script's `initialize()` reads.

### Added

- X3DRC runs on Windows: the desktop browser's remote control, `x3drc-serve`, the listener of a C
  session and Script hosts in other processes. Ctrl+Break pauses `x3drc-serve` there.
- C ABI minor 26: `x3d_session_x3drc_listen_text` takes the text of an X3DRC policy.

### Changed

- The desktop browser no longer writes its remote control token to a temporary file.
- `x3drc::javaHostCommand` takes the entries of the classpath as a list.

### Fixed

- `x3drc::Policy::load` opens files with non-ASCII names on Windows.

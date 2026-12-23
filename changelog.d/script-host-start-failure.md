### Fixed

- A Script whose external host does not start, or does not open with a valid
  `session.hello`, now logs the reason. `x3d_session_script_log` used to stay
  empty, so the Script did nothing and nothing said why.
- `x3d_cancel_create(NULL)` no longer leaks a byte before it returns
  `X3D_ERR_ARGUMENT`.

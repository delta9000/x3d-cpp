### Fixed

- A Script whose `shutdown()` writes to a node only that Script holds no longer
  makes the runtime use freed memory. The write is delivered.
- A Script program that changes its own `url` or removes its Script and then
  fails to load no longer crashes the session, nor does replacing the program
  of a Script whose `shutdown()` removes it.
- An exception from a host `ScriptEngine::shutdown` no longer ends the process
  while a session is destroyed. The other Scripts still shut down.
- C ABI calls made from a handler while `x3d_session_destroy` runs return
  `X3D_ERR_BUSY`. They acted on the session being destroyed before, and a second
  `x3d_session_destroy` ended the process.

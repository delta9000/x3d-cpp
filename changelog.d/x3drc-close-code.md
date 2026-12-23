### Fixed

- X3DRC over WebSocket: a client that is still sending when the server closes
  the connection receives the queued messages and the close code. The server
  used to reset the connection, which discarded both.

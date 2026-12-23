### Security

- One X3DRC client can no longer stop the scene clock or the other sessions. A single `scene.read` that
  named one large field 512 times, a burst of `scene.query` requests, or many subscriptions to one large
  field each blocked the host's owner thread for seconds. Sessions now take turns within
  `Limits::serviceBudget` (4 ms, `x3drc-serve --limit serviceBudgetMs=N`), and a value is encoded once and
  only as far as the reply or frame has room.
- Connections that never log in no longer keep clients out of the X3DRC server: past the upgrade cap and
  `maxSessions`, the oldest one gives way.
- A buffer full of tiny WebSocket frames no longer stalls the X3DRC network thread, and running out of file
  descriptors no longer makes it spin.
- The X3DRC audit log records refused bearer tokens, and cuts client names to 128 bytes.

### Changed

- The `initial` values of an X3DRC `events.subscribe` reply stay within `maxMessageBytes`; a value that does
  not fit is a `resource_limit` error, as in `scene.read`.

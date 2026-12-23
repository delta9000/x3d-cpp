### Added

- `x3drc-mcp` serves MCP `2026-07-28` clients, which name their version in each request and never
  send `initialize`, and accepts `2025-11-25` in the handshake. Its tools carry titles and read-only
  hints, and its instructions say when the policy exposes nothing to the agent.
- A how-to for writing an X3DRC client in any language.

### Changed

- `x3drc-mcp` reports arguments that do not match a tool's schema as a tool result with
  `isError: true` and kind `invalid_arguments`, not as a JSON-RPC error, so an agent can correct them.
- `x3drc-serve --help` prints on stdout and exits 0. A bad option prints one line instead of the
  whole usage. The server prints a note when its policy exposes nothing.
- X3DRC errors say more: which token is missing or unknown, the field type and length a value needs,
  and where to look up a name that does not exist.
- The Python client says why an upgrade was refused, why the server closed the connection
  (`Client.close_reason`) and how a child server ended.

### Fixed

- The browser console keeps working after **Connect** is pressed twice, and reports a failed connection.

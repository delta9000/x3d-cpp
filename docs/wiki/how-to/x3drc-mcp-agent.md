---
title: Connect an MCP agent
summary: Give an AI agent tools to query, describe, read, write and watch a live scene through the x3drc MCP adapter.
tags: [how-to, x3drc, mcp, agent]
updated: 2026-12-04
related:
  - ../reference/x3drc-python.md
  - x3drc-write-a-policy.md
  - x3drc-serve-a-scene.md
---

# Connect an MCP agent

`x3drc.mcp` is an MCP server over stdio. It turns six agent tools into X3DRC calls, so an
agent acts on the scene with the role and exposed surface its policy allows. The tools and
their arguments are in the [MCP adapter reference](../reference/x3drc-python.md#mcp-adapter).

## 1. Install the client

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install adapters/x3drc/python        # installs the x3drc-mcp command
```

Or put `adapters/x3drc/python` on `PYTHONPATH` and run `python -m x3drc.mcp`.

## 2. Choose how the agent reaches the scene

| The scene | Run |
|---|---|
| Already served by `x3drc-serve` or your host | `x3drc-mcp --connect ws://127.0.0.1:8765/x3drc --token op-secret` |
| A file the adapter should serve itself | `x3drc-mcp --serve scene.x3d --policy policy.json --role operator` |

`--serve` starts `x3drc-serve SCENE --stdio` as a child. It finds the binary through
`--server-binary`, then `X3DRC_SERVE`, then `PATH`; an install has it as `bin/x3drc-serve`. `--role` is the session's role (default:
the policy's `stdio` role, else `operator`); use `observer` for an agent that should only look.

## 3. Add it to the agent's MCP configuration

Most MCP clients take a command and arguments. Give the full path of `x3drc-mcp`, because the
client does not run in your virtual environment. For example:

```json
{
  "mcpServers": {
    "x3d-scene": {
      "command": "/path/to/x3d-cpp/.venv/bin/x3drc-mcp",
      "args": ["--serve", "/path/to/scene.x3d", "--policy", "/path/to/policy.json"],
      "env": {"X3DRC_SERVE": "/path/to/x3d-cpp/build/x3drc-serve"}
    }
  }
}
```

## 4. Check the tools respond

Send the MCP handshake and two tool calls by hand:

```sh
printf '%s\n' \
 '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
 '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"x3d_write","arguments":{"ops":[{"op":"set","at":"Lamp#intensity","value":0.5}]}}}' \
 '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"x3d_read","arguments":{"fields":["Lamp#intensity"]}}}' \
 | X3DRC_SERVE=build/x3drc-serve x3drc-mcp --serve lamp.x3d --policy policy.json
```

The write answers with its terminal status (`"ops":["applied"]`) and the read with
`"fields":[{"value":0.5}]`. The `initialize` result's `instructions` name the role the agent
acts as.

## What the agent sees

- `x3d_write` waits up to 30 seconds for the outcome, so the agent learns whether each op was
  `applied`, `superseded` or `filtered`, or why the submission failed.
- An X3DRC error comes back as a tool result with `isError: true` and the error's `kind`,
  `message` and `data`, so the agent can correct an address or a value.
- `x3d_watch` subscribes for up to 30 seconds and returns the initial values and every change
  seen.
- The adapter never retries a write.

## Related

- [MCP adapter reference](../reference/x3drc-python.md#mcp-adapter)
- [Write an X3DRC policy](x3drc-write-a-policy.md)
- [Serve a scene over X3DRC](x3drc-serve-a-scene.md)

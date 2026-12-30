---
title: Connect an MCP agent
summary: Give an AI agent tools to read, change, watch, look at and click in a live scene through the x3drc MCP adapter.
tags: [how-to, x3drc, mcp, agent, troubleshooting]
updated: 2026-12-30
related:
  - ../reference/x3drc-python.md
  - x3drc-write-a-policy.md
  - x3drc-serve-a-scene.md
  - write-a-scene-with-an-agent.md
---

# Connect an MCP agent

`x3drc.mcp` is an MCP server over stdio. It turns thirteen agent tools into X3DRC calls, so an
agent acts on the scene with the role and exposed surface its policy allows. The tools and
their arguments are in the [MCP adapter reference](../reference/x3drc-python.md#mcp-adapter).

## 1. Install the client

```sh
python3 -m venv .venv && . .venv/bin/activate
pip install --no-index --find-links https://delta9000.github.io/x3d-cpp/download/ x3drc
```

This installs the `x3drc-mcp` command. To let it serve a file, also
[get the tools](get-the-tools.md), which have `x3drc-serve`. From a checkout, use
`pip install adapters/x3drc/python`, or put that folder on `PYTHONPATH` and run
`python -m x3drc.mcp`.

## 2. Choose how the agent reaches the scene

| The scene | Run |
|---|---|
| Already served by `x3drc-serve` or your host | `x3drc-mcp --connect ws://127.0.0.1:8765/x3drc --token op-secret` |
| A file the adapter should serve itself | `x3drc-mcp --serve scene.x3d --policy policy.json --role operator` |

`--serve` starts `x3drc-serve SCENE --stdio` as a child. It finds the binary through
`--server-binary`, then `X3DRC_SERVE`, then `PATH`; an install has it as `bin/x3drc-serve`. `--role` is the session's role (default:
the policy's `stdio` role, else `operator`); use `observer` for an agent that should only look.

The scene that `--serve` runs belongs to the agent alone: it has no window, nobody else sees it, and it ends
with the agent's session. To have an agent work in a world that you watch, run that world first and use `--connect`.

An observer or operator sees only what the policy exposes, so without `--policy` it finds an empty
scene. Pass a [policy](x3drc-write-a-policy.md), or `--role editor` to give the agent the whole scene.

## 3. Add it to the agent's MCP configuration

Most MCP clients take a command and arguments; the adapter speaks the
[protocol versions](../reference/x3drc-python.md#mcp-adapter) of both older and current clients. Give the full path of `x3drc-mcp`, because the
client does not run in your virtual environment. For example:

```json
{
  "mcpServers": {
    "x3d-scene": {
      "command": "/path/to/x3d-cpp/.venv/bin/x3drc-mcp",
      "args": ["--serve", "/path/to/scene.x3d", "--policy", "/path/to/policy.json",
               "--server-binary", "/path/to/prefix/bin/x3drc-serve"]
    }
  }
}
```

`/path/to/prefix` is the folder of the [downloaded tools](get-the-tools.md) or the [install](build-and-install.md#install-the-c-library-and-the-tools); in a build tree the
binary is `build/x3drc-serve`.

## 4. Let the agent change the structure

To add, move and remove nodes an agent needs the editor role and a policy that allows it. Save this as
`edit-policy.json`:

```json
{"structure": "editor"}
```

and start the adapter with `--serve scene.x3d --policy edit-policy.json --role editor`, or connect with
an editor token to a server whose policy has the same member. An editor sees the whole scene, whatever the
policy exposes, and may delete any of it. It cannot bring in Scripts, shaders, Inlines, network nodes or urls
([Write an X3DRC policy](x3drc-write-a-policy.md#4-let-editors-change-the-structure)).

Changes stay in the running scene. To keep them, start the adapter with `--write-dir` and a folder, and ask
the agent to save: `x3d_save` writes a file below that folder, nowhere else, and checks that it loads and is valid
(`findings` says what `x3d validate` would report). It saves the values of that moment. Name the
scene's own folder, so that relative urls in the file still work. Without `--write-dir`, `x3d_export` returns the text.

## 5. Check the tools respond

Send the MCP handshake and two tool calls by hand. This uses `lamp.x3d` and `policy.json` from the
[tutorial](../tutorials/x3drc-first-session.md#2-write-a-scene-and-a-policy), saved in the checkout:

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
- A bad argument or an X3DRC error comes back as a tool result with `isError: true` and the error's
  `kind`, `message` and `data`, so the agent can correct the call.
- `x3d_edit` adds, moves and removes nodes and ROUTEs, all in one step or not at all. It needs a policy
  with [`"structure": "editor"`](x3drc-write-a-policy.md#4-let-editors-change-the-structure) and the
  editor role; without them the call answers `denied`. When the scene text has a problem, the answer
  lists the lines.
- `x3d_render` returns a picture the agent can look at, from any Viewpoint, point or framing a node. An
  empty picture comes with the reason.
- `x3d_click` presses a sensor by name, or a position in such a picture, and reports what followed. Both need
  the editor role, or a policy that [gives them to another](x3drc-write-a-policy.md#5-give-pictures-and-clicks-to-other-roles).
- `x3d_write`, `x3d_edit` and `x3d_click` can watch fields from before the change, so the agent does not
  miss a short animation.
- `x3d_tree` and `x3d_routes` show the structure, and `x3d_export` the scene as X3D text. They need the
  editor role.
- `x3d_watch` watches for up to 30 seconds and sums up how each field changed.
- When the connection drops, the next call opens it again and says so. After `--serve` that is a new world, without
  the agent's changes.
- The adapter never retries a write.

## If it does not work

| You see | Do |
|---|---|
| `cannot run …x3drc-serve` | Set `--server-binary` or `X3DRC_SERVE` to the installed or built binary |
| `cannot serve …` | The scene or the policy did not load; the message has the server's own words |
| `cannot connect to …: auth_failed` | Pass `--token` with a token from the policy of the server at `--connect` |
| `cannot connect to …: … refused` | Start the server, and check the port in the `--connect` URL |
| `denied` on `x3d_render` or `x3d_click` | Use the editor role, or set `picture` and `pointer` in the policy. A host that gives the server no renderer has no pictures |
| `x3d_query` returns no nodes | The policy exposes none: add `expose` rules or use `--role editor` |
| `denied` on `x3d_edit` | Do [step 4](#4-let-the-agent-change-the-structure). If the message names a node type or a url, the text holds something that only the admin role may add |
| `denied` on `x3d_tree`, `x3d_routes` or `x3d_export` | Use `--role editor` or an editor token |
| `no outcome for … within 30 s` | The host is not ticking: `x3d_status` shows `ticking` and `lastTickAgeMs`. The change is still queued, so do not send it again |
| `denied` on a write | The role or the policy does not allow it: `x3d_describe` shows which fields are `writable` |

The adapter starts whatever is wrong and tells the agent the reason, so ask the agent. It also prints these on
stderr, which most MCP clients keep in a log.

## Related

- [MCP adapter reference](../reference/x3drc-python.md#mcp-adapter)
- [Edit and save a running scene](x3drc-edit-a-scene.md)
- [Write an X3DRC policy](x3drc-write-a-policy.md)
- [Serve a scene over X3DRC](x3drc-serve-a-scene.md)

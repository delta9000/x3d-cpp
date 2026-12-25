---
title: Control a world from another program
summary: Switch on remote control in X3D Browser, then change the world in its window from Python or through an AI agent.
tags: [how-to, desktop-browser, x3drc, mcp, agent]
updated: 2026-12-25
related:
  - ../reference/desktop-browser.md
  - x3drc-python-client.md
  - x3drc-mcp-agent.md
---

# Control a world from another program

A program on the same computer can read and change the world in a tab of
[X3D Browser](use-the-desktop-browser.md), and you see the change at once. It speaks
[X3DRC](../reference/x3drc.md). The client here needs Python 3.10 or later and Git, but no checkout of the project.

## 1. Switch it on

1. Open a world. The steps below use the example world **Controls**.
2. Choose **Remote control…** in the menu ☰.
3. Tick **Let programs on this computer see and change this world**.
4. Copy the address and the token with the buttons beside them.

"Remote" below the world shows that it is on, and leads back to the dialog. Whoever has the token can change the
world, so give it only to programs you trust.

## 2. Install the client

```sh
python3 -m venv x3drc-env
x3drc-env/bin/pip install "git+https://github.com/delta9000/x3d-cpp#subdirectory=adapters/x3drc/python"
```

On Windows it is `py -m venv x3drc-env`, and the programs are in `x3drc-env\Scripts`.

## 3. Change the world

Save this as `add_ball.py`, with your address and token:

```python
from x3drc.client import Client

ADDRESS = "ws://127.0.0.1:PORT/x3drc"
TOKEN = "TOKEN"
BALL = """<Transform DEF='Orange' translation='0 1 0'><Shape>
<Appearance><Material diffuseColor='1 0.5 0'/></Appearance><Sphere radius='0.3'/></Shape></Transform>"""

with Client.websocket(ADDRESS, token=TOKEN) as world:
    print(world.session["role"])
    print(world.insert(BALL)["names"])
```

```sh
x3drc-env/bin/python add_ball.py
```

An orange ball hangs in the air beside the lamp, and the program prints its role and the ball's handle:

```text
editor
{'Orange': 'n-1'}
```

The [Python client guide](x3drc-python-client.md) goes on with finding, reading, writing and watching.

## 4. Or give the world to an AI agent

Most agents that speak MCP take a command and its arguments. Give the full path, because the agent starts it
from a folder of its own:

```json
{
  "mcpServers": {
    "x3d-browser": {
      "command": "/home/you/x3drc-env/bin/x3drc-mcp",
      "args": ["--connect", "ws://127.0.0.1:PORT/x3drc", "--token", "TOKEN"]
    }
  }
}
```

The agent can then find, read and change nodes, and add and remove objects.
[Connect an MCP agent](x3drc-mcp-agent.md) says more about its tools.

## 5. Keep the result or end it

- The world's file stays as it is. To keep the changes, press Ctrl+S (Cmd+S on macOS) and choose **The world as it is now**.
- Untick the box in the dialog to end it. It also ends when another world opens in the tab and
  when you load this one again.

## If it does not work

| You see | What to do |
|---|---|
| Connection refused | Remote control is off, or the port is an old one. The port is new each time you switch it on, and each time a changed file loads again. Copy the address again |
| `auth_failed` | The token is an old one. Copy it again |
| `denied` | Remote control cannot bring in or change [Scripts, urls and the like](../reference/desktop-browser.md#remote-control) |

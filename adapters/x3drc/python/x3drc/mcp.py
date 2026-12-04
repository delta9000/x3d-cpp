"""MCP adapter: an MCP stdio server whose tools map onto X3DRC methods.

    python -m x3drc.mcp --connect ws://127.0.0.1:8765/x3drc --token OPERATOR_TOKEN
    python -m x3drc.mcp --serve scene.x3d [--policy policy.json] [--role operator]

With --serve the adapter starts `x3drc-serve SCENE --stdio` itself, with the
operator role unless --role says otherwise. Writes go through update.submit and
the tool waits for the terminal status, so an agent sees applied, superseded,
filtered or the failure. The adapter never retries a submission.
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import time
from typing import Any

from .client import Client, ConnectionClosed, RpcError

MCP_VERSION = "2025-06-18"

TOOLS: list[dict] = [
    {
        "name": "x3d_query",
        "description": "Find scene nodes by DEF name, node type or EXPORT. Returns handles "
                       "(n-…), paths and types. Use a handle as $n-… in other tools.",
        "inputSchema": {"type": "object", "properties": {
            "name": {"type": "string", "description": "DEF or IMPORT AS name (Inline::Name)"},
            "type": {"type": "string", "description": "X3D node type, e.g. PointLight"},
            "exported": {"type": "boolean"},
            "exposed": {"type": "boolean", "description": "only nodes the policy exposes"},
            "cursor": {"type": "string"},
            "limit": {"type": "integer", "minimum": 1}}},
    },
    {
        "name": "x3d_describe",
        "description": "List a node's fields: name, type, access, whether readable and "
                       "writable, enum tokens, allowed range and label.",
        "inputSchema": {"type": "object", "required": ["at"], "properties": {
            "at": {"type": "string", "description": "node address: Name, $n-…, /roots/0"}}},
    },
    {
        "name": "x3d_read",
        "description": "Read field values at one tick boundary. Addresses are node#field.",
        "inputSchema": {"type": "object", "required": ["fields"], "properties": {
            "fields": {"type": "array", "items": {"type": "string"}}}},
    },
    {
        "name": "x3d_write",
        "description": "Apply ops in one tick and wait for the outcome. Ops: set "
                       "{at, value}, setIndex {at, index, value}, append {at, value}, "
                       "removeIndex {at, index}, clear {at}. Values use X3D JSON forms: "
                       "numbers, flat arrays for vectors and colors, strings for enums.",
        "inputSchema": {"type": "object", "required": ["ops"], "properties": {
            "ops": {"type": "array", "items": {"type": "object", "required": ["op", "at"],
                                               "properties": {
                                                   "op": {"enum": ["set", "setIndex", "append",
                                                                   "removeIndex", "clear"]},
                                                   "at": {"type": "string"},
                                                   "index": {"type": "integer", "minimum": 0},
                                                   "value": {}}}}}},
    },
    {
        "name": "x3d_watch",
        "description": "Subscribe to fields for a few seconds and return the changes seen, "
                       "with the initial values.",
        "inputSchema": {"type": "object", "required": ["fields"], "properties": {
            "fields": {"type": "array", "items": {"type": "string"}},
            "seconds": {"type": "number", "minimum": 0, "maximum": 30, "default": 1},
            "policy": {"enum": ["latest", "every"], "default": "latest"}}},
    },
    {
        "name": "x3d_status",
        "description": "The world clock: tick, time and whether the host is ticking.",
        "inputSchema": {"type": "object", "properties": {}},
    },
]


class Adapter:
    def __init__(self, client: Client):
        self.client = client

    def call_tool(self, name: str, args: dict) -> Any:
        c = self.client
        if name == "x3d_query":
            return c.query(**{k: v for k, v in args.items()
                              if k in ("name", "type", "exported", "exposed", "cursor", "limit")})
        if name == "x3d_describe":
            return c.describe(args["at"])
        if name == "x3d_read":
            return c.read(list(args["fields"]))
        if name == "x3d_write":
            return c.submit(list(args["ops"])).wait(timeout=30)
        if name == "x3d_watch":
            sub = c.subscribe(list(args["fields"]), policy=args.get("policy", "latest"), initial=True)
            time.sleep(min(float(args.get("seconds", 1)), 30.0))
            changes = sub.drain()
            c.unsubscribe(sub)
            return {"initial": sub.initial, "changes": changes, "lost": sub.lost,
                    "overflow": sub.overflows}
        if name == "x3d_status":
            return c.ping()
        raise KeyError(name)

    def handle(self, msg: dict) -> dict | None:
        method, mid = msg.get("method"), msg.get("id")
        if mid is None:
            return None  # notifications such as notifications/initialized
        if method == "initialize":
            session = self.client.session or {}
            result = {"protocolVersion": MCP_VERSION,
                      "capabilities": {"tools": {"listChanged": False}},
                      "serverInfo": {"name": "x3drc-mcp", "version": "0.1"},
                      "instructions": "Tools act on a live X3D world through X3DRC as the "
                                      f"{session.get('role', 'operator')} role."}
            return {"jsonrpc": "2.0", "id": mid, "result": result}
        if method == "ping":
            return {"jsonrpc": "2.0", "id": mid, "result": {}}
        if method == "tools/list":
            return {"jsonrpc": "2.0", "id": mid, "result": {"tools": TOOLS}}
        if method == "tools/call":
            p = msg.get("params") or {}
            try:
                out = self.call_tool(p.get("name", ""), p.get("arguments") or {})
                text, is_error = json.dumps(out, separators=(",", ":")), False
            except KeyError as e:
                return {"jsonrpc": "2.0", "id": mid,
                        "error": {"code": -32602, "message": f"unknown tool or argument {e}"}}
            except RpcError as e:
                text, is_error = json.dumps({"error": {"code": e.code, "kind": e.kind,
                                                       "message": e.message, "data": e.data}}), True
            except (ConnectionClosed, TimeoutError) as e:
                text, is_error = json.dumps({"error": {"kind": "unavailable", "message": str(e)}}), True
            return {"jsonrpc": "2.0", "id": mid,
                    "result": {"content": [{"type": "text", "text": text}], "isError": is_error}}
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"unknown method {method}"}}


def serve(adapter: Adapter, stdin=sys.stdin, stdout=sys.stdout) -> None:
    for line in stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "parse error"}}
        else:
            reply = adapter.handle(msg) if isinstance(msg, dict) else {
                "jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": "invalid request"}}
        if reply is not None:
            stdout.write(json.dumps(reply, separators=(",", ":")) + "\n")
            stdout.flush()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="python -m x3drc.mcp", description=__doc__.split("\n\n")[0])
    target = ap.add_mutually_exclusive_group(required=True)
    target.add_argument("--connect", metavar="URL", help="ws:// URL of a running X3DRC server")
    target.add_argument("--serve", metavar="SCENE", help="start x3drc-serve on SCENE over stdio")
    ap.add_argument("--token", help="X3DRC token (with --connect); its role comes from the server policy")
    ap.add_argument("--policy", help="policy file for --serve")
    ap.add_argument("--role", default="operator", help="stdio role for --serve (default operator)")
    ap.add_argument("--server-binary", default=os.environ.get("X3DRC_SERVE") or shutil.which("x3drc-serve")
                    or "x3drc-serve")
    args = ap.parse_args(argv)
    if args.connect:
        client = Client.websocket(args.connect, token=args.token, name="x3drc-mcp")
    else:
        cmd = [args.server_binary, args.serve, "--stdio", "--stdio-role", args.role]
        if args.policy:
            cmd += ["--policy", args.policy]
        client = Client.stdio(cmd, name="x3drc-mcp")
    try:
        serve(Adapter(client))
    finally:
        client.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

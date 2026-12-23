"""MCP adapter: an MCP stdio server whose tools map onto X3DRC methods.

    python -m x3drc.mcp --connect ws://127.0.0.1:8765/x3drc --token OPERATOR_TOKEN
    python -m x3drc.mcp --serve scene.x3d [--policy policy.json] [--role operator]

With --serve the adapter starts `x3drc-serve SCENE --stdio` itself, with the
policy's stdio role (operator without one) unless --role says otherwise. Writes go through update.submit and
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
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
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
        "inputSchema": {"type": "object", "required": ["at"], "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address: Name, $n-…, /roots/0"}}},
    },
    {
        "name": "x3d_read",
        "description": "Read field values at one tick boundary. Addresses are node#field.",
        "inputSchema": {"type": "object", "required": ["fields"], "additionalProperties": False, "properties": {
            "fields": {"type": "array", "items": {"type": "string"}}}},
    },
    {
        "name": "x3d_write",
        "description": "Apply ops in one tick and wait for the outcome. Ops: set "
                       "{at, value}, setIndex {at, index, value}, append {at, value}, "
                       "removeIndex {at, index}, clear {at}. Values use X3D JSON forms: "
                       "numbers, flat arrays for vectors and colors, strings for enums.",
        "inputSchema": {"type": "object", "required": ["ops"], "additionalProperties": False, "properties": {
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
        "inputSchema": {"type": "object", "required": ["fields"], "additionalProperties": False, "properties": {
            "fields": {"type": "array", "items": {"type": "string"}},
            "seconds": {"type": "number", "minimum": 0, "maximum": 30, "default": 1},
            "policy": {"enum": ["latest", "every"], "default": "latest"}}},
    },
    {
        "name": "x3d_status",
        "description": "The world clock: tick, time and whether the host is ticking.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {}},
    },
]


_TYPES = {
    "object": lambda v: isinstance(v, dict),
    "array": lambda v: isinstance(v, list),
    "string": lambda v: isinstance(v, str),
    "boolean": lambda v: isinstance(v, bool),
    "number": lambda v: isinstance(v, (int, float)) and not isinstance(v, bool),
    "integer": lambda v: isinstance(v, int) and not isinstance(v, bool),
}


def check_arguments(schema: dict, value: Any, where: str = "arguments") -> None:
    """Raise ValueError when `value` does not match the subset of JSON Schema the tools use."""
    kind = schema.get("type")
    if kind and not _TYPES[kind](value):
        raise ValueError(f"{where} must be {'an' if kind[0] in 'aeiou' else 'a'} {kind}")
    if "enum" in schema and value not in schema["enum"]:
        raise ValueError(f"{where} must be one of {', '.join(map(str, schema['enum']))}")
    if "minimum" in schema and value < schema["minimum"]:
        raise ValueError(f"{where} must be at least {schema['minimum']}")
    if "maximum" in schema and value > schema["maximum"]:
        raise ValueError(f"{where} must be at most {schema['maximum']}")
    if isinstance(value, dict):
        props = schema.get("properties", {})
        for key in schema.get("required", []):
            if key not in value:
                raise ValueError(f"{where}.{key} is required")
        for key, member in value.items():
            if key in props:
                check_arguments(props[key], member, f"{where}.{key}")
            elif schema.get("additionalProperties") is False:
                raise ValueError(f"{where}: unknown member {key}")
    if isinstance(value, list) and "items" in schema:
        for i, item in enumerate(value):
            check_arguments(schema["items"], item, f"{where}[{i}]")


class Adapter:
    def __init__(self, client: Client):
        self.client = client

    def call_tool(self, name: str, args: dict) -> Any:
        """Run tool `name`. Unknown tools raise KeyError and arguments that do not
        match the tool's inputSchema raise ValueError, both before any wire call."""
        c = self.client
        schema = next((t["inputSchema"] for t in TOOLS if t["name"] == name), None)
        if schema is None:
            raise KeyError(name)
        check_arguments(schema, args)
        if name == "x3d_query":
            return c.query(**args)
        if name == "x3d_describe":
            return c.describe(args["at"])
        if name == "x3d_read":
            return c.read(args["fields"])
        if name == "x3d_write":
            return c.submit(args["ops"]).wait(timeout=30)
        if name == "x3d_watch":
            seconds = float(args.get("seconds", 1))
            sub = c.subscribe(args["fields"], policy=args.get("policy", "latest"), initial=True)
            try:
                time.sleep(seconds)
                changes = sub.drain()
            finally:
                try:
                    c.unsubscribe(sub)
                except (RpcError, ConnectionClosed, TimeoutError):
                    pass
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
            name, args = (p.get("name", ""), p.get("arguments") or {}) if isinstance(p, dict) else ("", None)
            if not isinstance(name, str) or not isinstance(args, dict):
                return {"jsonrpc": "2.0", "id": mid,
                        "error": {"code": -32602, "message": "params need a tool name and an arguments object"}}
            try:
                out = self.call_tool(name, args)
                text, is_error = json.dumps(out, separators=(",", ":")), False
            except KeyError as e:
                return {"jsonrpc": "2.0", "id": mid,
                        "error": {"code": -32602, "message": f"unknown tool or argument {e}"}}
            except (TypeError, ValueError) as e:
                return {"jsonrpc": "2.0", "id": mid,
                        "error": {"code": -32602, "message": f"invalid arguments: {e}"}}
            except RpcError as e:
                text, is_error = json.dumps({"error": {"code": e.code, "kind": e.kind,
                                                       "message": e.message, "data": e.data}}), True
            except (ConnectionClosed, TimeoutError) as e:
                text, is_error = json.dumps({"error": {"kind": "unavailable", "message": str(e)}}), True
            except Exception as e:  # one failing tool call never ends the server
                text, is_error = json.dumps({"error": {"kind": "internal", "message": repr(e)}}), True
            return {"jsonrpc": "2.0", "id": mid,
                    "result": {"content": [{"type": "text", "text": text}], "isError": is_error}}
        return {"jsonrpc": "2.0", "id": mid, "error": {"code": -32601, "message": f"unknown method {method}"}}


def serve(adapter: Adapter, stdin=None, stdout=None) -> None:
    # Bytes, so that a line in another encoding is one parse error and the
    # locale's encoding plays no part.
    stdin = stdin or sys.stdin.buffer
    stdout = stdout or sys.stdout
    for line in stdin:
        line = line.strip()
        if not line:
            continue
        try:
            msg = json.loads(line.decode("utf-8") if isinstance(line, bytes) else line)
        except (ValueError, RecursionError):
            reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "parse error"}}
        else:
            if not isinstance(msg, dict):
                reply = {"jsonrpc": "2.0", "id": None, "error": {"code": -32600, "message": "invalid request"}}
            else:
                try:
                    reply = adapter.handle(msg)
                except Exception as e:  # keep serving the next request
                    reply = {"jsonrpc": "2.0", "id": msg.get("id"),
                             "error": {"code": -32603, "message": f"internal error: {e!r}"}}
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
    ap.add_argument("--role", help="stdio role for --serve (default: the policy's stdio role, else operator)")
    ap.add_argument("--server-binary", default=os.environ.get("X3DRC_SERVE") or shutil.which("x3drc-serve")
                    or "x3drc-serve")
    args = ap.parse_args(argv)
    if args.serve and args.token:
        ap.error("--token goes with --connect; --serve takes --role")
    if args.connect and (args.policy or args.role):
        ap.error("--policy and --role go with --serve; the server at --connect has its own policy")
    try:
        if args.connect:
            client = Client.websocket(args.connect, token=args.token, name="x3drc-mcp")
        else:
            cmd = [args.server_binary, args.serve, "--stdio"]
            if args.role:
                cmd += ["--stdio-role", args.role]
            if args.policy:
                cmd += ["--policy", args.policy]
            client = Client.stdio(cmd, name="x3drc-mcp")
    except FileNotFoundError:
        sys.exit(f"x3drc-mcp: cannot run {args.server_binary}; pass --server-binary or set X3DRC_SERVE"
                 if args.serve else f"x3drc-mcp: cannot connect to {args.connect}")
    except (BrokenPipeError, ConnectionClosed) as e:
        sys.exit(f"x3drc-mcp: {args.server_binary} stopped before the session opened; its message is above"
                 if args.serve else f"x3drc-mcp: cannot open {args.connect}: {e}")
    except (OSError, ValueError, RpcError) as e:
        sys.exit(f"x3drc-mcp: cannot open {args.connect or args.serve}: {e}")
    try:
        serve(Adapter(client))
    finally:
        client.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

"""MCP adapter: an MCP stdio server whose tools map onto X3DRC methods.

    python -m x3drc.mcp --connect ws://127.0.0.1:8765/x3drc --token OPERATOR_TOKEN
    python -m x3drc.mcp --serve scene.x3d [--policy policy.json] [--role operator]

With --serve the adapter starts `x3drc-serve SCENE --stdio` itself, with the
policy's stdio role (operator without one) unless --role says otherwise. Writes go through update.submit and
the tool waits for the terminal status, so an agent sees applied, superseded,
filtered or the failure. The adapter never retries a submission.

It serves both kinds of MCP client: those that open with an `initialize`
handshake (2025-06-18, 2025-11-25) and those that send their version in each
request's `_meta` (2026-07-28).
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

# Newest first. A client that asks `initialize` for another version gets the first.
HANDSHAKE_VERSIONS = ("2025-11-25", "2025-06-18")
# Versions a request names in its own _meta.
REQUEST_VERSIONS = ("2026-07-28",)
META = "io.modelcontextprotocol/"
SERVER_INFO = {"name": "x3drc-mcp", "version": "0.2"}
CAPABILITIES = {"tools": {"listChanged": False}}

READ_ONLY = {"readOnlyHint": True, "openWorldHint": False}

OP = {"type": "object", "required": ["op", "at"], "properties": {
    "op": {"enum": ["set", "setIndex", "append", "removeIndex", "clear", "send"]},
    "at": {"type": "string"},
    "index": {"type": "integer", "minimum": 0},
    "value": {}}}

TOOLS: list[dict] = [
    {
        "name": "x3d_query",
        "title": "Find scene nodes",
        "annotations": READ_ONLY,
        "description": "Find scene nodes by DEF name, node type or EXPORT; with no arguments, "
                       "list them. Returns handles (n-…), paths and types, one page at a time: "
                       "pass next as cursor for more. Use a path, or $ and the handle ($n-1), "
                       "as the node in other tools.",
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
        "title": "Describe a node",
        "annotations": READ_ONLY,
        "description": "List a node's fields: name, type, access, whether readable and "
                       "writable, enum tokens, allowed range and label. Editors also get the "
                       "node's placements (parent, field, index) and its world bounding box.",
        "inputSchema": {"type": "object", "required": ["at"], "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address: Name, $n-…, /roots/0"}}},
    },
    {
        "name": "x3d_read",
        "title": "Read fields",
        "annotations": READ_ONLY,
        "description": "Read field values at one tick boundary. Addresses are node#field, such "
                       "as Lamp#intensity or $n-1#translation. Each field has its own value or error.",
        "inputSchema": {"type": "object", "required": ["fields"], "additionalProperties": False, "properties": {
            "fields": {"type": "array", "items": {"type": "string"}}}},
    },
    {
        "name": "x3d_tree",
        "title": "Show the scene tree",
        "annotations": READ_ONLY,
        "description": "The nodes below a node, or below the scene's root nodes, in document "
                       "order: handle, type, DEF name, field, index and depth. more means that a "
                       "node has children deeper than asked for; inline marks a loaded Inline. "
                       "Needs the editor role.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address; absent for the whole scene"},
            "depth": {"type": "integer", "minimum": 0, "description": "levels below the first rows; default 2"},
            "cursor": {"type": "string"},
            "limit": {"type": "integer", "minimum": 1}}},
    },
    {
        "name": "x3d_routes",
        "title": "List ROUTEs",
        "annotations": READ_ONLY,
        "description": "The scene's ROUTEs, or those at one node, as from and to with handle and "
                       "field. Needs the editor role.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address; absent for every ROUTE"},
            "cursor": {"type": "string"},
            "limit": {"type": "integer", "minimum": 1}}},
    },
    {
        "name": "x3d_export",
        "title": "Export as X3D text",
        "annotations": READ_ONLY,
        "description": "The scene as it is now, or one node with what is below it, as a complete "
                       "X3D document that loads again. Needs the editor role.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address; absent for the whole scene"},
            "encoding": {"enum": ["XML", "ClassicVRML", "JSON"], "default": "XML"}}},
    },
    {
        "name": "x3d_write",
        "title": "Change fields",
        "annotations": {"readOnlyHint": False, "openWorldHint": False},
        "description": "Apply ops in one tick and wait for the outcome. Ops: set "
                       "{at, value}, setIndex {at, index, value}, append {at, value}, "
                       "removeIndex {at, index}, clear {at}, and send {at, value} for one event to an "
                       "inputOnly field such as set_bind; at is node#field. Values use X3D "
                       "JSON forms: numbers, strings for enums, and flat arrays for vectors, "
                       "colors and lists of them ([0,0,0, 1,0,0] is two MFVec3f points). "
                       "If one op is invalid, none is applied.",
        "inputSchema": {"type": "object", "required": ["ops"], "additionalProperties": False, "properties": {
            "ops": {"type": "array", "items": OP}}},
    },
    {
        "name": "x3d_edit",
        "title": "Add, move and remove nodes",
        "annotations": {"readOnlyHint": False, "destructiveHint": True, "openWorldHint": False},
        "description": "Change the structure of the scene: insert, move and remove nodes, and add "
                       "and remove ROUTEs. The whole call happens in one tick, or nothing does. "
                       "Example, a red box above the floor that tells when it is touched:\n"
                       '{"edits": [{"edit": "insert", "as": "box", "text": "<Transform DEF=\'RedBox\' '
                       "translation='0 1 0'><Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance>"
                       "<Box size='1 1 1'/></Shape><TouchSensor DEF='Touch'/></Transform>\"}], "
                       '"ops": [{"op": "set", "at": "$box#scale", "value": [2, 2, 2]}]}\n'
                       "insert takes X3D text (XML, ClassicVRML or JSON), or node to show a node in a second "
                       "place. into is the parent (absent: the root nodes), field its node field (absent: the "
                       "usual one), before a sibling to stand in front of (absent: the end). as names the new "
                       "node for the rest of the call: $box, or $box::Touch for a DEF inside its text. move "
                       "keeps the node's handle and ROUTEs. remove takes from {into, field} when the node "
                       "stands in several places, or all. addRoute and removeRoute join from and to, each "
                       "node#field. ops are those of x3d_write. The answer has the handles of new nodes. "
                       "Text cannot hold a Script, shader or Inline, or a url the policy does not allow, "
                       "unless the role is admin. insert with the handle of a node that you removed puts "
                       "it back.",
        "inputSchema": {"type": "object", "required": ["edits"], "additionalProperties": False, "properties": {
            "edits": {"type": "array", "items": {"type": "object", "required": ["edit"],
                                                 "additionalProperties": False,
                                                 "properties": {
                "edit": {"enum": ["insert", "move", "remove", "addRoute", "removeRoute"]},
                "text": {"type": "string", "description": "insert: X3D nodes and statements"},
                "node": {"type": "string", "description": "node address; for insert, instead of text"},
                "into": {"type": "string", "description": "node address of the new parent"},
                "field": {"type": "string"},
                "before": {"type": "string", "description": "node address of the next sibling"},
                "as": {"type": "string", "description": "insert: a name for the new node in this call"},
                "from": {"description": "move and remove: {into, field, index}; ROUTEs: node#field"},
                "to": {"type": "string", "description": "ROUTEs: node#field"},
                "all": {"type": "boolean", "description": "remove: from every place"}}}},
            "ops": {"type": "array", "items": OP}}},
    },
    {
        "name": "x3d_watch",
        "title": "Watch fields",
        "annotations": READ_ONLY,
        "description": "Subscribe to fields for a few seconds and return the changes seen, "
                       "with the initial values.",
        "inputSchema": {"type": "object", "required": ["fields"], "additionalProperties": False, "properties": {
            "fields": {"type": "array", "items": {"type": "string"}},
            "seconds": {"type": "number", "minimum": 0, "maximum": 30, "default": 1},
            "policy": {"enum": ["latest", "every"], "default": "latest"}}},
    },
    {
        "name": "x3d_status",
        "title": "World clock",
        "annotations": READ_ONLY,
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


class ProtocolError(Exception):
    """A JSON-RPC error answer."""

    def __init__(self, code: int, message: str, data: dict | None = None):
        super().__init__(message)
        self.error: dict = {"code": code, "message": message}
        if data is not None:
            self.error["data"] = data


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
        if name == "x3d_tree":
            return c.call("scene.tree", args)
        if name == "x3d_routes":
            return c.call("scene.routes", args)
        if name == "x3d_export":
            return c.export(**args)
        if name == "x3d_write":
            return c.submit(args["ops"]).wait(timeout=30)
        if name == "x3d_edit":
            return c.edit(args["edits"], args.get("ops", ())).wait(timeout=30)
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

    def instructions(self) -> str:
        role = (self.client.session or {}).get("role", "operator")
        text = (f"Tools act on a live X3D world through X3DRC as the {role} role. Start with x3d_query to "
                "find nodes, then x3d_describe for a node's fields. A field's address is node#field, such as "
                "Lamp#intensity.")
        if role in ("observer", "operator"):
            text += " You see only the nodes and fields the server's policy exposes"
            try:
                if not self.client.query(limit=1)["nodes"]:
                    text += "; it exposes none, so ask the user to add expose rules or give a higher role"
            except (RpcError, ConnectionClosed, TimeoutError):
                pass
            text += "."
        if role in ("editor", "admin"):
            text += " x3d_tree shows how the nodes hang together, and x3d_export gives the scene as X3D text."
            if "update.structure" in (self.client.session or {}).get("granted", ()):
                text += " x3d_edit adds, moves and removes nodes."
            else:
                text += " x3d_edit is off: the server's policy does not let this role change the structure."
        if role == "observer":
            text += " You cannot write."
        return text

    def handle(self, msg: dict) -> dict | None:
        mid = msg.get("id")
        if mid is None:
            return None  # notifications such as notifications/initialized
        try:
            return {"jsonrpc": "2.0", "id": mid, "result": self._result(msg.get("method"), msg.get("params"))}
        except ProtocolError as e:
            return {"jsonrpc": "2.0", "id": mid, "error": e.error}

    def _result(self, method: Any, params: Any) -> dict:
        params = {} if params is None else params
        if not isinstance(params, dict):
            raise ProtocolError(-32602, "params must be an object")
        meta = params.get("_meta")
        meta = meta if isinstance(meta, dict) else {}
        # The version in a request's own _meta marks a client that never sends initialize.
        stateless = META + "protocolVersion" in meta or method == "server/discover"
        if stateless:
            version = meta.get(META + "protocolVersion")
            if not isinstance(version, str) or not isinstance(meta.get(META + "clientCapabilities"), dict):
                raise ProtocolError(-32602, f"params._meta needs {META}protocolVersion and "
                                            f"{META}clientCapabilities")
            if version not in REQUEST_VERSIONS:
                raise ProtocolError(-32022, "Unsupported protocol version",
                                    {"supported": list(REQUEST_VERSIONS), "requested": version})
        if method == "tools/list":
            result: dict = {"tools": TOOLS}
        elif method == "tools/call":
            result = self._call(params)
        elif method == "server/discover":
            result = {"supportedVersions": list(REQUEST_VERSIONS), "capabilities": CAPABILITIES,
                      "instructions": self.instructions()}
        elif method == "initialize" and not stateless:
            asked = params.get("protocolVersion")
            result = {"protocolVersion": asked if asked in HANDSHAKE_VERSIONS else HANDSHAKE_VERSIONS[0],
                      "capabilities": CAPABILITIES, "serverInfo": SERVER_INFO,
                      "instructions": self.instructions()}
        elif method == "ping" and not stateless:
            result = {}
        else:
            raise ProtocolError(-32601, f"unknown method {method}")
        if stateless:
            result = {"resultType": "complete", **result, "_meta": {META + "serverInfo": SERVER_INFO}}
            if method != "tools/call":
                result.update(ttlMs=3600000, cacheScope="private")
        return result

    def _call(self, params: dict) -> dict:
        name, args = params.get("name"), params.get("arguments")
        args = {} if args is None else args
        if not isinstance(name, str) or not isinstance(args, dict):
            raise ProtocolError(-32602, "params need a tool name and an arguments object")
        if name not in (t["name"] for t in TOOLS):
            raise ProtocolError(-32602, f"unknown tool {name}; the tools are " + ", ".join(t["name"] for t in TOOLS))
        # Everything past here is a tool result: an agent reads those and can correct itself.
        error: dict | None = None
        out: Any = None
        try:
            out = self.call_tool(name, args)
        except ValueError as e:
            error = {"kind": "invalid_arguments", "message": str(e)}
        except RpcError as e:
            # The JSON-RPC codes have no kind of their own; bad params are bad arguments here.
            kind = e.kind or ("invalid_arguments" if e.code == -32602 else "internal")
            error = {"code": e.code, "kind": kind, "message": e.message, "data": e.data}
        except (ConnectionClosed, TimeoutError) as e:
            error = {"kind": "unavailable", "message": str(e)}
        except Exception as e:  # one failing tool call never ends the server
            error = {"kind": "internal", "message": repr(e)}
        text = json.dumps({"error": error} if error else out, separators=(",", ":"))
        return {"content": [{"type": "text", "text": text}], "isError": error is not None}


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
    ap = argparse.ArgumentParser(prog="x3drc-mcp", description="An MCP server on stdin and stdout whose tools read, "
                                 "write, edit and watch a running X3D scene over X3DRC.")
    target = ap.add_mutually_exclusive_group(required=True)
    target.add_argument("--connect", metavar="URL", help="ws:// URL of a running X3DRC server")
    target.add_argument("--serve", metavar="SCENE", help="start x3drc-serve on SCENE over stdio")
    ap.add_argument("--token", help="X3DRC token (with --connect); its role comes from the server policy")
    ap.add_argument("--policy", help="policy file for --serve")
    ap.add_argument("--role", help="stdio role for --serve (default: the policy's stdio role, else operator)")
    ap.add_argument("--server-binary", default=os.environ.get("X3DRC_SERVE") or shutil.which("x3drc-serve")
                    or "x3drc-serve",
                    help="the x3drc-serve binary for --serve (default: $X3DRC_SERVE, else x3drc-serve on PATH)")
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
        hint = "; pass one with --token" if getattr(e, "kind", "") == "auth_failed" else ""
        sys.exit(f"x3drc-mcp: cannot open {args.connect or args.serve}: {e}{hint}")
    try:
        serve(Adapter(client))
    finally:
        client.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

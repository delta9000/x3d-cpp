"""MCP adapter: an MCP stdio server whose tools map onto X3DRC methods.

    python -m x3drc.mcp --connect ws://127.0.0.1:8765/x3drc --token OPERATOR_TOKEN
    python -m x3drc.mcp --serve scene.x3d [--policy policy.json] [--role operator]

With --serve the adapter starts `x3drc-serve SCENE --stdio` itself, with the
policy's stdio role (operator without one) unless --role says otherwise.
x3d_write, x3d_edit and x3d_click wait for the terminal status, so an agent sees
applied, superseded, filtered or the failure. The adapter never retries a submission.

The adapter answers its MCP client also when the scene does not load or the server
is away: each tool call then says why and tries again.

It serves both kinds of MCP client: those that open with an `initialize`
handshake (2025-06-18, 2025-11-25) and those that send their version in each
request's `_meta` (2026-07-28).
"""

from __future__ import annotations

import argparse
import base64
import collections
import contextlib
import json
import math
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from typing import Any, Callable, Iterator, NoReturn

from ._watch import ClickEffects, report
from .client import Client, ConnectionClosed, RpcError, StdioTransport, Subscription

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

POINT = {"type": "array", "items": {"type": "number"}}
VIEW = {"type": "object", "additionalProperties": False,
        "description": "where to look from; absent for the current view", "properties": {
            "viewpoint": {"type": "string", "description": "a Viewpoint by DEF, description or number from 1"},
            "frame": {"type": "string", "description": "node address: back away until it fills the view"},
            "whole": {"type": "boolean", "description": "true: back away until the whole scene fills the view"},
            "from": {**POINT, "description": "a point [x, y, z] to look from"},
            "to": {**POINT, "description": "with from, the point to look at; default [0, 0, 0]"}}}
SIDE = {"type": "integer", "minimum": 1, "description": "pixels; default 640 wide, 480 high"}
WATCH = {
    "watch": {"type": "array", "items": {"type": "string"},
              "description": "fields to watch from before the change, as node#field"},
    "seconds": {"type": "number", "minimum": 0, "maximum": 30, "default": 1,
                "description": "how long to watch after the change"}}
ENCODINGS = {".x3d": "XML", ".x3dv": "ClassicVRML", ".x3dj": "JSON", ".json": "JSON"}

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
                       "node's placements (parent, field, index) and bounds, its box in world "
                       "coordinates. A reused node has one box around all its places in bounds and "
                       "the box of each in boundsEach.",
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
        "name": "x3d_save",
        "title": "Save as a file",
        "annotations": {"readOnlyHint": False, "destructiveHint": True, "openWorldHint": False},
        "description": "Write what x3d_export gives to a file and check it: loads tells whether it "
                       "loads again, valid whether x3d validate accepts it, findings what it reports. The file "
                       "has the values of this moment, such as a door that a click opened. It "
                       "goes below the folder that the user named with --write-dir. Relative urls in it "
                       "stay as written, so they work from the scene's own folder.",
        "inputSchema": {"type": "object", "required": ["file"], "additionalProperties": False, "properties": {
            "file": {"type": "string", "description": "path below that folder, ending in .x3d, .x3dv, .x3dj or .json"},
            "at": {"type": "string", "description": "node address; absent for the whole scene"},
            "overwrite": {"type": "boolean", "description": "replace a file that is there"}}},
    },
    {
        "name": "x3d_render",
        "title": "Look at the scene",
        "annotations": READ_ONLY,
        "description": "A picture of the scene as it is now, from the current view or another one. "
                       "The text beside it tells how many shapes are in view and, when the picture is "
                       "empty, why. Looking binds no Viewpoint and changes nothing.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
            "view": VIEW, "width": SIDE, "height": SIDE}},
    },
    {
        "name": "x3d_click",
        "title": "Click in the scene",
        "annotations": {"readOnlyHint": False, "openWorldHint": False},
        "description": "Press and release the pointer as a visitor would. Give at, a sensor, Anchor or other "
                       "node, or x and y, a position in the picture that x3d_render makes with the same "
                       "view, width and height: 0, 0 is its top left corner and 1, 1 its bottom right. to drags "
                       "to another position before the release, for a PlaneSensor, SphereSensor or "
                       "CylinderSensor. The answer has the sensors that took the press, and in effects "
                       "the changes that ROUTEs carried on from them. When something is in the way, it says what.",
        "inputSchema": {"type": "object", "additionalProperties": False, "properties": {
            "at": {"type": "string", "description": "node address"},
            "x": {"type": "number", "minimum": 0, "maximum": 1},
            "y": {"type": "number", "minimum": 0, "maximum": 1},
            "to": {**POINT, "description": "drag to this position [x, y]"},
            "view": VIEW, "width": SIDE, "height": SIDE, **WATCH}},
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
                       "If one op is invalid, none is applied. watch reports how fields change after it.",
        "inputSchema": {"type": "object", "required": ["ops"], "additionalProperties": False, "properties": {
            "ops": {"type": "array", "items": OP}, **WATCH}},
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
                       "it back. watch reports how fields change after it, those of new nodes too, by DEF or as $box#translation.",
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
            "ops": {"type": "array", "items": OP}, **WATCH}},
    },
    {
        "name": "x3d_watch",
        "title": "Watch fields",
        "annotations": READ_ONLY,
        "description": "Watch fields for a few seconds. Each comes with its value before and its "
                       "changes: all of them when they are few, else first, last, min, max and how many "
                       "a second. detail changes lists every change. To see what a change of your "
                       "own does, use watch in x3d_write, x3d_edit or x3d_click instead.",
        "inputSchema": {"type": "object", "required": ["fields"], "additionalProperties": False, "properties": {
            "fields": {"type": "array", "items": {"type": "string"}},
            "seconds": {"type": "number", "minimum": 0, "maximum": 30, "default": 1},
            "policy": {"enum": ["latest", "every"], "default": "latest",
                       "description": "latest: one value a tick; every: each event"},
            "detail": {"enum": ["summary", "changes"], "default": "summary"}}},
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
    "number": lambda v: not isinstance(v, bool) and (isinstance(v, int) or isinstance(v, float) and math.isfinite(v)),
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


class Unavailable(Exception):
    """There is no session with a world; the message says why."""


class Reconnected(Exception):
    """The session is a new one, so the handles in a call name nothing any more."""


WIRE_NAMES = {"scene.query": "x3d_query", "scene.describe": "x3d_describe", "scene.read": "x3d_read",
              "scene.tree": "x3d_tree", "scene.routes": "x3d_routes", "scene.export": "x3d_export",
              "update.submit": "x3d_write", "update.structure": "x3d_edit", "events.subscribe": "x3d_watch",
              "view.render": "x3d_render", "pointer.click": "x3d_click", "session.ping": "x3d_status"}
_WIRE = re.compile("|".join(re.escape(name) for name in WIRE_NAMES))


def tool_names(message: str) -> str:
    """A server's message with its methods called as the tools are."""
    return _WIRE.sub(lambda m: WIRE_NAMES[m[0]], message)


def _has_handle(value: Any) -> bool:
    if isinstance(value, dict):
        return any(_has_handle(v) for v in value.values())
    if isinstance(value, list):
        return any(_has_handle(v) for v in value)
    return isinstance(value, str) and value.startswith("$n-")


class Adapter:
    """The tools on one session: `client`, or what `connect` opens, again whenever it has
    dropped. `write_dir` is the folder x3d_save may write to."""

    def __init__(self, client: Client | None = None, *, connect: Callable[[], Client] | None = None,
                 write_dir: str | None = None):
        self.client = client
        self.connect = connect
        self.write_dir = write_dir
        self.world = self._world()
        self.note = ""

    def _world(self) -> str | None:
        session = self.client.session if self.client else None
        return ((session or {}).get("clock") or {}).get("world")

    def open(self) -> Client:
        """The session, opened when there is none. Raises Unavailable with the reason."""
        if self.client is not None and (not self.client.closed or self.connect is None):
            return self.client
        if self.client is not None:
            self.client.close()  # reaps a server that --serve started
            self.client = None
        if self.connect is None:
            raise Unavailable("there is no connection")
        self.client = self.connect()
        before, self.world = self.world, self._world()
        if before == self.world:
            self.note = "The connection had dropped and is open again. Handles from before no longer hold."
        elif before is not None:
            self.note = ("The server was started again: this is a new world, as its file describes it. Changes "
                         "made before are gone, and handles from before no longer hold.")
        return self.client

    def close(self) -> None:
        if self.client is not None:
            self.client.close()

    @contextlib.contextmanager
    def _watching(self, c: Client, args: dict) -> Iterator[Callable[[dict], None]]:
        """Watches args["watch"] around a change. The body hands the change's final status to
        the function it gets, which waits and adds `watched` to it."""
        made = {f"${e['as']}": i for i, e in enumerate(args.get("edits", ())) if e.get("as")}
        texts = [str(e["text"]) for e in args.get("edits", ()) if e.get("text")]
        subs: list[Subscription] = []
        later, now = [], []

        def finish(status: dict) -> None:
            # The change is made: nothing that goes wrong here may hide its status.
            if status["state"] != "processed" or not args.get("watch"):
                return
            seconds = float(args.get("seconds", 1))
            refused = []
            for name in later:
                try:
                    at = self._new_name(name, made, status) if name.startswith("$") else name
                    subs.append(c.subscribe([at], initial=True))
                    subs[-1].initial[0]["at"] = name
                except (RpcError, ValueError, ConnectionClosed, TimeoutError) as e:
                    refused.append({"at": name, "error": {"message": tool_names(getattr(e, "message", str(e)))}})
            time.sleep(seconds)
            since = status.get("pressTick", status["tick"])
            status["watched"] = [line for sub in subs for line in report(sub, seconds, since)] + refused
            if c.closed:
                status["note"] = "the change was made, and the connection dropped while watching it"

        try:
            for field in args.get("watch", ()):
                node = re.split("::|#", field)[0]
                if node in made:
                    later.append(field)
                elif any(node in text for text in texts):
                    # A node of the scene, or one that the text adds.
                    try:
                        subs.append(c.subscribe([field], initial=True))
                    except RpcError as e:
                        if e.kind != "not_found":
                            raise
                        later.append(field)
                else:
                    now.append(field)
            if now:
                subs.append(c.subscribe(now, initial=True))
            yield finish
        finally:
            for sub in subs:
                with contextlib.suppress(RpcError, ConnectionClosed, TimeoutError):
                    sub.close()

    @staticmethod
    def _new_name(field: str, made: dict[str, int], status: dict) -> str:
        """`$box#field` or `$box::Name#field` of this call, by the handle the node got."""
        node, _, name = field.partition("#")
        box, _, inner = node.partition("::")
        edit = status["edits"][made[box]]
        handle = edit.get("names", {}).get(inner) if inner else edit["nodes"][0]["h"]
        if handle is None:
            raise ValueError(f"watch: the text of {box} has no DEF {inner}")
        return f"${handle}#{name}"

    def _click(self, c: Client, args: dict) -> dict:
        given = {k: v for k, v in args.items() if k not in ("watch", "seconds")}
        effects = ClickEffects(c)
        try:
            with self._watching(c, args) as finish:
                status = c.click(**given).wait(timeout=30)
                if status["state"] != "processed":
                    return status
                finish(status)
                seconds = float(args.get("seconds", 1))
                if not args.get("watch") and effects.sub is not None and status["click"].get("sensors"):
                    time.sleep(seconds)
                try:
                    status.update(effects.report(status["click"], status["pressTick"], seconds))
                except (ConnectionClosed, TimeoutError):
                    status["note"] = "the click was made, and the connection dropped before its effects were known"
                    return status
                if not status["click"]["hit"]:
                    status["note"] = "nothing is there: the press met no shape"
                elif not status["click"].get("sensors") and not status["click"].get("anchor"):
                    sees_all = (c.session or {}).get("role") in ("editor", "admin")
                    status["note"] = "no sensor or Anchor " + ("" if sees_all else "that this role can see ") + "took the press"
                return status
        finally:
            with contextlib.suppress(RpcError, ConnectionClosed, TimeoutError):
                effects.close()

    @staticmethod
    def _write(path: pathlib.Path, data: bytes, overwrite: bool) -> None:
        """Whole or not at all, also when another program reads it now. Without `overwrite` a file
        that came up in the meantime raises FileExistsError."""
        mode = path.stat().st_mode & 0o777 if path.exists() else 0o644
        handle, partial = tempfile.mkstemp(dir=path.parent, prefix=".x3d-save-")
        try:
            with os.fdopen(handle, "wb") as f:
                f.write(data)
            os.chmod(partial, mode)
            if overwrite:
                os.replace(partial, path)
                return
            os.close(os.open(path, os.O_CREAT | os.O_EXCL))  # ours from here on
            try:
                os.replace(partial, path)
            except BaseException:
                os.unlink(path)
                raise
        except BaseException:
            os.unlink(partial)
            raise

    def _save(self, c: Client, args: dict) -> dict:
        if not self.write_dir:
            raise ValueError("this adapter may not write files; the user allows a folder with --write-dir, "
                             "and x3d_export gives the text")
        base = pathlib.Path(self.write_dir).resolve()
        if not base.is_dir():
            raise ValueError(f"--write-dir names {base}, and there is no such folder; the user can make it")
        encoding = ENCODINGS.get(pathlib.Path(args["file"]).suffix.lower())
        if encoding is None:
            raise ValueError("file must end in " + ", ".join(ENCODINGS))
        overwrite = bool(args.get("overwrite"))
        there = ValueError(f"{args['file']} is there already; choose another name or pass overwrite")
        try:
            path = (base / args["file"]).resolve()
            if base not in path.parents:
                raise ValueError(f"file must be below {base}")
            if not path.parent.is_dir():
                raise ValueError(f"there is no folder {path.parent}")
            if path.is_dir() or (path.exists() and not overwrite):
                raise there
        except OSError as e:
            raise ValueError(f"cannot write {args['file']}: {e.strerror or e}") from e
        out = c.export(args.get("at"), encoding, check=True)
        data = out.pop("text").encode()
        try:
            if path.exists() and not out["loads"]:
                raise ValueError(f"{path} is left as it was, because the new text would not load: {out.get('problem')}")
            self._write(path, data, overwrite)
        except FileExistsError as e:
            raise there from e
        except OSError as e:
            raise ValueError(f"cannot write {args['file']}: {e.strerror or e}") from e
        return {"file": str(path), "bytes": len(data), **out}

    def call_tool(self, name: str, args: dict) -> Any:
        """Run tool `name`. Unknown tools raise KeyError and arguments that do not
        match the tool's inputSchema raise ValueError, both before any wire call."""
        schema = next((t["inputSchema"] for t in TOOLS if t["name"] == name), None)
        if schema is None:
            raise KeyError(name)
        check_arguments(schema, args)
        c = self.open()
        if self.note and _has_handle(args):
            raise Reconnected("Nothing was done, because the call names a handle; find the node again with x3d_query.")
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
        if name == "x3d_save":
            return self._save(c, args)
        if name == "x3d_render":
            return c.render(**args)
        if name == "x3d_click":
            return self._click(c, args)
        if name in ("x3d_write", "x3d_edit"):
            with self._watching(c, args) as finish:
                sub = c.submit(args["ops"]) if name == "x3d_write" else c.edit(args["edits"], args.get("ops", ()))
                status = sub.wait(timeout=30)
                finish(status)
                return status
        if name == "x3d_watch":
            seconds = float(args.get("seconds", 1))
            sub = c.subscribe(args["fields"], policy=args.get("policy", "latest"), initial=True)
            try:
                time.sleep(seconds)
                if args.get("detail") == "changes":
                    changes = sub.drain()
                    return {"initial": sub.initial, "changes": changes, "lost": sub.lost, "overflow": sub.overflows}
                return {"seconds": seconds, "fields": report(sub, seconds)}
            finally:
                with contextlib.suppress(RpcError, ConnectionClosed, TimeoutError):
                    sub.close()
        if name == "x3d_status":
            return c.ping()
        raise KeyError(name)

    def instructions(self) -> str:
        try:
            client = self.open()
        except Unavailable as e:
            return ("Tools act on a live X3D world through X3DRC, but there is none yet: " + str(e) +
                    " Tell the user. Each tool call tries again.")
        session = client.session or {}
        role, granted = session.get("role", "operator"), session.get("granted", ())
        text = (f"Tools act on a live X3D world through X3DRC as the {role} role. Start with x3d_query to "
                "find nodes, then x3d_describe for a node's fields. A field's address is node#field, such as "
                "Lamp#intensity.")
        if role in ("observer", "operator"):
            text += " You see only the nodes and fields the server's policy exposes"
            try:
                if not client.query(limit=1)["nodes"]:
                    text += "; it exposes none, so ask the user to add expose rules or give a higher role"
            except (RpcError, ConnectionClosed, TimeoutError):
                pass
            text += "."
        if role in ("editor", "admin"):
            text += " x3d_tree shows how the nodes hang together, and x3d_export gives the scene as X3D text."
            if "update.structure" in granted:
                text += " x3d_edit adds, moves and removes nodes."
            else:
                text += " x3d_edit is off: the server's policy does not let this role change the structure."
        if "view.render" in granted:
            text += " x3d_render shows a picture of the world: look before and after you change it."
        if "pointer.click" in granted:
            text += " x3d_click presses a sensor by name and tells what follows."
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
            error = {"code": e.code, "kind": kind, "message": tool_names(e.message), "data": e.data}
        except Reconnected as e:
            error = {"kind": "reconnected", "message": str(e)}
        except (Unavailable, ConnectionClosed, TimeoutError) as e:
            error = {"kind": "unavailable", "message": str(e)}
        except Exception as e:  # one failing tool call never ends the server
            error = {"kind": "internal", "message": repr(e)}
        content: list[dict] = []
        if isinstance(out, dict):
            if isinstance(out.get("png"), bytes):
                content.append({"type": "image", "mimeType": "image/png",
                                "data": base64.b64encode(out.pop("png")).decode()})
            if isinstance(out.get("error"), dict) and "message" in out["error"]:
                out["error"]["message"] = tool_names(out["error"]["message"])
        text = json.dumps({"error": error} if error else out, separators=(",", ":"))
        content.append({"type": "text", "text": text})
        if self.note:
            content.append({"type": "text", "text": self.note})
            self.note = ""
        return {"content": content, "isError": error is not None}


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


class ServedScene(StdioTransport):
    """x3drc-serve as a child process. What it prints on stderr goes on to ours, and its
    last lines are kept to say why it ended."""

    def __init__(self, argv: list[str]):
        super().__init__(argv, stderr=subprocess.PIPE)
        self.said: "collections.deque[str]" = collections.deque(maxlen=8)
        self._stderr = threading.Thread(target=self._listen, daemon=True)
        self._stderr.start()

    def _listen(self) -> None:
        for line in iter(lambda: self.proc.stderr.readline(65536), b""):
            text = line.decode(errors="replace")
            self.said.append(text.strip())
            sys.stderr.write(text)
            sys.stderr.flush()
        self.proc.stderr.close()

    def last_words(self) -> str:
        """What the process printed, once it has ended."""
        self._stderr.join(timeout=2)
        return " ".join(line for line in self.said if line)[-2000:]


def connect(args: argparse.Namespace) -> Client:
    """A session as the command line asks for it. Raises Unavailable with the reason."""
    if args.connect and (args.policy or args.role):
        raise Unavailable("--policy and --role go with --serve; the server at --connect has its own policy.")
    if args.serve and args.token:
        raise Unavailable("--token goes with --connect; --serve takes --role.")
    if args.connect:
        try:
            return Client.websocket(args.connect, token=args.token, name="x3drc-mcp")
        except (OSError, ValueError, RpcError, ConnectionClosed) as e:
            hint = "; pass one with --token" if getattr(e, "kind", "") == "auth_failed" else ""
            raise Unavailable(f"cannot connect to {args.connect}: {e}{hint}.") from e
    cmd = [args.server_binary, args.serve, "--stdio"]
    if args.role:
        cmd += ["--stdio-role", args.role]
    if args.policy:
        cmd += ["--policy", args.policy]
    try:
        transport = ServedScene(cmd)
    except OSError as e:
        raise Unavailable(f"cannot run {args.server_binary} ({e.strerror or e}); pass --server-binary or set "
                          "X3DRC_SERVE.") from e
    try:
        return Client(transport, name="x3drc-mcp")
    except (OSError, ValueError, RpcError, ConnectionClosed) as e:
        said = transport.last_words()
        raise Unavailable(f"cannot serve {args.serve}: " + (said or f"{e}.")) from e


class _Parser(argparse.ArgumentParser):
    """Exits 1, as x3d and x3drc-serve do, and not argparse's 2."""

    def error(self, message: str) -> NoReturn:
        self.print_usage(sys.stderr)
        self.exit(1, f"{self.prog}: error: {message}\n")


def main(argv: list[str] | None = None) -> int:
    ap = _Parser(prog="x3drc-mcp", description="An MCP server on stdin and stdout whose tools read, write, edit, "
                 "watch, look at, click in and save a running X3D scene over X3DRC.",
                 epilog="Exit codes: 0 stdin closed, 1 a command line that does not parse. A scene, policy, role "
                 "or server that cannot be used does not end the adapter: each tool call gives the reason.")
    target = ap.add_mutually_exclusive_group(required=True)
    target.add_argument("--connect", metavar="URL", help="ws:// URL of a running X3DRC server")
    target.add_argument("--serve", metavar="SCENE", help="start x3drc-serve on SCENE over stdio")
    ap.add_argument("--token", help="X3DRC token (with --connect); its role comes from the server policy")
    ap.add_argument("--policy", metavar="FILE", help="policy file for --serve")
    ap.add_argument("--role", help="observer, operator, editor or admin, for --serve (default: the policy's stdio role, "
                    "else operator)")
    ap.add_argument("--server-binary", metavar="PATH", default=os.environ.get("X3DRC_SERVE") or shutil.which("x3drc-serve")
                    or "x3drc-serve",
                    help="the x3drc-serve binary for --serve (default: $X3DRC_SERVE, else x3drc-serve on PATH)")
    ap.add_argument("--write-dir", metavar="DIR", help="a folder that x3d_save may write scene files to (default: none)")
    args = ap.parse_args(argv)
    adapter = Adapter(connect=lambda: connect(args), write_dir=args.write_dir)
    try:
        adapter.open()
    except Unavailable as e:
        # The MCP client hears it too, in the instructions and from each tool.
        print(f"x3drc-mcp: {e}", file=sys.stderr)
    try:
        serve(adapter)
    finally:
        adapter.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())

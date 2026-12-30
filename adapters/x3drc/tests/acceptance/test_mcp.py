"""The MCP adapter over x3drc-serve: pictures, clicks, watching a change, saving,
and what an agent hears when there is no world or a new one."""

from __future__ import annotations

import base64
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import unittest.mock
from pathlib import Path

from x3drc import Client
from x3drc.mcp import Adapter

import test_acceptance

SERVE = test_acceptance.SERVE
ROOM = Path(__file__).parent / "fixtures" / "room.x3d"


def call(adapter: Adapter, name: str, args: dict | None = None) -> dict:
    return adapter.handle({"id": 1, "method": "tools/call", "params": {"name": name, "arguments": args or {}}})["result"]


def text(result: dict) -> dict:
    return json.loads(next(c["text"] for c in result["content"] if c["type"] == "text"))


class Room(unittest.TestCase):
    """Tools on a room with a door that opens when its handle is touched."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = Path(folder.name)
        policy = self.folder / "policy.json"
        policy.write_text('{"structure": "editor"}')
        self.adapter = Adapter(connect=lambda: Client.stdio(
            [SERVE, str(ROOM), "--policy", str(policy), "--stdio", "--stdio-role", "editor", "--rate", "100"]),
            write_dir=str(self.folder))
        self.addCleanup(self.adapter.close)
        self.adapter.instructions()

    def ok(self, name: str, args: dict | None = None) -> dict:
        result = call(self.adapter, name, args)
        self.assertFalse(result["isError"], result)
        return text(result)

    def fails(self, name: str, args: dict) -> dict:
        result = call(self.adapter, name, args)
        self.assertTrue(result["isError"], result)
        out = text(result)["error"]
        return out

    def test_a_picture_comes_as_an_image_with_its_facts(self):
        result = call(self.adapter, "x3d_render", {"width": 64, "height": 48})
        image, facts = result["content"][0], text(result)
        self.assertEqual((image["type"], image["mimeType"]), ("image", "image/png"))
        png = base64.b64decode(image["data"])
        self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack(">II", png[16:24]), (64, 48))
        self.assertEqual(facts["shapes"], 3)
        self.assertGreater(facts["coverage"], 0)
        self.assertNotIn("png", facts)
        away = self.ok("x3d_render", {"view": {"viewpoint": "Away"}})
        self.assertEqual(away["inView"], 0)
        self.assertIn("behind the camera", away["empty"][0])
        self.assertIn("no Viewpoint 'Side'", self.fails("x3d_render", {"view": {"viewpoint": "Side"}})["message"])

    def test_a_click_tells_what_it_set_off(self):
        done = self.ok("x3d_click", {"at": "Handle"})
        self.assertEqual(done["state"], "processed")
        self.assertEqual([s["def"] for s in done["click"]["sensors"]], ["Handle"])
        effects = {e["at"]: e for e in done["effects"]}
        self.assertIn("Handle#touchTime", effects)
        door = effects["Open#value_changed"]  # change by change when a busy machine made few ticks
        self.assertEqual(max(v["value"] for v in door["values"]) if "values" in door else door["max"], [-2, 3, 0])
        self.assertFalse([at for at in effects if at.startswith("Clock")])
        self.assertAlmostEqual(self.ok("x3d_read", {"fields": ["Door#translation"]})["fields"][0]["value"][1], 3)

    def test_a_click_that_is_blocked_or_meets_nothing_says_so(self):
        blocked = self.ok("x3d_click", {"at": "Lost"})
        self.assertEqual(blocked["state"], "failed")
        self.assertEqual(blocked["error"]["message"], "Lost is covered by Curtain in this view")
        self.assertIn("nothing is there", self.ok("x3d_click", {"x": 0.01, "y": 0.01})["note"])
        self.assertIn("no sensor", self.ok("x3d_click", {"at": "Curtain"})["note"])

    def test_a_write_can_be_watched(self):
        done = self.ok("x3d_write", {"ops": [{"op": "set", "at": "Swing#startTime", "value": 0},
                                             {"op": "set", "at": "Swing#loop", "value": True}],
                                     "watch": ["Door#translation", "Paint#diffuseColor"], "seconds": 2})
        door, paint = done["watched"]
        self.assertEqual(door["at"], "Door#translation")
        self.assertEqual(door["before"], [-2, 0, 0])
        self.assertGreater(door["changes"], 8)
        self.assertIn("perSecond", door)
        self.assertEqual((paint["changes"], paint["before"]), (0, [1, 0, 0]))

    def test_an_edit_can_be_watched_by_the_names_it_gives(self):
        done = self.ok("x3d_edit", {
            "edits": [{"edit": "insert", "as": "ball",
                       "text": "<Transform DEF='Ball'><Transform DEF='In'/></Transform>"},
                      {"edit": "addRoute", "from": "Open#value_changed", "to": "$ball#translation"}],
            "ops": [{"op": "set", "at": "Swing#startTime", "value": 0}, {"op": "set", "at": "Swing#loop", "value": True}],
            "watch": ["$ball#translation", "$ball::In#translation", "Ball#translation", "Door#translation"],
            "seconds": 0.5})
        self.assertEqual(done["state"], "processed")
        watched = {w["at"]: w for w in done["watched"]}
        self.assertGreater(watched["$ball#translation"]["changes"], 0)
        self.assertEqual(watched["$ball::In#translation"]["changes"], 0)
        self.assertGreater(watched["Ball#translation"]["changes"], 0)
        self.assertGreater(watched["Door#translation"]["changes"], 0)
        # By DEF from JSON too; a DEF that the scene has already still means the scene's node.
        done = self.ok("x3d_edit", {
            "edits": [{"edit": "insert", "text":
                       '{"X3D": {"@profile": "Interchange", "@version": "4.0", "Scene": '
                       '{"-children": [{"Transform": {"@DEF": "Json"}}]}}}'},
                      {"edit": "insert", "text": "<Transform DEF='Curtain'/>"}],
            "ops": [{"op": "set", "at": "Curtain#translation", "value": [5, 5, 5]}],
            "watch": ["Json#translation", "Curtain#translation"], "seconds": 0.2})
        watched = {w["at"]: w for w in done["watched"]}
        self.assertEqual(watched["Json#translation"]["changes"], 0)
        self.assertEqual(watched["Curtain#translation"]["changes"], 1)

    def test_a_refused_watch_leaves_nothing_subscribed(self):
        self.fails("x3d_edit", {"edits": [{"edit": "insert", "text": "<Transform DEF='Door'/>"}],
                                "watch": ["Door#translation", "Nope#translation"]})
        self.assertEqual(self.adapter.client._subs, {})

    def test_a_change_that_was_made_is_never_reported_as_failed(self):
        done = self.ok("x3d_edit", {"edits": [{"edit": "insert", "as": "b", "text": "<Transform DEF='Dup'/>"}],
                                    "watch": ["$b#nosuch", "$b::Zed#translation", "$b#translation"], "seconds": 0})
        self.assertEqual(done["state"], "processed")
        errors = {w["at"]: w.get("error", {}).get("message", "") for w in done["watched"]}
        self.assertIn("no field nosuch", errors["$b#nosuch"])
        self.assertIn("no DEF Zed", errors["$b::Zed#translation"])
        self.assertEqual(errors["$b#translation"], "")
        write = {"ops": [{"op": "set", "at": "Dup#translation", "value": [1, 0, 0]}], "watch": ["Dup#translation"]}
        self.assertIn("must be a number", self.fails("x3d_write", {**write, "seconds": float("nan")})["message"])
        self.assertEqual(self.ok("x3d_read", {"fields": ["Dup#translation"]})["fields"][0]["value"], [0, 0, 0])

    def test_a_watch_is_a_summary_unless_all_is_asked_for(self):
        line = self.ok("x3d_watch", {"fields": ["Clock#fraction_changed"], "seconds": 2})["fields"][0]
        self.assertGreater(line["changes"], 8)
        self.assertNotIn("values", line)
        self.assertLessEqual(line["min"], line["max"])
        every = self.ok("x3d_watch", {"fields": ["Clock#fraction_changed"], "seconds": 0.2, "detail": "changes"})
        self.assertTrue(every["changes"])

    def test_a_scene_is_saved_below_the_allowed_folder(self):
        saved = self.ok("x3d_save", {"file": "copy.x3d"})
        self.assertTrue(saved["loads"])
        self.assertTrue(saved["valid"], saved)
        self.assertIn("DEF='Handle'", (self.folder / "copy.x3d").read_text().replace('"', "'"))
        self.assertIn("is there already", self.fails("x3d_save", {"file": "copy.x3d"})["message"])
        self.ok("x3d_save", {"file": "copy.x3d", "overwrite": True, "at": "Door"})
        self.assertNotIn("Curtain", (self.folder / "copy.x3d").read_text())
        self.ok("x3d_save", {"file": "copy.x3dv"})
        for bad in ("../out.x3d", "/tmp/out.x3d", "copy.txt", "none/copy.x3d", "."):
            self.assertEqual(self.fails("x3d_save", {"file": bad})["kind"], "invalid_arguments", bad)
        if os.name != "nt":
            (self.folder / "way").symlink_to(tempfile.gettempdir())
            self.assertIn("must be below", self.fails("x3d_save", {"file": "way/out.x3d"})["message"])
        self.assertIn("cannot write", self.fails("x3d_save", {"file": "a" * 400 + ".x3d"})["message"])
        with unittest.mock.patch("os.replace", side_effect=OSError(28, "No space left on device")):
            self.assertIn("No space left", self.fails("x3d_save", {"file": "full.x3d"})["message"])
        self.assertFalse((self.folder / "full.x3d").exists())
        # A file that comes up during the export is not replaced.
        export = self.adapter.client.export

        def slow(*args, **kw):
            (self.folder / "race.x3d").write_text("mine")
            return export(*args, **kw)
        self.adapter.client.export = slow
        self.assertIn("is there already", self.fails("x3d_save", {"file": "race.x3d"})["message"])
        # Nor is a good file by a text that does not load.
        self.adapter.client.export = lambda *args, **kw: {**export(*args, **kw), "loads": False, "problem": "line 1: no"}
        self.assertIn("left as it was", self.fails("x3d_save", {"file": "race.x3d", "overwrite": True})["message"])
        self.assertEqual((self.folder / "race.x3d").read_text(), "mine")
        self.assertEqual([p.name for p in self.folder.glob(".x3d-save-*")], [])
        self.adapter.write_dir = None
        self.assertIn("--write-dir", self.fails("x3d_save", {"file": "a.x3d"})["message"])

    def test_a_save_says_what_validate_would_report(self):
        self.ok("x3d_edit", {"edits": [{"edit": "insert", "text": "<Group DEF='a b'/>"}]})
        saved = self.ok("x3d_save", {"file": "copy.x3d"})
        self.assertTrue(saved["loads"])
        self.assertFalse(saved["valid"])
        self.assertIn("a b", " ".join(saved["findings"]))

    def test_messages_name_the_tools(self):
        message = self.fails("x3d_describe", {"at": "Dor"})["message"]
        self.assertIn("did you mean Door?", message)
        self.assertIn("x3d_query", message)
        self.assertNotIn("scene.query", message)

    def test_a_world_that_ended_is_opened_again_as_a_new_one(self):
        handle = self.ok("x3d_query", {"name": "Door"})["nodes"][0]["h"]
        process = self.adapter.client.transport.proc
        process.kill()
        process.wait()
        self.assertTrue(test_acceptance.wait_for(lambda: self.adapter.client.closed))
        self.adapter.instructions()  # tells nobody of the new world
        result = call(self.adapter, "x3d_describe", {"at": f"${handle}"})
        self.assertTrue(result["isError"])
        self.assertEqual(text(result)["error"]["kind"], "reconnected")
        self.assertIn("a new world", result["content"][-1]["text"])
        result = call(self.adapter, "x3d_describe", {"at": "Door"})
        self.assertFalse(result["isError"])
        self.assertEqual(len(result["content"]), 1)


class Setup(unittest.TestCase):
    """`x3drc-mcp` answers the MCP client whatever is wrong with its command line."""

    def talk(self, *flags: str) -> tuple[str, dict]:
        proc = subprocess.Popen([sys.executable, "-m", "x3drc.mcp", *flags], stdin=subprocess.PIPE,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                env=dict(os.environ, X3DRC_SERVE=SERVE))
        lines = [{"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {
                     "protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "t", "version": "0"}}},
                 {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "x3d_status", "arguments": {}}}]
        out, _ = proc.communicate("".join(json.dumps(line) + "\n" for line in lines), timeout=60)
        first, second = [json.loads(line) for line in out.splitlines()]
        return first["result"]["instructions"], second["result"]

    def test_a_usage_error_exits_1(self):
        for flags in ((), ("--bogus",), ("--serve",)):
            out = subprocess.run([sys.executable, "-m", "x3drc.mcp", *flags], stdin=subprocess.DEVNULL,
                                 capture_output=True, text=True, timeout=30)
            self.assertEqual((out.returncode, out.stdout), (1, ""), out.stderr)
            self.assertIn("x3drc-mcp: error: ", out.stderr)

    def test_the_reason_reaches_the_agent(self):
        with tempfile.TemporaryDirectory() as folder:
            broken = Path(folder) / "broken.x3d"
            broken.write_text("<X3D><Scene><Group></Scene></X3D>")
            for flags, reason in ((("--serve", str(Path(folder) / "none.x3d")), "none.x3d"),
                                  (("--serve", str(broken)), "broken.x3d"),
                                  (("--serve", str(ROOM), "--policy", str(Path(folder) / "none.json")), "none.json"),
                                  (("--serve", str(ROOM), "--server-binary", "/nowhere/x3drc-serve"), "--server-binary"),
                                  (("--serve", str(ROOM), "--token", "t"), "--token goes with --connect"),
                                  (("--connect", "ws://127.0.0.1:9/x3drc"), "cannot connect to ws://127.0.0.1:9")):
                with self.subTest(flags=flags):
                    instructions, result = self.talk(*flags)
                    self.assertIn(reason, instructions)
                    self.assertIn("Tell the user", instructions)
                    self.assertTrue(result["isError"])
                    self.assertIn(reason, result["content"][0]["text"])

    def test_a_refused_token_names_the_flag(self):
        server = test_acceptance.Server()
        self.addCleanup(server.stop)
        self.assertIn("pass one with --token", self.talk("--connect", server.url)[0])


class Reconnect(unittest.TestCase):
    def test_a_dropped_connection_to_the_same_world_opens_again(self):
        server = test_acceptance.Server()
        self.addCleanup(server.stop)
        adapter = Adapter(connect=lambda: server.connect("ed-token"))
        self.addCleanup(adapter.close)
        adapter.instructions()
        handle = text(call(adapter, "x3d_query", {"name": "Lamp"}))["nodes"][0]["h"]
        adapter.client.close()
        result = call(adapter, "x3d_read", {"fields": [f"${handle}#intensity"]})
        self.assertEqual(text(result)["error"]["kind"], "reconnected")
        self.assertIn("open again", result["content"][-1]["text"])
        # The old handle now names nothing, and not another node.
        fields = text(call(adapter, "x3d_read", {"fields": [f"${handle}#intensity", "Lamp#intensity"]}))["fields"]
        self.assertEqual(fields[0]["error"]["data"]["kind"], "stale_handle")
        self.assertIn("value", fields[1])


if __name__ == "__main__":
    unittest.main()

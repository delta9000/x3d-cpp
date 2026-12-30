"""Run with the paths to the built shared library and the C reference executable."""
import ctypes as C
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict
import base64
import gc
import json
import math
from pathlib import Path
import pickle
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch
import weakref

PYTHON = Path(__file__).resolve().parents[1]
ROOT = PYTHON.parents[2]
sys.path.insert(0, str(PYTHON))
sys.path.insert(0, str(ROOT))
from tests.spec_models.multiview import stereo_cases, wall_cases
from x3d_c import (Image, Library, OriginFrame, PENDING, ResourceKind, SceneEdit, Status, TileLimits, TileView,
                   ValidationError, View, ViewEye, X3D_C_API_VERSION, X3DError)
from x3d_c import _layout, abi

FIXTURES = PYTHON.parent / "tests/fixtures"
DEMOS = ROOT / "examples/cpu_raster/assets/demos"
INLINE = """<X3D profile="Full" version="4.0"><Scene>
  <Inline url='"missing.x3d" "child.x3d"'/></Scene></X3D>"""


class BindingTests(unittest.TestCase):
    def test_an_unloadable_library_names_the_environment_variable(self):
        with self.assertRaisesRegex(OSError, "X3D_C_LIBRARY"):
            Library("/nonexistent/libx3d_c.so")

    def test_every_header_function_is_declared(self):
        native = LIB.native
        self.assertEqual(len(_layout.FUNCTIONS), len(json.loads(
            (PYTHON.parent / "abi/x3d_c_layout.json").read_text())["functions"]))
        for name, (result, args) in _layout.FUNCTIONS.items():
            function = getattr(native, name)
            self.assertEqual(function.restype, result, name)
            self.assertEqual(function.argtypes, args, name)

    def test_mesh_and_material_copies(self):
        xml = """<X3D><Scene><Shape><Appearance>
          <Material diffuseColor="0.25 0.5 1" transparency="0.5"/></Appearance>
          <Box size="2 4 6"/></Shape></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            item, = scene.snapshot().added
            mesh = scene.item_mesh(item)
            material = scene.item_material(item)
            count = C.c_size_t()
            LIB.native.x3d_session_item_count(scene.handle, C.byref(count))
        self.assertEqual(count.value, 1)
        self.assertEqual((mesh.vertex_count, len(mesh.indices), mesh.topology), (36, 36, 1))
        self.assertEqual(len(mesh.positions), 3 * 36)
        self.assertEqual(max(mesh.positions[0::3]), 1)
        self.assertEqual(max(mesh.positions[1::3]), 2)
        self.assertEqual(max(mesh.positions[2::3]), 3)
        self.assertEqual(len(mesh.normals), 3 * 36)
        self.assertEqual(len(mesh.texcoords), 2 * 36)
        self.assertIsNone(mesh.colors)
        self.assertTrue(mesh.solid and mesh.ccw)
        self.assertEqual(material.diffuse, (0.25, 0.5, 1))
        self.assertEqual(material.transparency, 0.5)
        self.assertEqual(material.model, 1)

    def test_image_fields(self):
        xml = """<X3D><Scene><Shape><Appearance>
          <PixelTexture DEF="P" image="2 1 3 0xFF0000 0x00FF00"/></Appearance>
          <Box/></Shape></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            self.assertEqual(scene.get_field("P", "image"),
                             Image(2, 1, 3, bytes([255, 0, 0, 0, 255, 0])))
            scene.set_field("P", "image", Image(1, 2, 1, b"\x10\x20"))
            scene.tick(0)
            self.assertEqual(scene.get_field("P", "image"), (1, 2, 1, b"\x10\x20"))
            with self.assertRaisesRegex(ValueError, "pixel bytes"):
                scene.set_field("P", "image", Image(2, 2, 1, b"\x10"))
            with self.assertRaises(X3DError):
                scene.set_field("P", "image", Image(1, 1, 5, b"\x00" * 5))

    def test_stereo_levels(self):
        for xml, eyes, expected, canonical in stereo_cases():
            with self.subTest(eyes=eyes), LIB.load_string(xml) as scene:
                # Off-axis perspective, translated along the camera's Z axis.
                matrices = [(1,0,0,0, 0,1,0,0, .25,0,-1.25,-1, -.25*z,0,1.25*z-2.25,z)
                            for z in eyes]
                scene.set_views([View(matrix) for matrix in matrices])
                scene.tick(0)
                for i in (1, 0, 1):
                    item, = scene.snapshot(view=i).added
                    self.assertEqual(scene.item_transform(item)[12], expected[i])
                    hit = scene.pick((expected[i], 0, 10), (0, 0, -1), view=i)
                    self.assertEqual(hit.item_id, item)
                    self.assertEqual(scene.get_field("L", "level_changed"), canonical)
                scene.set_views([])
                with self.assertRaises(X3DError):
                    scene.delta(view=0)
                item, = scene.delta().added
                self.assertEqual(scene.item_transform(item)[12], canonical)

    def test_an_unregistered_view_names_the_missing_call(self):
        xml = """<X3D><Scene><Viewpoint position="0 0 10"/>
          <VisibilitySensor DEF="V" center="8 0 0" size="1 1 1"/></Scene></X3D>"""
        wall = (2,0,0,0, 0,2,0,0, 1,0,-1,-1, -10,0,8,10)
        with LIB.load_string(xml) as scene:
            scene.tick(0)
            self.assertFalse(scene.get_field("V", "isActive"))
            for draw in (scene.snapshot, scene.delta):
                with self.assertRaisesRegex(X3DError, "x3d_session_set_views"):
                    draw(view=1)
            scene.set_views([View(wall)] * 2)
            scene.tick(1)
            scene.snapshot(view=1)
            self.assertTrue(scene.get_field("V", "isActive"))

    def test_screen_group_view_pixels(self):
        clip = (2,0,0,0, 0,2,0,0, .5,0,0,-1, -4,0,1,8)
        xml = "<X3D><Scene><ScreenGroup><Shape><Box/></Shape></ScreenGroup></Scene></X3D>"
        with LIB.load_string(xml) as scene:
            scene.set_views([View(clip, pixels=(size, size), zero_to_one=True)
                             for size in (400, 800)])
            scene.tick(0)
            for i, scale in enumerate((.02, .01)):
                item, = scene.snapshot(view=i).added
                self.assertAlmostEqual(scene.item_transform(item)[0], scale)
                # The off-axis projection puts the origin at NDC (-0.5, 0).
                self.assertEqual(scene.pick_pixel(i, 100 << i, 200 << i).item_id, item)
                self.assertIsNone(scene.pick_pixel(i, 0, 0))
                hit = scene.pick((.015, 0, 8), (0, 0, -1), view=i)
                self.assertEqual(hit is not None, i == 0)
            for size in ((0, 1), (2**32, 1)):
                with self.assertRaises((X3DError, OverflowError)):
                    scene.set_views([View(clip, pixels=size)])
            with self.assertRaises(ValueError):
                scene.set_views([View(clip[:15])])
            with self.assertRaises(X3DError):
                scene.set_views([View(clip)] * 17)

    def test_cave_wall_billboards(self):
        identity = (1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1)
        for xml, eyes, boxes in wall_cases():
            with self.subTest(eyes=eyes), LIB.load_string(xml) as scene:
                scene.set_views([View(identity, ViewEye(eye)) for eye in eyes])
                scene.tick(0)
                for i, box in enumerate(boxes):
                    item, = scene.delta(view=i).added
                    for observed, expected in zip(scene.item_transform(item)[12:15], box):
                        self.assertAlmostEqual(observed, expected, delta=1e-5)
                    hit = scene.pick(eyes[i], tuple(b-e for b, e in zip(box, eyes[i])), view=i)
                    self.assertEqual(hit.item_id, item)

    def test_a_pick_names_its_nodes(self):
        xml = """<X3D><Scene><Group/><Transform DEF="T"><StaticGroup DEF="S"/>
          <Shape DEF="Ball"><Sphere DEF="G"/></Shape></Transform>
          <StaticGroup><Transform translation="9 0 0"><Shape><Box/></Shape></Transform></StaticGroup>
          </Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            scene.tick(0)
            hit = scene.pick((0, 0, 10), (0, 0, -1))
            self.assertEqual((hit.shape, hit.geometry), (scene.node("Ball"), scene.node("G")))
            self.assertEqual([(step.node, step.def_name, step.field, step.index)
                              for step in hit.path],
                             [(scene.node("T"), "T", "", 1), (hit.shape, "Ball", "children", 1)])
            self.assertEqual(scene.find_path(hit.shape.path), hit.shape)
            merged = scene.pick((9, 0, 10), (0, 0, -1))
            self.assertIsNone(merged.shape)
            self.assertIsNone(merged.geometry)
            self.assertIsNone(merged.path[-1].node)

    def test_item_order(self):
        shapes = "<Shape><Box/></Shape>" * 3
        with LIB.load_string(f"<X3D><Scene>{shapes}</Scene></X3D>") as scene:
            scene.tick(0)
            self.assertEqual(scene.item_order(), ())
            added = scene.snapshot().added
            self.assertEqual(len(added), 3)
            self.assertEqual(scene.item_order(), tuple(added))

    def test_layout_drift(self):
        subprocess.run([sys.executable, PYTHON / "generate.py", "--check"], check=True)

    def test_version_mismatch_before_binding_symbols(self):
        class WrongLibrary:
            x3d_abi_version = C.CFUNCTYPE(C.c_uint32)(lambda: X3D_C_API_VERSION + 1)

        with patch("x3d_c._native.C.CDLL", return_value=WrongLibrary()):
            with self.assertRaisesRegex(ImportError, f"expected {X3D_C_API_VERSION}"):
                Library("incompatible")

    def test_errors_from_a_library_before_minor_29(self):
        # A 7.28 library has no x3d_last_error_line. That must not hide
        # errors from operations which the library already supports.
        class OlderLibrary:
            def x3d_last_error(self):
                return b"old library"

            def x3d_get_build_info(self, *args):
                return abi.X3D_ERR_ARGUMENT

            def x3d_doc_load_memory(self, *args):
                return abi.X3D_ERR_PARSE

            def x3d_doc_free(self, *args):
                pass

        with patch("x3d_c.open_library", return_value=OlderLibrary()):
            library = Library()
        with self.assertRaisesRegex(X3DError, "old library") as info:
            _ = library.build_info
        self.assertEqual(info.exception.status, Status.ARGUMENT)
        self.assertIsNone(info.exception.line)
        with self.assertRaisesRegex(X3DError, "old library") as parse:
            library.read_string("<X3D")
        self.assertEqual(parse.exception.status, Status.PARSE)
        self.assertIsNone(parse.exception.line)

    def test_snapshot_and_100_deltas_match_c_for_three_scenes(self):
        scenes = [(DEMOS / "anim_position.x3d", []), (DEMOS / "anim_color.x3d", []),
                  (ROOT / "tests/scenes/Grouping/transform-and-switch.x3d", ["Choice"])]
        for path, choice in scenes:
            with self.subTest(scene=path.name):
                lines = subprocess.check_output([DUMP, path, *choice], text=True).splitlines()
                self.assertEqual(len(lines), 101)
                with LIB.load_file(path) as scene:
                    changes = [scene.snapshot()]
                    for frame in range(100):
                        if choice and frame in (20, 60):
                            scene.set_field("Choice", "whichChoice", -1 if frame == 20 else 1)
                        scene.tick(frame / 60)
                        changes.append(scene.delta())
                for frame, (change, line) in enumerate(zip(changes, lines)):
                    python = json.dumps(asdict(change), sort_keys=True)
                    c = json.dumps(json.loads(line), sort_keys=True)
                    self.assertEqual(python, c, f"{path.name}, extraction {frame}")
                print(f"{path.name}: 1 snapshot + 100 deltas, no diff")

    def test_field_shapes_and_lifetimes(self):
        samples = {"Bool": True, "Int32": -2**31, "String": "a\0é", "Time": 1.25,
                   "Float": 0.5, "Double": 1.125}
        for kind, width in (("Vec2f", 2), ("Vec2d", 2), ("Vec3f", 3), ("Vec3d", 3),
                            ("Vec4f", 4), ("Vec4d", 4), ("Color", 3), ("ColorRGBA", 4),
                            ("Rotation", 4), ("Quaternion", 4), ("Matrix3f", 9),
                            ("Matrix3d", 9), ("Matrix4f", 16), ("Matrix4d", 16)):
            samples[kind] = tuple(i / 32 for i in range(width))
        fields = {f"{prefix}{name}": sample if prefix == "SF" else (sample, sample)
                  for name, sample in samples.items() for prefix in ("SF", "MF")}
        xml = "".join(f"<field name='v{name}' type='{name}' accessType='inputOutput'/>"
                      for name in fields)
        with LIB.load_string(f"<X3D profile='Full' version='4.1'><Scene><Script DEF='S'>"
                             f"{xml}</Script></Scene></X3D>") as scene:
            for name, value in fields.items():
                scene.set_field("S", f"v{name}", value)
            gc.collect()
            scene.tick(0)
            for name, value in fields.items():
                self.assertEqual(scene.get_field("S", f"v{name}"), value, name)
            scene.set_field("S", "vMFString", ())
            scene.set_field("S", "vMFVec3f", ())
            scene.tick(1)
            self.assertEqual(scene.get_field("S", "vMFString"), ())
            self.assertEqual(scene.get_field("S", "vMFVec3f"), ())
            with self.assertRaises(ValueError):
                scene.set_field("S", "vSFVec3f", (1, 2))
            with self.assertRaises(OverflowError):
                scene.set_field("S", "vSFInt32", 2**31)

    def test_enum_and_write_delivery(self):
        xml = b"""<X3D profile='Full' version='4.0'><Scene><Shape><Appearance DEF='App'/>
               <Text><FontStyle DEF='Font' justify='"END" "MIDDLE"'/></Text></Shape></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            self.assertEqual(scene.get_field("Font", "justify"), ("END", "MIDDLE"))
            scene.set_field("App", "alphaMode", "BLEND")
            self.assertEqual(scene.get_field("App", "alphaMode"), "AUTO")
            scene.tick(0)
            self.assertEqual(scene.get_field("App", "alphaMode"), "BLEND")

    def test_resolver_kept_until_close_and_pending_retry(self):
        requests = []
        resources = {}
        base = "memory://host/scenes"

        def resolve(url, kind):
            requests.append((url, kind))
            return resources.get(url, PENDING) if url.endswith("/child.x3d") else None

        with LIB.load_string(INLINE, base_dir=base, resolver=resolve) as scene:
            del resolve
            gc.collect()
            scene.tick(0)
            self.assertEqual(scene.snapshot().added, ())
            url = base + "/child.x3d"
            self.assertIn((base + "/missing.x3d", ResourceKind.INLINE), requests)
            self.assertIn((url, ResourceKind.INLINE), requests)
            resources[url] = (FIXTURES / "child.x3d").read_bytes()
            requests.clear()
            scene.tick(1)
            self.assertEqual(len(scene.delta().added), 1)
            self.assertIn((url, ResourceKind.INLINE), requests)

    def test_resolver_exception_during_load_and_tick(self):
        def fail(url, kind):
            raise LookupError(url)
        with self.assertRaisesRegex(LookupError, r"missing\.x3d"):
            LIB.load_string(INLINE, resolver=fail)
        ready = False

        def resolve(url, kind):
            return fail(url, kind) if ready else PENDING
        with LIB.load_string(INLINE, resolver=resolve) as scene:
            ready = True
            with self.assertRaises(LookupError):
                scene.tick(1)

    def test_errors_and_close(self):
        with self.assertRaises(X3DError) as missing:
            LIB.load_file(FIXTURES / "missing.x3d")
        self.assertEqual(missing.exception.status, 15)
        with self.assertRaises(X3DError) as malformed:
            LIB.load_string("nonsense")
        self.assertEqual(malformed.exception.status, 2)
        self.assertIsNone(missing.exception.line)
        with self.assertRaises(X3DError) as broken:
            LIB.load_string("<X3D><Scene>\n<Shape></Scene></X3D>")
        self.assertEqual(broken.exception.line, 2)
        with LIB.read_string("<X3D version='4.1' profile='Full'><Scene>\n\n<Spher/></Scene></X3D>") as document:
            self.assertEqual([one.line for one in document.validate()], [3])
        with LIB.load_file(FIXTURES / "parent.x3d") as scene:
            self.assertEqual(scene.get_field("Imported", "translation"), (0, 0, 0))
            with self.assertRaises(X3DError) as unknown:
                scene.get_field("Unknown", "translation")
            self.assertEqual(unknown.exception.status, 4)
            self.assertIn("DEF", str(unknown.exception))
            with self.assertRaises(ValueError):
                scene.get_field("Imported\0junk", "translation")
            # Any thread may drive or release the session, one at a time.
            with ThreadPoolExecutor(1) as pool:
                pool.submit(scene.tick, 0).result()
                self.assertEqual(pool.submit(scene.get_field, "Imported", "translation").result(),
                                 (0, 0, 0))
                pool.submit(scene.close).result()
        scene.close()
        with self.assertRaisesRegex(RuntimeError, "closed"):
            scene.tick(1)


    def test_errors_say_what_was_wrong(self):
        xml = "<X3D><Scene><Transform DEF='T'><Group/></Transform><WorldInfo DEF='W'/></Scene></X3D>"
        with LIB.load_string(xml) as scene:
            for kind, text, call in (
                    (X3DError, "NOT_FOUND: no node has the DEF name 'Door'", lambda: scene.node("Door")),
                    (X3DError, "NOT_FOUND: Transform has no field 'size'", lambda: scene.get_field("T", "size")),
                    (TypeError, "a Node or a DEF name, not NoneType", lambda: scene.get_field(None, "size")),
                    (TypeError, "expected str, not int", lambda: scene.get_field("T", 1)),
                    (ValueError, r"translation \(SFVEC3F\): expected 3", lambda: scene.set_field("T", "translation", (1, 2))),
                    (TypeError, r"translation \(SFVEC3F\): expected a seq", lambda: scene.set_field("T", "translation", 1)),
                    (TypeError, r"info \(MFSTRING\): expected str, not int", lambda: scene.set_field("W", "info", [1])),
                    (TypeError, r"children \(MFNODE\): .*insert", lambda: scene.set_field("T", "children", ())),
                    (TypeError, "expected a callable", lambda: scene.listen("T", "translation", 1)),
                    (ValueError, "3 components, not 2", lambda: scene.pick((0, 0), (0, 0, 1))),
                    (TypeError, "did you mean 'max_nodes'", lambda: LIB.read_string(xml, load={"max_node": 1})),
                    (TypeError, "x3d_load_options.max_nodes: 'str'", lambda: LIB.read_string(xml, load={"max_nodes": "1"}))):
                with self.subTest(text), self.assertRaisesRegex(kind, text):
                    call()
        with LIB.read_string(xml) as doc, self.assertRaisesRegex(ValueError, "unknown encoding 'vrml'"):
            doc.write("vrml")
        error = pickle.loads(pickle.dumps(X3DError(4, "gone")))
        self.assertEqual((error.status, error.message, str(error)), (Status.NOT_FOUND, "gone", "NOT_FOUND: gone"))
        self.assertEqual(str(X3DError(999, "new")), "999: new")

    def test_errors_name_the_field(self):
        xml = "<X3D><Scene><TimeSensor DEF='T'/><Transform DEF='M'><Shape><Box DEF='B'/></Shape></Transform></Scene></X3D>"
        with LIB.load_string(xml) as scene:
            for call, kind, text in (
                    (lambda: scene.set_field("T", "isActive", True), X3DError, "TimeSensor.isActive is outputOnly"),
                    (lambda: scene.post_event("B", "solid", True), X3DError, "Box.solid is initializeOnly"),
                    (lambda: scene.listen("M", "addChildren", print), X3DError, "Transform.addChildren is inputOnly"),
                    (lambda: scene.get_field("M", "addChildren"), X3DError, "'addChildren' has no value"),
                    (lambda: scene.get_field("M", "children"), X3DError, "'children' holds nodes"),
                    (lambda: scene.children("M"), TypeError, "name the parent's field"),
                    (lambda: scene.remove("M", None, 0), TypeError, "name the parent's field"),
                    (lambda: scene.edit([("remove", "M")]), TypeError, "expected a SceneEdit, not tuple"),
                    (lambda: scene.tick("1"), TypeError, "x3d_session_tick: argument 2"),
                    (lambda: LIB.load_string(xml, session=["scripts"]), TypeError, "expected a mapping")):
                with self.subTest(text), self.assertRaises(kind) as raised:
                    call()
                self.assertIn(text, str(raised.exception))
        for data in (LIB.import_gltf, LIB.import_splats):
            with self.assertRaises(X3DError) as raised:
                data(b"xx")
            self.assertRegex(raised.exception.message, r"^\w.*\w$")

    def test_deformed_mesh(self):
        with LIB.load_file(ROOT / "examples/poc_renderer/tests/five_influences.x3d") as scene:
            scene.tick(0)
            item, = scene.snapshot().added
            rest, posed = scene.item_mesh(item), scene.item_mesh(item, deformed=True)
            self.assertEqual(rest.indices, posed.indices)
            self.assertNotEqual(rest.positions, posed.positions)

    def test_records_pickle(self):
        with LIB.load_string("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>") as scene:
            item, = scene.snapshot().added
            for record in (scene.item_material(item), scene.item_mesh(item), scene.camera()):
                self.assertEqual(pickle.loads(pickle.dumps(record)), record)

    def test_unclosed_handles_at_exit(self):
        # Hosts may leave handles for interpreter shutdown (module globals, a
        # cycle, another thread's session) or drop them on the C side.
        leaks = {
            "global": "s = LIB.load_string(SCENE, resolver=lambda u, k: PENDING); s.tick(0)",
            "cycle": "s = LIB.load_string(SCENE); s.tick(0); s.me = s",
            "thread": "import threading\nkeep = []\n"
                      "t = threading.Thread(target=lambda: keep.append(LIB.load_string(SCENE)))\n"
                      "t.start(); t.join()",
            "native": "import ctypes\ns = LIB.load_string(SCENE); s.tick(0); s._ptr = ctypes.c_void_p()",
            "tileset": "t = LIB.load_tileset(TILES, 'city/root.json', resolver=lambda *_: None)",
        }
        prelude = (f"import sys; sys.path.insert(0, {str(PYTHON)!r})\n"
                   "from x3d_c import Library, PENDING\n"
                   f"LIB = Library({LIB_PATH!r})\n"
                   f"SCENE = {INLINE!r}\n"
                   f"TILES = {(FIXTURES / 'explicit.json').read_text()!r}\n")
        for name, body in leaks.items():
            with self.subTest(name):
                run = subprocess.run([sys.executable, "-c", prelude + body],
                                     capture_output=True, text=True, timeout=60)
                self.assertEqual(run.returncode, 0, run.stderr)


class LifetimeTests(unittest.TestCase):
    """What a host may do by accident must raise, not crash."""

    def test_a_call_that_meets_a_resolver_on_another_thread_is_busy(self):
        entered, leave, hold = threading.Event(), threading.Event(), False

        def resolve(url, kind):
            if hold:
                entered.set()
                leave.wait(30)
                raise LookupError(url)
            return PENDING

        with LIB.load_string(INLINE, resolver=resolve) as scene, ThreadPoolExecutor(1) as pool:
            hold = True
            ticking = pool.submit(scene.tick, 1)
            self.assertTrue(entered.wait(30))
            try:
                with self.assertRaises(X3DError) as busy:
                    scene.tick(2)
                with self.assertRaises(X3DError):
                    scene.close()
            finally:
                leave.set()
            self.assertEqual(busy.exception.status, abi.X3D_ERR_BUSY)
            # The resolver's error belongs to the call that ran it.
            with self.assertRaises(LookupError):
                ticking.result()
            hold = False
            scene.tick(3)

    def test_closing_during_another_threads_calls(self):
        code = (f"import sys, threading, time; sys.path.insert(0, {str(PYTHON)!r})\n"
                "from x3d_c import Library, X3DError\n"
                f"lib = Library({LIB_PATH!r})\n"
                "xml = '<X3D><Scene>' + '<Transform><Shape><Box/></Shape></Transform>' * 300 + '</Scene></X3D>'\n"
                "def tick(scene):\n"
                "    while True:\n"
                "        try: scene.tick(0)\n"
                "        except X3DError: pass\n"
                "        except RuntimeError: return\n"
                "        time.sleep(0.0002)\n"  # Or close() may never find it idle.
                "def close(scene):\n"
                "    while True:\n"
                "        try: return scene.close()\n"
                "        except X3DError: pass\n"
                "for _ in range(300):\n"
                "    scene = lib.load_string(xml)\n"
                "    threads = [threading.Thread(target=f, args=(scene,)) for f in (tick, tick, close, close)]\n"
                "    for t in threads: t.start()\n"
                "    for t in threads: t.join()\n")
        run = subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, timeout=120)
        self.assertEqual(run.returncode, 0, run.stderr)

    def test_text_that_is_not_utf8_round_trips(self):
        with LIB.load_string(b'<X3D><Scene><WorldInfo DEF="W" title="caf\xe9"/></Scene></X3D>') as scene:
            title = scene.get_field("W", "title")
            scene.set_field("W", "title", title + "!")
            scene.tick(0)
            self.assertEqual(scene.get_field("W", "title"), title + "!")

    def test_nodes_belong_to_their_open_session(self):
        xml = "<X3D><Scene><Transform DEF='T'/></Scene></X3D>"
        with LIB.load_string(xml) as a, LIB.load_string(xml) as b:
            node = a.node("T")
            self.assertEqual(node, a.find_path("/roots/0"))
            self.assertNotEqual(node, b.node("T"))
            with self.assertRaisesRegex(ValueError, "another session"):
                b.get_field(node, "translation")
        with self.assertRaisesRegex(RuntimeError, "closed"):
            node.type
        with self.assertRaisesRegex(RuntimeError, "closed"):
            node.handle


class FeatureTests(unittest.TestCase):
    MOVER = """<X3D profile="Full" version="4.0"><head><meta name="title" content="Movers"/></head>
      <Scene><Transform DEF="A"/><Transform DEF="B"><Shape><Box/></Shape></Transform>
      <TimeTrigger DEF="Trigger"/></Scene></X3D>"""

    def test_build_info_and_constants(self):
        info = LIB.build_info
        self.assertEqual(info.abi_major, abi.X3D_C_API_VERSION)
        header = (PYTHON.parent / "include/x3d/x3d_c.h").read_text()
        for name in ("X3D_ERR_CANCELLED = 17", "X3D_SKIN_KEEP 0xFFFFFFFF", "X3D_NAV_KEY_RIGHT = 4"):
            self.assertIn(name, header)
            name, value = name.replace(" =", "").split()
            self.assertEqual(getattr(abi, name), int(value, 0))
        # Every struct has a ctypes class and every callback a type.
        record = json.loads((PYTHON.parent / "abi/x3d_c_layout.json").read_text())
        for name in record["structs"]:
            self.assertTrue(issubclass(getattr(abi, name), C.Structure), name)
        self.assertTrue(issubclass(abi.x3d_texture_decoder, C._CFuncPtr))

    def test_load_and_session_options(self):
        with self.assertRaises(X3DError) as limit:
            LIB.load_string(self.MOVER, load={"max_nodes": 2})
        self.assertEqual(limit.exception.status, abi.X3D_ERR_LIMIT)
        for options in ({"max_node": 2}, {"resource_handler": None}, {"struct_size": 1}):
            with self.assertRaises(TypeError):
                LIB.load_string(self.MOVER, load=options)
        with self.assertRaises(OverflowError):
            LIB.load_string(self.MOVER, load={"max_nodes": -1})
        with self.assertRaises(OverflowError):
            LIB.load_string(self.MOVER, session={"physics_max_bodies": 2**32})
        sphere = "<X3D><Scene><Shape><Sphere/></Shape></Scene></X3D>"
        counts = []
        for session in (None, {"sphere_rings": 4, "sphere_segments": 4}):
            with LIB.load_string(sphere, session=session) as scene:
                item, = scene.snapshot().added
                counts.append(len(scene.item_mesh(item).indices))
        self.assertLess(counts[1], counts[0])

    def test_cancel_and_failed_open(self):
        cancel = LIB.create_cancel()
        with LIB.load_string(self.MOVER, session={"cancel": cancel}) as scene:
            cancel.request()
            with self.assertRaises(X3DError) as cancelled:
                scene.tick(0)
            self.assertEqual(cancelled.exception.status, abi.X3D_ERR_CANCELLED)
            cancel.reset()
            scene.tick(0)
            del cancel
            gc.collect()
            scene.tick(1)
        with LIB.read_string(self.MOVER) as doc:
            # A refused option leaves the document usable.
            with self.assertRaises(X3DError):
                doc.open(session={"interaction": 1 << 20})
            with doc.open() as scene:
                scene.tick(0)
            with self.assertRaisesRegex(RuntimeError, "closed"):
                doc.write()

    def test_documents(self):
        with LIB.read_string(self.MOVER) as doc:
            self.assertEqual([(m.name, m.content) for m in doc.meta], [("title", "Movers")])
            self.assertEqual(doc.validate(), ())
            for encoding in ("xml", "classic", "json"):
                with LIB.load_string(doc.write(encoding)) as scene:
                    self.assertEqual(scene.node("B").type, "Transform")
        with LIB.read_string("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
                             "<Material transparency='7'/></Appearance></Shape></Scene></X3D>") as doc:
            self.assertIn("transparency", doc.validate()[0].message)
        fixture = ROOT / "runtime/import/tiles/tests/fixtures/TriangleFeatures.gltf"
        with LIB.import_file(fixture, no_textures=True) as doc, doc.open() as scene:
            self.assertEqual(len(scene.snapshot().added), 1)
            self.assertEqual(scene.write_glb()[:4], b"glTF")
        with LIB.import_gltf(fixture.read_bytes(), name="triangle") as doc, doc.open() as scene:
            self.assertEqual(len(scene.snapshot().added), 1)

    def test_import_reports_dropped_values(self):
        data = struct.pack("<9f", 0, 0, 0, 1, 0, 0, 0, 1, 0)
        data += struct.pack("<9f", *(0, 0, 1) * 3) + struct.pack("<12f", *(2, 0, 0, 1) * 3)
        uri = "data:application/octet-stream;base64," + base64.b64encode(data).decode()
        kinds = [(0, 36, "VEC3"), (36, 36, "VEC3"), (72, 48, "VEC4")]
        model = {
            "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
            "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TANGENT": 2}}]}],
            "buffers": [{"byteLength": len(data), "uri": uri}],
            "bufferViews": [{"buffer": 0, "byteOffset": at, "byteLength": n} for at, n, _ in kinds],
            "accessors": [{"bufferView": i, "componentType": 5126, "count": 3, "type": kind}
                          for i, (_, _, kind) in enumerate(kinds)],
        }
        model["accessors"][0].update(min=[0, 0, 0], max=[1, 1, 0])
        with LIB.import_gltf(json.dumps(model).encode(), name="tangents") as doc:
            self.assertTrue(any("tangent" in w.message for w in doc.warnings), doc.warnings)
            self.assertEqual({w.category for w in doc.warnings}, {abi.X3D_DIAGNOSTIC_CATEGORY_IMPORT})

    def test_validate_before_starting_a_session(self):
        xml = """<X3D version="4.0" profile="Full"><Scene>
          <TimeSensor DEF="Clock"/>
          <ROUTE fromNode="Clock" fromField="time" toNode="Absent" toField="set_fraction"/>
          </Scene></X3D>"""
        with LIB.read_string(xml) as doc:
            with self.assertRaisesRegex(ValidationError, "Absent") as rejected:
                doc.open(validate=True)
            self.assertEqual(rejected.exception.diagnostics, doc.validate())
            with doc.open() as scene:
                self.assertEqual(scene.node("Clock").type, "TimeSensor")
        with self.assertRaises(ValidationError):
            LIB.load_string(xml, validate=True)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "long.x3d"
            path.write_text(xml, encoding="utf-8")
            with self.assertRaises(ValidationError):
                LIB.load_file(path, validate=True)
        with LIB.load_string(self.MOVER, validate=True) as scene:
            self.assertEqual(scene.node("A").type, "Transform")

    def test_validation_warnings_allow_startup(self):
        xml = """<X3D version="4.0" profile="Full"><head>
          <meta name="title" content="test"/><meta name="title" content="test"/>
          </head><Scene><Transform DEF="A"/></Scene></X3D>"""
        with LIB.read_string(xml) as doc:
            self.assertTrue(any(d.severity == abi.X3D_DIAGNOSTIC_SEVERITY_WARNING for d in doc.validate()))
            with doc.open(validate=True) as scene:
                self.assertEqual(scene.node("A").type, "Transform")

    def test_a_profile_size_limit_is_a_warning(self):
        keys = " ".join(str(i / 1000) for i in range(1001))
        xml = f"""<X3D version="4.0" profile="Full"><Scene>
          <PositionInterpolator DEF="P" key="{keys}" keyValue="{'0 0 0 ' * 1001}"/>
          </Scene></X3D>"""
        with LIB.read_string(xml) as doc:
            found = doc.validate()
            self.assertTrue(any("1,000" in d.message for d in found), found)
            self.assertEqual({(d.category, d.severity) for d in found},
                             {(abi.X3D_DIAGNOSTIC_CATEGORY_PROFILE, abi.X3D_DIAGNOSTIC_SEVERITY_WARNING)})
            with doc.open(validate=True) as scene:
                self.assertEqual(scene.node("P").type, "PositionInterpolator")

    def test_hints_name_valid_content_without_effect(self):
        xml = """<X3D version="4.0" profile="Full"><Scene>
          <Shape><Sphere/></Shape><TimeSensor DEF="Clock" loop="true"/></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            scene.tick(0)
            (hint,) = scene.hints()
            self.assertEqual((hint.category, hint.severity, hint.line),
                             (abi.X3D_DIAGNOSTIC_CATEGORY_HINT, abi.X3D_DIAGNOSTIC_SEVERITY_HINT, 2))
            self.assertIn("Clock", hint.message)

    def test_listener_drops_callbacks_on_close(self):
        class Sink:
            def __call__(self, value):
                pass

        sink = Sink()
        ref = weakref.ref(sink)
        with LIB.load_string(self.MOVER) as scene:
            listener = scene.listen("A", "translation", sink)
            del sink
            self.assertIsNotNone(ref())
        gc.collect()
        self.assertIsNone(ref())
        listener.remove()
        listener.remove()

    def test_failed_close_keeps_listeners(self):
        with LIB.load_string(self.MOVER) as scene:
            heard = []

            def receive(value):
                with self.assertRaises(X3DError) as busy:
                    scene.close()
                self.assertEqual(busy.exception.status, Status.BUSY)
                heard.append(value)

            listener = scene.listen("A", "translation", receive)
            for i in (1, 2):
                scene.set_field("A", "translation", (i, 0, 0))
                scene.tick(i)
            self.assertEqual(heard, [(1, 0, 0), (2, 0, 0)])
            listener.remove()

    def test_listen_with_route_source_names(self):
        xml = """<X3D><Scene><Transform DEF="T"/>
          <PositionInterpolator DEF="P" key="0 1" keyValue="0 0 0 4 0 0"/>
          <ROUTE fromNode="P" fromField="value_changed" toNode="T" toField="set_translation"/>
          </Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            moved, interpolated = [], []
            scene.listen("T", "translation_changed", moved.append)
            scene.listen("P", "value_changed", interpolated.append)
            scene.post_event("P", "set_fraction", 0.5)
            scene.tick(0)
            self.assertEqual(moved, [(2, 0, 0)])
            self.assertEqual(interpolated, moved)
            for node, name in [("P", "value_changed_changed"), ("T", "set_translation")]:
                with self.assertRaises(X3DError) as problem:
                    scene.listen(node, name, print)
                self.assertEqual(problem.exception.status, Status.NOT_FOUND)

    def test_listeners_and_events(self):
        heard = []
        with LIB.load_string(self.MOVER) as scene:
            listener = scene.listen("A", "translation", heard.append)
            scene.add_route("A", "translation_changed", "B", "set_translation")
            scene.set_field(scene.node("A"), "translation", (1, 2, 3))
            scene.tick(0)
            self.assertEqual(heard, [(1, 2, 3)])
            self.assertEqual(scene.get_field("B", "translation"), (1, 2, 3))
            listener.remove()
            listener.remove()
            scene.remove_route("A", "translation_changed", "B", "set_translation")
            scene.set_field("A", "translation", (4, 5, 6))
            scene.tick(1)
            self.assertEqual(len(heard), 1)
            self.assertEqual(scene.get_field("B", "translation"), (1, 2, 3))

            times = []
            scene.listen("Trigger", "triggerTime", times.append)
            scene.post_event("Trigger", "set_boolean", True)
            scene.tick(2)
            self.assertEqual(times, [2])

            # A callback may end its own listener. Its exception comes out of the tick.
            def once(value):
                own.remove()
                raise LookupError(value)
            own = scene.listen("A", "scale", once)
            scene.set_field("A", "scale", (2, 2, 2))
            with self.assertRaisesRegex(LookupError, "2"):
                scene.tick(3)
            scene.set_field("A", "scale", (3, 3, 3))
            scene.tick(4)
            with self.assertRaises(X3DError):
                scene.listen("A", "no_such_field", print)

    def test_scene_edits(self):
        with LIB.load_string(self.MOVER) as scene:
            self.assertEqual([n.type for n in scene.children()], ["Transform", "Transform", "TimeTrigger"])
            self.assertIn(("translation", _layout.FieldType.SFVEC3F, abi.X3D_ACCESS_INPUT_OUTPUT),
                          [(f.name, f.type, f.access) for f in scene.node("A").fields])
            made, = scene.create_nodes("<Shape><Sphere radius='2'/></Shape>")
            scene.insert(made, "A", "children")
            scene.tick(0)
            self.assertEqual(scene.children("A", "children"), (made,))
            self.assertEqual(made.path, "/roots/0/children/0")
            self.assertEqual(len(scene.snapshot().added), 2)
            scene.remove("A", "children", 0)
            scene.tick(1)
            self.assertEqual(len(scene.delta().removed), 1)
            with self.assertRaises(X3DError) as gone:
                made.type
            self.assertEqual(gone.exception.status, abi.X3D_ERR_DETACHED)
            self.assertEqual(scene.create_diagnostics(), ())
            scene.create_nodes("<Group><Nope/></Group>")
            problem, = scene.create_diagnostics()
            self.assertIn("Nope", problem.message)

    def test_edits_that_go_together(self):
        with LIB.load_string("""<X3D profile="Full" version="4.0"><Scene>
              <Group DEF="A"><Transform DEF="T"/></Group><Group DEF="B"/>
              <TimeSensor DEF="C"/></Scene></X3D>""") as scene:
            scene.tick(0)
            moved, = scene.children("A", "children")
            box, = scene.create_nodes("<Shape><Box/></Shape>")
            scene.edit([SceneEdit("insert", box, into=moved), SceneEdit("move", moved, into="B"),
                        SceneEdit("add_route", "C", "isActive", to=moved, to_field="visible")])
            self.assertEqual((scene.children("A", "children"), scene.children("B", "children")), ((), (moved,)))
            self.assertEqual(scene.children(moved, "children"), (box,))
            with self.assertRaises(X3DError) as refused:
                scene.edit([SceneEdit("move", moved, before="A"), SceneEdit("insert", "B", into=box)])
            self.assertEqual(refused.exception.edit, 1)
            self.assertEqual(scene.children("B", "children"), (moved,))
            scene.edit([SceneEdit("insert", box, into="A")])
            with self.assertRaises(X3DError) as twice:
                scene.edit([SceneEdit("remove", box)])
            self.assertEqual(twice.exception.edit, 0)
            scene.edit([SceneEdit("remove", box, leave=("A", None, None)),
                        SceneEdit("remove_route", "C", "isActive", to=moved, to_field="visible")])
            self.assertEqual((scene.children("A", "children"), scene.children(moved, "children")), ((), (box,)))
            with self.assertRaises(ValueError):
                scene.edit([SceneEdit("swap", box)])
            scene.edit([])
            scene.tick(1)

    def test_the_running_scene_as_text(self):
        with LIB.load_string("""<X3D profile="Full" version="4.0"><Scene><Group DEF="A"/>
              <TimeSensor DEF="C"/></Scene></X3D>""") as scene:
            made, = scene.create_nodes("<Transform DEF='T'/>")
            scene.insert(made, "A")
            scene.add_route("C", "isActive", made, "visible")
            scene.set_field(made, "translation", (1, 2, 3))
            scene.tick(0)
            omitted = []
            text = scene.write(omitted=omitted)
            self.assertEqual(omitted, [])
            for part in (b'translation="1 2 3"', b'toNode="T"'):
                self.assertIn(part, text)
            with LIB.load_string(text.decode()) as again:
                self.assertEqual(again.write(), text)
            self.assertNotIn(b"TimeSensor", scene.write("A"))
            self.assertTrue(scene.write(encoding="classic").startswith(b"#X3D"))
            with self.assertRaises(X3DError):
                scene.write(max_bytes=10)
            with self.assertRaises(ValueError):
                scene.write(encoding="vrml")

    def test_what_a_renderer_reads(self):
        xml = """<X3D profile="Full" version="4.0"><Scene>
          <Viewpoint DEF="V" description="front" position="0 0 9"/><Viewpoint description="far"/>
          <Background skyColor="1 0 0, 0 0 1" skyAngle="1.5" frontUrl='"sky.png"'/>
          <PointLight location="1 2 3" radius="50"/>
          <Shape><Appearance><PixelTexture image="1 2 3 0xFF0000 0x00FF00"/><Material/>
            <Material containerField="backMaterial" diffuseColor="0 1 0"/></Appearance>
            <Box/></Shape></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            scene.tick(0)
            item, = scene.snapshot().added
            texture, = scene.item_textures(item)
            self.assertEqual((texture.width, texture.height, texture.components), (1, 2, 3))
            self.assertEqual(texture.rgba, bytes([255, 0, 0, 255, 0, 255, 0, 255]))
            self.assertEqual(texture.stages, ())
            self.assertEqual(scene.item_back_material(item).diffuse, (0, 1, 0))
            self.assertIsInstance(scene.item_textures(item, back=True), tuple)
            light = scene.lights()[scene.item_lights(item)[0]]
            self.assertEqual((light.location, light.radius), ((1, 2, 3), 50))
            camera = scene.camera()
            self.assertEqual(camera.view[14], -9)
            self.assertEqual(scene.camera(layer=0), camera)
            environment = scene.environment()
            self.assertEqual(environment.sky_color, ((1, 0, 0), (0, 0, 1)))
            self.assertEqual(environment.sky_angle, (1.5,))
            self.assertTrue(environment.faces[0].urls[0].endswith("sky.png"))
            self.assertEqual(environment.faces[1:], (None,) * 5)
            self.assertEqual(scene.environment(layer=0), environment)
            info = scene.item_info(item)
            self.assertEqual((info.kind, info.layer, info.clip_planes), (abi.X3D_ITEM_KIND_MESH, 0, ()))
            self.assertEqual((info.bounds.min, info.bounds.max), ((-1, -1, -1), (1, 1, 1)))
            self.assertEqual(scene.bounds().max, (1, 1, 1))
            self.assertEqual([v.description for v in scene.viewpoints()], ["front", "far"])
            self.assertEqual(scene.viewpoints()[0].node, scene.node("V"))
            self.assertEqual(scene.viewpoints()[0].def_name, "V")
            self.assertEqual(len(scene.viewpoints()[0].pose), 16)
            scene.bind_viewpoint(1)
            scene.tick(1)
            self.assertEqual(scene.navigation().bound_viewpoint, 1)

    def test_transform_sensor_reads_writes_before_its_pass(self):
        if not LIB.build_info.features & abi.X3D_FEATURE_SCRIPT_ENGINE:
            self.skipTest("needs a Script engine")
        # A host input can reach an eager handler before the sensor pass.
        # Outputs from eventsProcessed are always delivered after that pass.
        xml = """<X3D profile="Full" version="4.0"><Scene>
          <Transform DEF="Mover"><Transform DEF="Tag"/></Transform>
          <TransformSensor DEF="Sensor" size="10 10 10">
            <Transform USE="Tag" containerField="targetObject"/>
          </TransformSensor>
          <Script DEF="Driver" mustEvaluate="%s">
            <field name="moveTo" accessType="inputOnly" type="SFFloat"/>
            <field name="pose" accessType="outputOnly" type="SFVec3f"/>
            <![CDATA[ecmascript: %s]]></Script>
          <ROUTE fromNode="Driver" fromField="pose" toNode="Mover" toField="set_translation"/>
          </Scene></X3D>"""
        direct = "function moveTo(x) { pose = new SFVec3f(x, 0, 0); }"
        late = """var next;
                  function moveTo(x) { next = x; }
                  function eventsProcessed() { pose = new SFVec3f(next, 0, 0); }"""
        options = {"scripts": True, "interaction": abi.X3D_INTERACTION_SENSORS}
        for eager, handler, expected in [("false", direct, 0), ("true", direct, 1),
                                         ("false", late, 0), ("true", late, 0)]:
            with self.subTest(eager=eager, handler=handler), LIB.load_string(
                    xml % (eager, handler), session=options) as scene:
                scene.tick(0)
                scene.post_event("Driver", "moveTo", 1.0)
                scene.tick(0.05)
                self.assertEqual(scene.get_field("Mover", "translation")[0], 1)
                self.assertEqual(scene.get_field("Sensor", "position_changed")[0], expected)
                scene.tick(0.10)
                self.assertEqual(scene.get_field("Sensor", "position_changed")[0], 1)
                self.assertFalse(scene.script_log())

    def test_pointer_keys_scripts_and_audio(self):
        xml = """<X3D profile="Full" version="4.0"><Scene><Group><TouchSensor DEF="Touch"/>
          <Shape><Box/></Shape></Group><KeySensor DEF="Keys"/>
          <Script DEF="S" directOutput="true">
            <field name="keyPress" type="SFString" accessType="inputOnly"/><![CDATA[ecmascript:
            function keyPress(v) { Browser.print('key ' + v); }]]></Script>
          <ROUTE fromNode="Keys" fromField="keyPress" toNode="S" toField="keyPress"/>
          </Scene></X3D>"""
        scripts = bool(LIB.build_info.features & abi.X3D_FEATURE_SCRIPT_ENGINE)
        with LIB.load_string(xml, session={"interaction": abi.X3D_INTERACTION_ALL, "scripts": scripts,
                                           "enable_audio": True}) as scene:
            scene.tick(0)
            scene.set_pointer((0, 0, 9), (0, 0, -1))
            scene.tick(1)
            self.assertTrue(scene.get_field("Touch", "isOver"))
            target = scene.pointer_target()
            self.assertTrue(target.hit and target.sensor)
            self.assertEqual(target.point, (0, 0, 1))
            scene.key("é", True)
            scene.tick(2)
            if scripts:
                self.assertIn("key é", scene.script_log())
            self.assertEqual(scene.rejected_routes(), ())
            self.assertEqual(list(scene.render_audio(4)), [0] * 8)
            with self.assertRaises(ValueError):
                scene.render_audio(0)

    def test_window_pointer_and_walk_key(self):
        xml = """<X3D profile="Interactive" version="4.0"><Scene>
          <NavigationInfo type='"WALK"'/><Viewpoint position="0 0 10"/>
          <Group><TouchSensor DEF="Touch" description="left"/>
            <Transform translation="-3 0 0"><Shape><Box/></Shape></Transform></Group>
          <Group><TouchSensor description="right"/>
            <Transform translation="3 0 0"><Shape><Box/></Shape></Transform></Group>
        </Scene></X3D>"""
        with LIB.load_string(xml, session={"interaction": abi.X3D_INTERACTION_ALL}) as scene:
            scene.set_surface(400, 200)
            scene.tick(0)
            clicks = []
            scene.listen("Touch", "touchTime", clicks.append)
            for time, x, button, name in ((1, 128, False, "left"), (2, 272, False, "right"),
                                          (3, 128, False, "left"), (4, 128, True, "left"),
                                          (5, 128, False, "left")):
                scene.set_window_pointer(x, 100, button=button)
                scene.tick(time)
                self.assertEqual(scene.pointer_target().description, name)
            self.assertEqual(clicks, [5.0])
            scene.set_window_pointer(200, 100)
            scene.tick(6)
            self.assertFalse(scene.pointer_target().hit)
            scene.set_window_pointer(128, 100)
            scene.set_pointer((3, 0, 10), (0, 0, -1))
            self.assertEqual(scene.pointer_target().description, "right")

            time = 7
            for name, sign in (("forward", 1), ("back", -1)):
                before = scene.camera().view[14]
                scene.nav_key(name, True)
                scene.tick(time)
                scene.tick(time + 0.5)
                scene.nav_key(name, False)
                scene.tick(time + 1)
                rest = scene.camera().view[14]
                self.assertGreater(sign * (rest - before), 0.1, name)
                scene.tick(time + 1.5)
                self.assertEqual(scene.camera().view[14], rest)
                time += 2
            with self.assertRaisesRegex(ValueError, "'forward', 'back', 'left', 'right'"):
                scene.nav_key("up", True)

    def test_the_nodes_of_a_placement(self):
        xml = """<X3D profile="Immersive" version="4.0"><Scene>
          <Transform DEF="Chair"><Shape DEF="Seat"><Box/></Shape></Transform></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            item, = scene.snapshot().added
            path = scene.item_path(item)
            self.assertEqual([step.def_name for step in path], ["Chair", "Seat"])
            self.assertEqual(path[0].node.type, "Transform")
            scene.remove("Chair", "children", 0)
            with self.assertRaises(X3DError) as caught:
                scene.item_path(item)
            self.assertEqual(caught.exception.status, Status.DETACHED)

    def test_inline_diagnostics(self):
        files = {"memory://w/bad.x3d": b"<X3D><Scene><Group></Scene></X3D>"}
        xml = """<X3D profile="Immersive" version="4.0"><Scene>
          <Inline DEF="Bad" url='"bad.x3d"'/><Inline DEF="Gone" url='"gone.x3d"'/></Scene></X3D>"""
        with LIB.load_string(xml, base_dir="memory://w", resolver=lambda url, kind: files.get(url)) as scene:
            bad, gone = scene.inline_diagnostics()
            self.assertEqual((bad.node_def, bad.reason), ("Bad", abi.X3D_RESOURCE_REASON_MALFORMED))
            self.assertIn("malformed", bad.detail)
            self.assertEqual((gone.node_def, gone.reason), ("Gone", abi.X3D_RESOURCE_REASON_UNRESOLVED))
            self.assertEqual(scene.inline_diagnostics(), ())

    def test_texture_coordinate_sets(self):
        xml = """<X3D profile="Immersive" version="4.0"><Scene><Shape>
          <IndexedFaceSet coordIndex="0 1 2 -1"><Coordinate point="0 0 0 1 0 0 0 1 0"/>
          <MultiTextureCoordinate><TextureCoordinate point="0 0 1 0 0 1"/>
          <TextureCoordinate point="0 0 0.5 0 0 0.5"/></MultiTextureCoordinate></IndexedFaceSet></Shape></Scene></X3D>"""
        with LIB.load_string(xml) as scene:
            item, = scene.snapshot().added
            mesh = scene.item_mesh(item)
            self.assertEqual(mesh.texcoord_set_count, 2)
            first, second = mesh.texcoord_sets
            self.assertEqual(first, mesh.texcoords)
            self.assertEqual([v / 2 for v in first], list(second))

    def test_native_callbacks_as_options(self):
        asked = []

        def decode(user, url, base_url, out):
            asked.append(url)
            pixels = (C.c_uint8 * 4)(1, 2, 3, 4)
            decode.keep = pixels
            out[0].rgba = pixels
            out[0].width = out[0].height = 1
            return abi.X3D_RESOURCE_STATUS_READY

        xml = """<X3D><Scene><Shape><Appearance><ImageTexture url='"a.png"'/></Appearance>
          <Box/></Shape></Scene></X3D>"""
        with LIB.load_string(xml, session={"texture_decoder": decode}) as scene:
            item, = scene.snapshot().added
            self.assertEqual(scene.item_textures(item)[0].rgba, bytes([1, 2, 3, 4]))
        self.assertTrue(asked[0].endswith(b"a.png"))

        def broken(*_):
            raise LookupError("decoder")
        with self.assertRaisesRegex(LookupError, "decoder"):
            with LIB.load_string(xml, session={"texture_decoder": broken}) as scene:
                scene.tick(0)
                scene.snapshot()


class TilesTests(unittest.TestCase):
    explicit = (FIXTURES / "explicit.json").read_bytes()
    cloud = (FIXTURES / "trees.pnts").read_bytes()
    far = TileView((0, 0, 103), math.pi / 2, 1000)
    near = TileView((0, 0, 101), math.pi / 2, 1000)

    def settle(self, tiles, views, error=16):
        for _ in range(48):
            selected = tiles.tick(views, error)
            self.assertEqual(selected.errors, ())
            if not selected.pending:
                return selected
            selected.close()
        self.fail("tileset did not settle")

    def test_tile_reverse_depth(self):
        # Eye at z=103, near=1, far=9. Signed clip Z admits the distant root.
        clip = (1,0,0,0, 0,1,0,0, .5,0,.125,-1, -51.5,0,-11.75,103)
        with LIB.load_tileset(self.explicit, "city/root.json", resolver=lambda *_: self.cloud) as tiles:
            with self.settle(tiles, [TileView(self.far.eye, 1, 1000, clip)], 20) as signed:
                self.assertEqual([c.uri for c in signed.contents], ["city/coarse"])
            view = TileView(self.far.eye, 1, 1000, clip, zero_to_one=True)
            with self.settle(tiles, [view], 20) as reversed_z:
                self.assertEqual(reversed_z.contents, ())

    def test_explicit_replace_and_picked_point(self):
        # Same sphere, threshold and eye distances as the C++ REPLACE case.
        waiting = True

        def asset(url, kind):
            self.assertEqual(kind, ResourceKind.INLINE)
            return PENDING if waiting and url == "city/b" else self.cloud

        with LIB.load_tileset(self.explicit, "city/root.json", resolver=asset) as tiles:
            coarse = self.settle(tiles, [self.far], 20)
            with self.settle(tiles, [TileView((0, 0, 102), math.pi / 2, 1000)], 20) as equal:
                self.assertEqual([c.uri for c in equal.contents], ["city/coarse"])
            for _ in range(3):
                with tiles.tick([self.near], 20) as pending:
                    self.assertTrue(pending.pending)
                    self.assertEqual([c.uri for c in pending.contents], ["city/coarse"])
            waiting = False
            with self.settle(tiles, [self.far, self.near], 20) as fine:
                self.assertEqual([(c.uri, c.group) for c in fine.contents],
                                 [("city/a", None), ("city/b", None)])
            with self.settle(tiles, [self.far, TileView((0, 0, 101), math.pi / 2, 500)], 20) as far:
                self.assertEqual([c.uri for c in far.contents], ["city/coarse"])
            with tiles.tick([]) as empty:
                self.assertFalse(empty.pending)
                self.assertEqual(empty.contents, ())
        with coarse:
            content, = coarse.contents
            self.assertEqual((content.tileset_uri, content.uri, content.group),
                             ("city/root.json", "city/coarse", 0))
            matrix, = content.placements
            self.assertEqual(matrix[12:], (5, 6, 7, 1))
            scene = content.open_scene()
        with self.assertRaisesRegex(RuntimeError, "closed"):
            content.open_scene()
        with scene:
            item, = scene.snapshot().added
            metadata, = scene.item_metadata(item)
            self.assertEqual(metadata.name, "3DTiles")
            batch = metadata["batch"]
            feature_ids = batch["featureIds"].value
            self.assertEqual(feature_ids, (1, 0))
            table = batch["propertyTable"]
            row = table.feature_properties(feature_ids[0])
            self.assertEqual(row["name"].value, ("oak",))
            self.assertEqual(row["height"].value, (7.5,))
            self.assertEqual(table.feature_properties(0)["name"].value, ("ash",))
            with self.assertRaises(X3DError) as missing:
                table.feature_properties(2)
            self.assertEqual(missing.exception.status, 4)
            with self.assertRaises(OverflowError):
                table.feature_properties(-1)
        with self.assertRaisesRegex(RuntimeError, "closed"):
            row.children

    def test_implicit_subtree_and_model_pending(self):
        resources = {"s/0.0.0": (FIXTURES / "coarse.json").read_bytes(), "s/1.0.1": PENDING}
        gltf = (ROOT / "runtime/import/tiles/tests/fixtures/TriangleFeatures.gltf").read_bytes()
        models = []

        def asset(url, kind):
            self.assertEqual(kind, ResourceKind.INLINE)
            return gltf if url in ("m/0.0.0", "m/1.0.1") else resources[url]

        def model(url, kind):
            self.assertEqual(kind, ResourceKind.INLINE)
            models.append(url)
            if models.count(url) == 1:
                return PENDING
            return (FIXTURES / "triangle.x3d").read_bytes()

        with LIB.load_tileset((FIXTURES / "implicit.json").read_text(), "set", resolver=asset,
                              inline_resolver=model, limits=TileLimits(requests_per_tick=1)) as tiles:
            del model, asset
            gc.collect()
            with self.settle(tiles, [TileView((0, 0, 100000), 1, 10)]) as far:
                self.assertEqual([c.uri for c in far.contents], ["m/0.0.0"])
            with tiles.tick([TileView()], 0) as pending:
                self.assertTrue(pending.pending)
                self.assertEqual([c.uri for c in pending.contents], ["m/0.0.0"])
            resources["s/1.0.1"] = (FIXTURES / "fine.json").read_bytes()
            with self.settle(tiles, [TileView()], 0) as near:
                child, = near.contents
                self.assertEqual(child.uri, "m/1.0.1")
                self.assertEqual(models, ["m/0.0.0", "m/0.0.0", "m/1.0.1", "m/1.0.1"])
                matrix, = child.placements
                self.assertEqual((matrix[6], matrix[9]), (1, -1))
                with child.open_scene() as scene:
                    item, = scene.snapshot().added
                    features, = scene.item_metadata(item)
                    self.assertEqual(features.name, "meshFeatures")
                    for label, expected in (("sparseIds", 30), ("vertexIds", 20)):
                        feature = features[label]
                        feature_id = feature["featureIds"].value[1]
                        table = feature["propertyTable"]
                        self.assertEqual(table.reference, "Sample")
                        self.assertEqual(table.feature_properties(feature_id)["reading"].value,
                                         (expected,))
                    scene.set_field("Target", "translation", (1, 2, 3))
                    scene.tick(0)
                    self.assertEqual(scene.get_field("Target", "translation"), (1, 2, 3))
                with child.open_scene() as other:
                    self.assertEqual(other.get_field("Target", "translation"), (0, 0, 0))

    def test_instanced_model_and_tile_metadata(self):
        # The two positions and scales from the C++ i3dm placement test.
        table = b'{"INSTANCES_LENGTH":2,"POSITION":{"byteOffset":0},"SCALE":{"byteOffset":24}}'
        table += b" " * (-len(table) % 8)
        data = struct.pack("<8f", 1, 2, 3, 4, 5, 6, 2, 3)
        payload = table + data + b"tree.glb"
        tile = struct.pack("<4s7I", b"i3dm", 1, 32 + len(payload), len(table), len(data),
                           0, 0, 0) + payload
        root = json.loads(self.explicit)
        root["root"]["metadata"] = {"class": "Site", "properties": {"name": "park"}}
        root["root"]["content"]["uri"] = "sub/trees.i3dm"

        def model(url, kind):
            self.assertEqual(url, "city/sub/tree.glb")
            return (FIXTURES / "triangle.x3d").read_bytes()

        with LIB.load_tileset(json.dumps(root), "city/root.json", resolver=lambda *_: tile,
                              inline_resolver=model) as tiles:
            with self.settle(tiles, [self.far], 20) as selected:
                content, = selected.contents
                first, second = content.placements
                self.assertEqual((first[12:15], first[6]), ((1, 2, 3), 2))
                self.assertEqual((second[12:15], second[6]), ((4, 5, 6), 3))
                with content.open_scene() as scene:
                    item, = scene.snapshot().added
                    group, shape = scene.item_metadata(item)
                    self.assertEqual(group["tile"]["name"].value, ("park",))
                    self.assertEqual(shape.name, "meshFeatures")

    def test_origin_clip_and_limits(self):
        basis = (0, 1, 0, 1, 0, 0, 0, 0, -1)
        origin = OriginFrame((6378137, 0, 0), basis)
        identity = (1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)
        with LIB.load_tileset(self.explicit, "city/root.json", origin=origin,
                              resolver=lambda *_: self.cloud) as tiles:
            with tiles.tick([TileView(world_to_clip=identity)]) as clipped:
                self.assertFalse(clipped.pending)
                self.assertEqual(clipped.contents, ())
            with self.settle(tiles, [self.far]) as selected:
                matrix, = selected.contents[0].placements
                self.assertEqual(matrix[12:], (6, 5 - 6378137, -7, 1))
            with self.assertRaises(X3DError) as invalid:
                tiles.tick([TileView(vertical_fov=math.nan)])
            self.assertEqual(invalid.exception.status, 1)
            with self.assertRaises(ValueError):
                tiles.tick([TileView(world_to_clip=identity[:15])])
            with ThreadPoolExecutor(1) as pool:
                pool.submit(tiles.close).result()
        with self.assertRaisesRegex(RuntimeError, "closed"):
            tiles.tick([])
        with self.assertRaises(X3DError) as limit:
            LIB.load_tileset(self.explicit, "set", resolver=lambda *_: None,
                             limits=TileLimits(json_bytes=1))
        self.assertEqual(limit.exception.status, 3)
        with LIB.load_tileset(self.explicit, "city/root.json", resolver=lambda *_: None) as tiles:
            with tiles.tick([self.far], 20) as failed:
                self.assertFalse(failed.pending)
                self.assertIn("city/coarse", failed.errors[0])

    def test_resolver_exception_and_reentry(self):
        def fail(url, kind):
            with self.assertRaisesRegex(RuntimeError, "resolver"):
                tiles.close()
            raise LookupError(url)

        with LIB.load_tileset(self.explicit, "city/root.json", resolver=fail) as tiles:
            with self.assertRaisesRegex(LookupError, "city/coarse"):
                tiles.tick([self.far], 20)


if __name__ == "__main__":
    LIB_PATH = sys.argv.pop(1)
    LIB = Library(LIB_PATH)
    DUMP = sys.argv.pop(1)
    unittest.main(verbosity=2)

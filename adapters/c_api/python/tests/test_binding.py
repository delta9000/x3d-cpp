"""Run with the paths to the built shared library and the C reference executable."""
import ctypes as C
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict
import gc
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

PYTHON = Path(__file__).resolve().parents[1]
ROOT = PYTHON.parents[2]
sys.path.insert(0, str(PYTHON))
from x3d_c import Library, PENDING, ResourceKind, X3D_C_API_VERSION, X3DError

FIXTURES = PYTHON.parent / "tests/fixtures"
DEMOS = ROOT / "examples/cpu_raster/assets/demos"
INLINE = """<X3D profile="Full" version="4.0"><Scene>
  <Inline url='"missing.x3d" "child.x3d"'/></Scene></X3D>"""


class BindingTests(unittest.TestCase):
    def test_layout_drift(self):
        subprocess.run([sys.executable, PYTHON / "generate.py", "--check"], check=True)

    def test_version_mismatch_before_binding_symbols(self):
        class WrongLibrary:
            x3d_abi_version = C.CFUNCTYPE(C.c_uint32)(lambda: X3D_C_API_VERSION + 1)

        with patch("x3d_c._native.C.CDLL", return_value=WrongLibrary()):
            with self.assertRaisesRegex(ImportError, f"expected {X3D_C_API_VERSION}"):
                Library("incompatible")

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
        with LIB.load_file(FIXTURES / "parent.x3d") as scene:
            self.assertEqual(scene.get_field("Imported", "translation"), (0, 0, 0))
            with self.assertRaises(X3DError) as unknown:
                scene.get_field("Unknown", "translation")
            self.assertEqual(unknown.exception.status, 4)
            self.assertIn("DEF", str(unknown.exception))
            with self.assertRaises(ValueError):
                scene.get_field("Imported\0junk", "translation")
            with ThreadPoolExecutor(1) as pool, self.assertRaisesRegex(RuntimeError, "thread"):
                pool.submit(scene.close).result()
        scene.close()
        with self.assertRaisesRegex(RuntimeError, "closed"):
            scene.tick(1)


if __name__ == "__main__":
    LIB = Library(sys.argv.pop(1))
    DUMP = sys.argv.pop(1)
    unittest.main(verbosity=2)

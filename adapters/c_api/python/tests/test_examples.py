"""Run the examples and the program of the how-to page with the built shared library."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import unittest

PYTHON = Path(__file__).resolve().parents[1]
ROOT = PYTHON.parents[2]
EXAMPLES = PYTHON / "examples"


def run(script, *args, cwd=None):
    env = {**os.environ, "X3D_C_LIBRARY": LIB_PATH, "PYTHONPATH": str(PYTHON)}
    return subprocess.run([sys.executable, script, *args], env=env, cwd=cwd, text=True,
                          capture_output=True, timeout=60)


class ExampleTests(unittest.TestCase):
    def output(self, *args, **options):
        done = run(*args, **options)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout

    def test_every_example_is_run_here(self):
        self.assertEqual({p.name for p in EXAMPLES.glob("*.py")},
                         {"move_box.py", "draw_feed.py", "interact.py", "convert.py"})

    def test_move_box(self):
        self.assertIn("Translation (2.0, 0.0, 0.0)", self.output(EXAMPLES / "move_box.py"))

    def test_draw_feed(self):
        out = self.output(EXAMPLES / "draw_feed.py")
        self.assertIn("36 vertices at (1.00, 0.00, 0.00)", out)
        self.assertIn("2 mesh uploads in 60 frames", out)

    def test_interact(self):
        out = self.output(EXAMPLES / "interact.py")
        self.assertIn("touched at 3.0 s", out)
        self.assertIn("door rotation: [0.0, 1.0, 0.0, 1.57]", out)

    def test_convert(self):
        scene = ROOT / "examples/cpu_raster/assets/demos/anim_position.x3d"
        model = ROOT / "runtime/import/tiles/tests/fixtures/TriangleFeatures.gltf"
        with tempfile.TemporaryDirectory() as folder:
            for source, name in ((scene, "a.json"), (scene, "a.x3dv"), (scene, "a.glb"), (model, "b.x3d")):
                self.assertIn(f"wrote {name}", self.output(EXAMPLES / "convert.py", source, Path(folder) / name))
            self.assertEqual((Path(folder) / "a.glb").read_bytes()[:4], b"glTF")
            missing = run(EXAMPLES / "convert.py", Path(folder) / "none.x3d", Path(folder) / "c.x3d")
            self.assertEqual(missing.returncode, 1)
            self.assertIn("cannot convert", missing.stderr)

    def test_the_how_to_prints_what_it_shows(self):
        page = (ROOT / "docs/wiki/how-to/use-x3d-cpp-from-python.md").read_text(encoding="utf-8")
        program, shown = ("".join(re.findall(rf"^```{kind}\n(.*?)^```", page, re.S | re.M))
                          for kind in ("python", "text"))
        with tempfile.TemporaryDirectory() as folder:
            script = Path(folder) / "box.py"
            script.write_text(program, encoding="utf-8")
            self.assertEqual(self.output(script, cwd=folder), shown)


if __name__ == "__main__":
    LIB_PATH = str(Path(sys.argv.pop(1)).resolve())
    unittest.main(verbosity=2)

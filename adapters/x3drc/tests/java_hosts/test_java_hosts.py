"""x3d sim and x3drc-serve run Java Scripts end to end under --java.

The scene's Script lists Bump.class (sets Out.translation to 1 0 0) before an
ECMAScript fallback (10 0 0), so the value shows which engine ran it.
Environment: X3D_CLI, X3DRC_SERVE, X3DRC_SCENE_CLASSES (holding Bump.class),
PYTHONPATH with the x3drc client.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

from x3drc import Client

HERE = Path(__file__).resolve().parent
CLI = os.environ["X3D_CLI"]
SERVE = os.environ["X3DRC_SERVE"]
CLASSES = Path(os.environ["X3DRC_SCENE_CLASSES"])
JAVA = [1.0, 0.0, 0.0]
ECMASCRIPT = [10.0, 0.0, 0.0]


class JavaHosts(unittest.TestCase):
    def setUp(self):
        self.dir = Path(tempfile.mkdtemp(prefix="x3d-java-hosts-"))
        shutil.copy(HERE / "world.x3d", self.dir / "world.x3d")
        shutil.copy(CLASSES / "Bump.class", self.dir / "Bump.class")
        # Run from elsewhere: urls resolve against the scene, not the cwd.
        self.cwd = Path(tempfile.mkdtemp(prefix="x3d-java-cwd-"))

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)
        shutil.rmtree(self.cwd, ignore_errors=True)

    def sim(self, scene: Path, *flags: str, env: dict | None = None) -> list[float]:
        out = subprocess.run([CLI, "sim", str(scene), "--ticks", "2", "--watch", "Out.translation", "--json", *flags],
                             cwd=self.cwd, env=env, capture_output=True, text=True, timeout=120)
        self.assertEqual(out.returncode, 0, out.stderr)
        values = [c["value"] for tick in json.loads(out.stdout) for c in tick["changes"]]
        self.assertTrue(values, out.stderr)
        return [float(x) for x in values[-1].split()]

    def serve(self, *flags: str) -> list[float]:
        c = Client.stdio([SERVE, str(self.dir / "world.x3d"), "--policy", str(HERE / "policy.json"), "--stdio",
                          "--rate", "100", *flags])
        try:
            deadline = time.monotonic() + 30
            while True:
                value = c.read(["Out#translation"])["fields"][0].get("value")
                if value != [0.0, 0.0, 0.0] or time.monotonic() > deadline:
                    return value
                time.sleep(0.05)
        finally:
            c.close()

    def test_sim_runs_java_under_the_flag(self):
        self.assertEqual(self.sim(self.dir / "world.x3d", "--java"), JAVA)

    def test_sim_without_the_flag_falls_back(self):
        self.assertEqual(self.sim(self.dir / "world.x3d"), ECMASCRIPT)

    def test_sim_without_a_jvm_falls_back(self):
        env = dict(os.environ, PATH="/nonexistent", JAVA_HOME="/nonexistent")
        self.assertEqual(self.sim(self.dir / "world.x3d", "--java", env=env), ECMASCRIPT)

    def test_sim_java_names_come_from_the_classpath(self):
        scene = self.dir / "named.x3d"
        scene.write_text((HERE / "world.x3d").read_text().replace('"Bump.class"', '"java:Bump"'))
        (self.dir / "Bump.class").unlink()
        self.assertEqual(self.sim(scene, "--java-classpath", str(CLASSES)), JAVA)

    def test_serve_runs_java_under_the_flag(self):
        self.assertEqual(self.serve("--java"), JAVA)

    def test_serve_reads_a_java_scripts_output_field(self):
        c = Client.stdio([SERVE, str(self.dir / "world.x3d"), "--stdio", "--stdio-role", "admin", "--rate", "100",
                          "--java"])
        try:
            deadline = time.monotonic() + 30
            value = None
            while value is None and time.monotonic() < deadline:
                value = c.read(["S#out"])["fields"][0].get("value")
                time.sleep(0.05)
            self.assertEqual(value, JAVA)
        finally:
            c.close()

    def test_serve_without_the_flag_falls_back(self):
        self.assertEqual(self.serve(), ECMASCRIPT)


if __name__ == "__main__":
    unittest.main()

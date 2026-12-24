from __future__ import annotations

import hashlib
import re
from pathlib import Path

from scripts import gen_bench_scenes as gen


def text(chunks) -> str:
    return "".join(chunks)


def test_scenes_are_deterministic() -> None:
    for make in (gen.city, gen.lodfield, gen.b10, gen.tracks, gen.inline_root):
        assert text(make()) == text(make())
    assert text(gen.inline_child(3, 80)) == text(gen.inline_child(3, 80))
    small = lambda: text(gen.cad(n=4, min_tris=200, max_tris=400))  # noqa: E731
    assert hashlib.sha256(small().encode()).digest() == hashlib.sha256(small().encode()).digest()


def test_scene_shapes() -> None:
    assert text(gen.city()).count("<Shape>") == 10_000
    lod = text(gen.lodfield())
    assert lod.count("<LOD ") == 3_600
    anim = text(gen.b10())
    assert anim.count("<TimeSensor ") == 2_500
    assert anim.count("<ROUTE ") == 4 * 2_500
    assert "cycleInterval='2'" in anim and "cycleInterval='26.99'" in anim
    tracks = text(gen.tracks())
    for node in ("ScalarInterpolator", "ColorInterpolator", "SplinePositionInterpolator", "EaseInEaseOut"):
        assert tracks.count(f"<{node} ") == 500
    assert tracks.count("toField='scale'") == 500
    assert tracks.count("<ROUTE ") == 2 * 2_500 + 500 + 2 * 250
    root = text(gen.inline_root())
    assert root.count("<Inline ") == 80
    assert len(set(re.findall(r"child_\d+\.x3d", root))) == 20
    for i in range(20):
        shapes = text(gen.inline_child(i, 80)).count("<Shape>")
        assert 50 <= shapes <= 200


def test_gpu_scenes() -> None:
    assert text(gen.shadows()).count("<Shape>") == 901
    points = re.search(r"point='([^']*)'", text(gen.lines(3, 50)))
    assert points and len(points[1].split()) == 3 * 3 * 50
    arrays = dict(re.findall(r"(\w+)='([^']*)'", text(gen.splats(20))))
    for name, width in (("positions", 3), ("orientations", 4), ("scales", 3), ("opacities", 1),
                        ("sphericalHarmonicsDegree0Coef0", 3)):
        assert len(arrays[name].split()) == 20 * width


def test_cad_meshes() -> None:
    cad = text(gen.cad(n=6, min_tris=200, max_tris=400))
    assert cad.count("<Shape>") == 6
    assert cad.count("USE='M") == 2  # every third placement reuses the previous mesh
    assert cad.count("creaseAngle='0.5'") == 4
    assert cad.count("colorIndex=") == 2  # half of the distinct meshes, by placement parity
    assert cad.count("<Group>") == 6 * 6
    for tris in map(int, re.findall(r"<!-- (\d+) triangles -->", cad)):
        assert 150 <= tris <= 450


def test_main_writes_inline80(tmp_path: Path) -> None:
    assert gen.main([str(tmp_path), "inline80"]) == 0
    assert (tmp_path / "inline80.x3d").is_file()
    assert len(list((tmp_path / "inline80").glob("child_*.x3d"))) == 20

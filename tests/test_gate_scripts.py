"""Tests for stdlib gate scripts with parsing logic: the P6 PPM readers of the
screenshot gates and the visual-conformance sweep's resume and fetch paths."""

import importlib.util
import json
import pathlib
import sys

import pytest

REPO = pathlib.Path(__file__).resolve().parents[1]


def _load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


bg = _load("check_screenshot_bg", REPO / "scripts" / "check_screenshot_bg.py")
nonblank = _load("check_scene_nonblank", REPO / "tools" / "tests" / "check_scene_nonblank.py")
sweep = _load("visual_conformance_sweep", REPO / "scripts" / "visual_conformance_sweep.py")

READERS = [bg.read_ppm_p6, nonblank.read_ppm_p6]


def _ppm(tmp_path, data):
    p = tmp_path / "f.ppm"
    p.write_bytes(data)
    return p


@pytest.mark.parametrize("read", READERS)
def test_ppm_reads_a_valid_image(tmp_path, read):
    px = bytes([10, 20, 30, 40, 50, 60])
    w, h, got = read(_ppm(tmp_path, b"P6\n# comment\n2 1\n255\n" + px))
    assert (w, h, got) == (2, 1, px)


@pytest.mark.parametrize("read", READERS)
@pytest.mark.parametrize("data", [b"P6", b"P6 4", b"P6 4 4", b"P6 #c", b"P6 4 4 #",
                                  b"P6 -2 -2 255 " + bytes(12), b"P6 0 4 255 ",
                                  b"P6 x 4 255 ", b"P6 4 4 255 " + bytes(5), b"P3 1 1 255 "])
def test_ppm_rejects_malformed_headers(tmp_path, read, data):
    with pytest.raises(ValueError):
        read(_ppm(tmp_path, data))


def test_bg_fraction_counts_background_pixels():
    px = bytes([0, 0, 0, 255, 255, 255, 2, 2, 2, 250, 0, 0])
    assert bg.bg_fraction(px, (0, 0, 0), 4) == 0.5


def test_nonblank_fraction_ignores_per_row_background():
    # Row 0: sky colour with one subject pixel; row 1: ground colour only.
    sky, ground, subj = [10, 10, 80], [40, 80, 10], [200, 0, 0]
    px = bytes(sky + subj + sky + ground + ground + ground)
    assert nonblank.nonblank_fraction(3, 2, px, 4) == pytest.approx(1 / 6)


def test_sweep_resume_drops_truncated_lines(tmp_path):
    out = tmp_path / "sweep.jsonl"
    good = {"scene": "a/b.x3d", "bucket": "match"}
    out.write_text(json.dumps(good) + "\n" + '{"scene": "c/d.x3d", "buc')
    assert sweep.load_done(out) == {"a/b.x3d": good}
    # The file is rewritten so the next append starts on its own line.
    assert out.read_text() == json.dumps(good) + "\n"


def test_sweep_fetch_ref_stays_inside_the_corpus(tmp_path, monkeypatch):
    root = tmp_path / "corpus"
    scene = root / "sec" / "s.x3d"
    scene.parent.mkdir(parents=True)
    scene.write_text("<X3D/>")
    fetched = []

    def no_network(url, timeout):
        fetched.append(url)
        raise OSError("offline")

    monkeypatch.setattr(sweep.urllib.request, "urlopen", no_network)
    assert sweep.fetch_ref(scene, root, "../../escape-front.png", 1.0) is None
    assert sweep.fetch_ref(scene, root, "/etc/passwd", 1.0) is None
    assert fetched == []  # refused before any request
    assert sweep.fetch_ref(scene, root, "s-front.png", 1.0) is None  # offline
    assert fetched == [f"{sweep.URL_BASE}/sec/s-front.png"]

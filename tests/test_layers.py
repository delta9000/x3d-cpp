"""runtime/ directories include only their own layer or lower ones.

scripts/layers.json holds the order and the includes still to fix. An entry that
nothing needs any more fails too, so the lists only shrink.
"""

import json
import shutil
import subprocess
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
SCRIPT = REPO_ROOT / "scripts/check_layers.py"


def check(root, config):
    return subprocess.run(
        [sys.executable, str(SCRIPT), "--root", str(root), "--config", str(config)],
        capture_output=True, text=True,
    )


def tree(tmp_path, homes=None):
    """A runtime with one scene header and one extract header."""
    (tmp_path / "cmake/x3d").mkdir(parents=True)
    (tmp_path / "cmake/x3d/header-targets.cmake").write_text(
        "set(X3D_CPP_RUNTIME_PUBLIC_SUBDIRS scene extract)\n")
    for name in ("scene", "extract"):
        (tmp_path / "runtime" / name).mkdir(parents=True)
    (tmp_path / "runtime/scene/Bounds.hpp").write_text("struct Bounds {};\n")
    (tmp_path / "runtime/extract/Feed.hpp").write_text('#include "Bounds.hpp"\n')
    config = tmp_path / "layers.json"
    config.write_text(json.dumps({
        "layers": [{"name": "scene", "dirs": ["scene"]}, {"name": "extract", "dirs": ["extract"]}],
        "homes": homes or {},
        "allow": {},
    }))
    return config


def test_runtime_includes_follow_the_layers():
    result = check(REPO_ROOT, REPO_ROOT / "scripts/layers.json")
    assert result.returncode == 0, result.stdout + result.stderr


def test_an_upward_include_fails(tmp_path):
    config = tree(tmp_path)
    assert check(tmp_path, config).returncode == 0
    (tmp_path / "runtime/scene/Bounds.cpp").write_text('#include "Feed.hpp"\n')
    result = check(tmp_path, config)
    assert result.returncode == 1
    assert "runtime/scene/Bounds.cpp:1: scene includes extract (extract/Feed.hpp)" in result.stderr


def test_an_unneeded_entry_fails(tmp_path):
    result = check(tmp_path, tree(tmp_path, homes={"extract/Feed.hpp": "scene"}))
    assert result.returncode == 1
    assert "homes entry no longer needed: extract/Feed.hpp" in result.stderr


def test_a_directory_without_a_layer_fails(tmp_path):
    config = tree(tmp_path)
    shutil.copytree(tmp_path / "runtime/scene", tmp_path / "runtime/render")
    (tmp_path / "runtime/render/Draw.hpp").write_text('#include "scene/Bounds.hpp"\n')
    result = check(tmp_path, config)
    assert result.returncode != 0
    assert "runtime/render has no layer" in result.stderr

"""The C ABI's public struct layouts match the committed record (ADR-0089)."""
from __future__ import annotations

import importlib.util
import json
import shutil
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("c_abi_layout", ROOT / "scripts/c_abi_layout.py")
layout = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(layout)


def _record() -> dict:
    return json.loads(layout.RECORD.read_text(encoding="utf-8"))


@pytest.mark.skipif(not (shutil.which("cc") or shutil.which("gcc") or shutil.which("clang")),
                    reason="no C compiler")
def test_header_layouts_match_the_record() -> None:
    text = layout.HEADER.read_text(encoding="utf-8")
    current = layout.describe(text)
    if current["pointer"] != 8:
        pytest.skip("the record is for LP64 targets")
    assert layout.problems(_record(), current, layout.abi_major(text)) == []


def test_record_lists_every_public_struct() -> None:
    names = set(layout.structs(layout.HEADER.read_text(encoding="utf-8")))
    assert names == set(_record()["structs"])


def _one(members, size=16, align=8):
    return {"abi": 2, "structs": {"s": {"size": size, "align": align, "members": members}}}


def test_rules_reject_breaking_changes_and_allow_versioned_growth() -> None:
    plain = [["a", 0], ["b", 8]]
    versioned = [["struct_size", 0], ["b", 8]]
    assert layout.problems(_one(plain), _one(plain), 2) == []
    assert layout.problems(_one(plain), _one(plain), 3)                       # major changed
    assert layout.problems(_one(plain), _one([["b", 0], ["a", 8]]), 2)        # reordered
    assert layout.problems(_one(plain), _one(plain + [["c", 16]], 24), 2)     # grew, unversioned
    assert layout.problems(_one(versioned), _one(versioned + [["c", 16]], 24), 2) == []
    assert layout.problems(_one(versioned), _one(versioned, 8), 2)            # shrank
    assert layout.problems(_one(plain), {"abi": 2, "structs": {}}, 2)          # removed


def test_update_requires_major_bump_for_breaking_change(tmp_path, monkeypatch) -> None:
    record = tmp_path / "layout.json"
    old = _one([["a", 0]])
    record.write_text(json.dumps(old))
    current = {"pointer": 8, "structs": _one([["a", 0], ["b", 16]], 24)["structs"]}
    monkeypatch.setattr(layout, "ROOT", tmp_path)
    monkeypatch.setattr(layout, "RECORD", record)
    monkeypatch.setattr(layout, "describe", lambda text: current)
    monkeypatch.setattr(layout.sys, "argv", ["c_abi_layout.py", "--update"])
    monkeypatch.setattr(layout, "abi_major", lambda text: 2)
    assert layout.main() == 1
    assert json.loads(record.read_text()) == old
    monkeypatch.setattr(layout, "abi_major", lambda text: 3)
    assert layout.main() == 0
    assert json.loads(record.read_text()) == {"abi": 3, **current}


def test_additions_need_a_minor_bump() -> None:
    versioned = [["struct_size", 0], ["b", 8]]
    old = {"abi": 2, "minor": 1, "functions": ["x3d_a"], **_one(versioned)}
    same = {"minor": 1, "functions": ["x3d_a"], **_one(versioned)}
    grown = {"minor": 1, "functions": ["x3d_a", "x3d_b"], **_one(versioned + [["c", 16]], 24)}
    assert layout.stale_minor(old, same, 2) == []
    assert len(layout.stale_minor(old, grown, 2)) == 2          # new function, appended member
    assert layout.stale_minor(old, {**grown, "minor": 2}, 2) == []
    assert layout.stale_minor(old, {**same, "minor": 0}, 2)     # minor went back
    assert layout.stale_minor(old, same, 3) == []               # a new major resets the minor
    assert layout.problems(old, {**same, "functions": []}, 2)   # a removed function is breaking


def test_record_matches_the_header_minor_and_functions() -> None:
    text = layout.HEADER.read_text(encoding="utf-8")
    record = _record()
    assert record["minor"] == layout.abi_minor(text)
    assert record["functions"] == layout.functions(text)


def test_python_declarations_are_generated_from_the_header() -> None:
    spec = importlib.util.spec_from_file_location(
        "x3d_c_python_generate", ROOT / "adapters/c_api/python/generate.py")
    generate = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(generate)
    assert generate.OUTPUT.read_text(encoding="utf-8") == generate.generate(), (
        "run adapters/c_api/python/generate.py")

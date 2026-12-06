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
    current = layout.measure(text)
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

"""The C ABI's public struct layouts match the committed record (ADR-0089)."""
from __future__ import annotations

import importlib.util
import json
import shutil
import subprocess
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


def _one(members, size=16, align=8, growth="frozen"):
    return {"abi": 2, "structs": {
        "s": {"growth": growth, "size": size, "align": align, "members": members}}}


def test_rules_reject_breaking_changes_to_a_frozen_struct() -> None:
    plain = [["a", 0], ["b", 8]]
    assert layout.problems(_one(plain), _one(plain), 2) == []
    assert layout.problems(_one(plain), _one(plain), 3)                       # major changed
    assert layout.problems(_one(plain), _one([["b", 0], ["a", 8]]), 2)        # reordered
    assert layout.problems(_one(plain), _one(plain + [["c", 16]], 24), 2)     # grew
    assert layout.problems(_one(plain), _one(plain, growth="callback"), 2)    # new rule
    assert layout.problems(_one(plain), {"abi": 2, "structs": {}}, 2)         # removed


@pytest.mark.parametrize("growth", ["struct_size", "size_argument", "callback"])
def test_growable_structs_append_past_their_recorded_size(growth) -> None:
    old = _one([["a", 0], ["b", 8]], growth=growth)
    assert layout.problems(old, _one([["a", 0], ["b", 8], ["c", 16]], 24, growth=growth), 2) == []
    assert layout.problems(old, _one([["a", 0], ["b", 8]], 8, growth=growth), 2)   # shrank
    # `b` ends at 9; `c` in the old tail padding would read as garbage from an older side.
    assert layout.problems(old, _one([["a", 0], ["b", 8], ["c", 12]], 16, growth=growth), 2)


def _header(body: str) -> str:
    return "typedef struct x3d_ray { float a; } x3d_ray;\n" + body


def test_every_struct_needs_one_growth_rule() -> None:
    filled = "typedef struct x3d_t { uint32_t a; } x3d_t;\n"
    call = "X3D_C_API x3d_status x3d_f(x3d_t *out, size_t out_size);\n"
    versioned = "typedef struct x3d_o { uint32_t struct_size; x3d_ray ray; } x3d_o;\n"
    assert layout.growth(_header(filled + call + versioned)) == {
        "x3d_ray": "frozen", "x3d_t": "size_argument", "x3d_o": "struct_size"}
    with pytest.raises(SystemExit, match="x3d_t: needs exactly one growth rule"):
        layout.growth(_header(filled))
    with pytest.raises(SystemExit, match="x3d_h: holds x3d_t by value"):
        layout.growth(_header(filled + call + "typedef struct x3d_h { uint32_t struct_size; x3d_t t; } x3d_h;\n"))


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
    old = {"abi": 2, "minor": 1, "functions": ["x3d_a"], **_one(versioned, growth="struct_size")}
    same = {"minor": 1, "functions": ["x3d_a"], **_one(versioned, growth="struct_size")}
    grown = {"minor": 1, "functions": ["x3d_a", "x3d_b"], **_one(versioned + [["c", 16]], 24, growth="struct_size")}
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


def test_enumerations_do_not_share_a_prefix() -> None:
    assert layout.shared_prefixes(layout.HEADER.read_text(encoding="utf-8")) == []
    kind = "enum { X3D_ITEM_MESH = 1, X3D_ITEM_VOLUME = 2 };\n"
    role = "enum { X3D_ITEM_ROLE_VISUAL = 1, X3D_ITEM_ROLE_COLLISION_PROXY = 2 };\n"
    assert layout.shared_prefixes(kind + role) == [
        "X3D_ITEM_ROLE_VISUAL has the prefix X3D_ITEM_ of X3D_ITEM_MESH",
        "X3D_ITEM_ROLE_COLLISION_PROXY has the prefix X3D_ITEM_ of X3D_ITEM_MESH"]
    assert layout.shared_prefixes(kind.replace("ITEM_", "ITEM_KIND_") + role) == []
    bare = "enum { X3D_LINES = 1, X3D_POINTS = 2 };\n"
    assert len(layout.shared_prefixes(bare + role)) == 2


COMPILERS = {
    # Errors in C++, warnings in C. Clang gives C constants the type int and misses a comparison.
    "g++": ("role = X3D_ITEM_KIND_MESH;", "set_role(X3D_ITEM_KIND_MESH);"),
    "clang++": ("role = X3D_ITEM_KIND_MESH;", "set_role(X3D_ITEM_KIND_MESH);"),
    "gcc": ("role = X3D_ITEM_KIND_MESH;", "set_role(X3D_ITEM_KIND_MESH);",
            "if (role == X3D_ITEM_KIND_MESH) return;"),
    "clang": ("role = X3D_ITEM_KIND_MESH;", "set_role(X3D_ITEM_KIND_MESH);"),
}


@pytest.mark.parametrize("compiler", COMPILERS)
def test_compilers_refuse_a_constant_of_another_enumeration(compiler, tmp_path) -> None:
    if not shutil.which(compiler):
        pytest.skip(f"no {compiler}")
    cxx = compiler.endswith("++")
    flags = ["-xc++"] if cxx else ["-xc", "-std=c99", "-Wall", "-Wextra", "-Werror"]

    def compiles(statement: str) -> bool:
        source = tmp_path / "mix.c"
        source.write_text("#include <x3d/x3d_c.h>\nvoid set_role(x3d_item_role role);\n"
                          f"void use(x3d_item_role role) {{ {statement} set_role(role); }}\n")
        return subprocess.run([compiler, *flags, f"-I{layout.HEADER.parents[1]}", "-fsyntax-only", source],
                              capture_output=True).returncode == 0

    assert compiles("role = X3D_ITEM_ROLE_VISUAL; if (role == X3D_ITEM_ROLE_VISUAL) return;")
    for mistake in COMPILERS[compiler]:
        assert not compiles(mistake), mistake


def test_python_declarations_are_generated_from_the_header() -> None:
    spec = importlib.util.spec_from_file_location(
        "x3d_c_python_generate", ROOT / "adapters/c_api/python/generate.py")
    generate = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(generate)
    assert generate.OUTPUT.read_text(encoding="utf-8") == generate.generate(), (
        "run adapters/c_api/python/generate.py")

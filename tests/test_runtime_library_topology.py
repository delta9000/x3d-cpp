from __future__ import annotations

import json
from pathlib import Path

from tests.conftest import run_checked


REPO_ROOT = Path(__file__).resolve().parents[1]
AUTHORING_RUNTIME_SOURCES = {
    (REPO_ROOT / "runtime" / "codecs" / name).resolve()
    for name in (
        "FieldValueIO.cpp",
        "ChildOrder.cpp",
        "XmlWriter.cpp",
        "JsonWriter.cpp",
        "VrmlWriter.cpp",
        "CanonicalXmlWriter.cpp",
    )
}
RUNTIME_SOURCES = {
    (REPO_ROOT / "runtime" / "parse" / name).resolve()
    for name in (
        "X3DParse.cpp",
        "NodeBuilder.cpp",
        "ClassicVrmlReader.cpp",
        "JsonReader.cpp",
        "Vrml97Reader.cpp",
        "XmlReaderAdapter.cpp",
    )
}
MESH_RUNTIME_SOURCE = (REPO_ROOT / "runtime" / "geometry" / "MeshBuilder.cpp").resolve()


def ninja_targets(build_dir: Path) -> set[str]:
    output = run_checked("ninja", "-C", str(build_dir), "-t", "targets", "all")
    return {line.split(":", 1)[0] for line in output.splitlines() if ":" in line}


def library_artifacts(build_dir: Path, stem: str) -> set[str]:
    return {
        Path(target).name
        for target in ninja_targets(build_dir)
        if stem in Path(target).name
    }


def test_compiled_runtime_layers_are_shared_by_default(
    configured_ci: Path,
) -> None:
    for stem in (
        "libx3d_cpp_nodes",
        "libx3d_cpp_authoring_runtime",
        "libx3d_cpp_runtime",
    ):
        artifacts = library_artifacts(configured_ci, stem)
        assert f"{stem}.so" in artifacts
        assert f"{stem}.a" not in artifacts


def test_compiled_runtime_layers_follow_static_node_opt_out(
    tmp_path: Path,
) -> None:
    build_dir = tmp_path / "runtime-topology-static"
    run_checked(
        "cmake",
        "--preset",
        "ci",
        "-B",
        str(build_dir),
        "-DX3D_CPP_SHARED_NODES=OFF",
    )

    for stem in (
        "libx3d_cpp_nodes",
        "libx3d_cpp_authoring_runtime",
        "libx3d_cpp_runtime",
    ):
        artifacts = library_artifacts(build_dir, stem)
        assert f"{stem}.a" in artifacts
        assert f"{stem}.so" not in artifacts


def test_shared_runtime_build_installs_nothing(configured_ci: Path) -> None:
    # ADR-0127: no C++ library is installed, and an install of a build with
    # shared runtime libraries stops before copying anything.
    scripts = {
        path: path.read_text(encoding="utf-8")
        for path in configured_ci.rglob("cmake_install.cmake")
        if "_deps" not in path.parts
    }
    root = scripts[configured_ci / "cmake_install.cmake"]
    assert "X3D_CPP_SHARED_NODES=OFF" in root
    assert root.index("FATAL_ERROR") < root.index("licenses/x3d_cpp")
    for path, text in scripts.items():
        assert "libx3d_cpp" not in text, path
        assert "x3d_cppTargets" not in text, path


def test_facades_link_only_their_owned_runtime_layer(
    configured_ci: Path,
) -> None:
    sdk_commands = run_checked(
        "ninja", "-C", str(configured_ci), "-t", "commands", "x3d_sdk_facade"
    )
    authoring_commands = run_checked(
        "ninja",
        "-C",
        str(configured_ci),
        "-t",
        "commands",
        "x3d_authoring_link_contract",
    )

    assert "libx3d_cpp_runtime.so" in sdk_commands
    assert "libx3d_cpp_authoring_runtime.so" in authoring_commands
    assert "libx3d_cpp_runtime.so" not in authoring_commands


def test_authoring_implementations_compile_once_in_owned_layer(
    configured_ci: Path,
) -> None:
    commands = json.loads(
        (configured_ci / "compile_commands.json").read_text(encoding="utf-8")
    )
    entries = [
        entry
        for entry in commands
        if Path(entry["file"]).resolve() in AUTHORING_RUNTIME_SOURCES
    ]

    assert {Path(entry["file"]).resolve() for entry in entries} == (
        AUTHORING_RUNTIME_SOURCES
    )
    assert len(entries) == len(AUTHORING_RUNTIME_SOURCES)
    assert all("x3d_cpp_authoring_runtime.dir" in entry["command"] for entry in entries)


def test_parser_implementations_compile_once_in_runtime_layer(
    configured_ci: Path,
) -> None:
    commands = json.loads(
        (configured_ci / "compile_commands.json").read_text(encoding="utf-8")
    )
    entries = [
        entry for entry in commands if Path(entry["file"]).resolve() in RUNTIME_SOURCES
    ]

    assert {Path(entry["file"]).resolve() for entry in entries} == RUNTIME_SOURCES
    assert len(entries) == len(RUNTIME_SOURCES)
    assert all("x3d_cpp_runtime.dir" in entry["command"] for entry in entries)


def test_mesh_implementation_compiles_once_in_runtime_layer(
    configured_ci: Path,
) -> None:
    commands = json.loads(
        (configured_ci / "compile_commands.json").read_text(encoding="utf-8")
    )
    entries = [
        entry
        for entry in commands
        if Path(entry["file"]).resolve() == MESH_RUNTIME_SOURCE
    ]

    assert len(entries) == 1
    assert "x3d_cpp_runtime.dir" in entries[0]["command"]

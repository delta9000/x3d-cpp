#!/usr/bin/env python3
"""Prints the licence texts of everything linked into the browser for a Rust target."""

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
TARGET = sys.argv[1]
LICENCE = re.compile(r"licen[cs]e|^copying|^notice|^copyright", re.I)
GRANT = "Permission is hereby granted"


def cargo(*args):
    command = ["cargo", *args, "--locked", "--manifest-path", ROOT / "apps/browser/Cargo.toml"]
    return subprocess.run(command, check=True, stdout=subprocess.PIPE, text=True).stdout


def linked_crates():
    # The tree has the features of the build and leaves out what only runs in it.
    tree = cargo("tree", "--target", TARGET, "-e", "normal,no-proc-macro", "--prefix", "none", "-f", "{p}")
    linked = {tuple(line.split()[:2]) for line in tree.splitlines() if line}
    metadata = json.loads(cargo("metadata", "--format-version", "1", "--filter-platform", TARGET))
    crates = [p for p in metadata["packages"] if (p["name"], "v" + p["version"]) in linked]
    if len(crates) != len(linked):
        sys.exit("cargo tree and cargo metadata name different crates")
    return sorted(crates, key=lambda p: (p["name"], p["version"]))


def texts(directory):
    for path in sorted(directory.rglob("*")):
        font = path.parent.name == "fonts" and path.suffix == ".txt"
        if path.is_file() and path.suffix != ".rs" and (font or LICENCE.search(path.name)):
            yield path.read_text(errors="replace")


def vendored():
    """The third-party code in libx3d_c, by name."""
    runtime = ROOT / "runtime"
    yield "quickjs-ng", (runtime / "script/vendor/quickjs/QUICKJS_LICENSE.txt").read_text()
    yield "zstd", (runtime / "import/splats/vendor/ZSTD_LICENSE.txt").read_text()
    yield "pl_mpeg", (runtime / "io/plmpeg/vendor/PL_MPEG_LICENSE.txt").read_text()
    fetched = ROOT / "build-browser/_deps"
    yield "open-dis-cpp", (fetched / "open_dis_cpp-src/LICENSE").read_text()
    yield "Jolt Physics", (fetched / "joltphysics-src/LICENSE").read_text()
    yield "asio", (fetched / "asio_standalone-src/asio/LICENSE_1_0.txt").read_text()
    for name, header in {"cgltf": "cgltf.h", "meshoptimizer": "meshoptimizer/meshoptimizer.h"}.items():
        source = (runtime / "import/gltf/vendor" / header).read_text()
        notices = [c for c in re.findall(r"/\*.*?\*/", source, re.S) if GRANT in c]
        if not notices:
            sys.exit(f"{header}: no licence text")
        for notice in notices:
            yield name, notice


def main():
    users, inventory, without = {}, [], []

    def add(name, text):
        names = users.setdefault(" ".join(text.split()), (text.strip("\n"), []))[1]
        if name not in names:
            names.append(name)

    for crate in linked_crates():
        if crate["source"] is None and "egui" not in crate["manifest_path"]:
            continue  # x3d-cpp's own, under LICENSE
        name = f"{crate['name']} {crate['version']}"
        inventory.append(f"  {name}: {crate['license']}, {crate['repository']}")
        found = list(texts(Path(crate["manifest_path"]).parent))
        # From the repository of a crate that publishes none.
        repository = "-".join(crate["repository"].split("/")[-2:])
        kept = ROOT / f"apps/browser/package/licences/{repository}.txt"
        if not found and kept.exists():
            found = [kept.read_text()]
        for text in found:
            add(name, text)
        if not found:
            without.append((name, crate["license"]))
    # Some crates publish no licence file. Each of those offers Apache-2.0.
    apache = next(entry for key, entry in users.items() if key.startswith("Apache License Version 2.0"))
    for name, licence in without:
        if "Apache-2.0" not in licence:
            sys.exit(f"{name} ({licence}) has no licence file")
        apache[1].append(name)
    for name, text in vendored():
        add(name, text)
    if "windows" in TARGET:  # In the library that mach-dxcompiler-rs links.
        add("DirectX Shader Compiler", (ROOT / "apps/browser/package/licences/DirectXShaderCompiler.txt").read_text())

    print("Third-party code in x3d-browser and libx3d_c, and its licences.\n")
    print("Where a crate offers a choice, it is used under Apache-2.0 or MIT, not the GPL.\n")
    print("Rust crates:\n")
    print("\n".join(inventory))
    print("\nIn libx3d_c: quickjs-ng, zstd, cgltf, meshoptimizer, and tinfl (public domain).")
    print("The Rust standard library's notices are in rust-library.html.")
    for text, names in users.values():
        print(f"\n{'=' * 78}\n{', '.join(names)}\n{'=' * 78}\n\n{text}")


main()

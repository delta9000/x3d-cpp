#!/usr/bin/env python3
"""Prints the licence texts of everything linked into the browser for a Rust target."""

import json
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
LICENCE = re.compile(r"licen[cs]e|^copying|^notice|^copyright", re.I)


def cargo(manifest, *args):
    command = ["cargo", *args, "--locked", "--manifest-path", manifest]
    return subprocess.run(command, check=True, stdout=subprocess.PIPE, text=True).stdout


def linked_crates(manifest, target):
    # The tree has the features of the build and leaves out what only runs in it.
    tree = cargo(manifest, "tree", "--target", target, "-e", "normal,no-proc-macro", "--prefix", "none", "-f", "{p}")
    linked = {tuple(line.split()[:2]) for line in tree.splitlines() if line}
    metadata = json.loads(cargo(manifest, "metadata", "--format-version", "1", "--filter-platform", target))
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
    yield from importers()


def importers():
    """What the glTF importer has from others."""
    vendor = ROOT / "runtime/import/gltf/vendor"
    yield "cgltf, jsmn", (vendor / "CGLTF_LICENSE.txt").read_text()
    yield "meshoptimizer", (vendor / "MESHOPTIMIZER_LICENSE.txt").read_text()


class Notices:
    """Licence texts, each with the names of what it covers."""

    def __init__(self):
        self.users = {}

    def add(self, name, text):
        names = self.users.setdefault(" ".join(text.split()), (text.strip("\n"), []))[1]
        if name not in names:
            names.append(name)

    def add_crates(self, manifest, target):
        """Adds the crates that a program links, and returns a line about each."""
        inventory, without = [], []
        for crate in linked_crates(manifest, target):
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
                self.add(name, text)
            if not found:
                without.append((name, crate["license"]))
        # Some crates publish no licence file. Each of those offers Apache-2.0.
        apache = next(entry for key, entry in self.users.items() if key.startswith("Apache License Version 2.0"))
        for name, licence in without:
            if "Apache-2.0" not in licence:
                sys.exit(f"{name} ({licence}) has no licence file")
            apache[1].append(name)
        return inventory

    def __str__(self):
        line = "=" * 78
        return "".join(f"\n{line}\n{', '.join(names)}\n{line}\n\n{text}\n" for text, names in self.users.values())


def main():
    target = sys.argv[1]
    notices = Notices()
    inventory = notices.add_crates(ROOT / "apps/browser/Cargo.toml", target)
    for name, text in vendored():
        notices.add(name, text)
    if "windows" in target:  # In the library that mach-dxcompiler-rs links.
        text = (ROOT / "apps/browser/package/licences/DirectXShaderCompiler.txt").read_text()
        notices.add("DirectX Shader Compiler", text)

    print("Third-party code in x3d-browser and libx3d_c, and its licences.\n")
    print("Where a crate offers a choice, it is used under Apache-2.0 or MIT, not the GPL.\n")
    print("Rust crates:\n")
    print("\n".join(inventory))
    print("\nIn libx3d_c: quickjs-ng, zstd, cgltf, meshoptimizer, and tinfl (public domain).")
    print("The Rust standard library's notices are in rust-library.html.")
    print(notices, end="")


if __name__ == "__main__":
    main()

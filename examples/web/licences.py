#!/usr/bin/env python3
"""Writes the licence texts of everything in the browser viewer's WebAssembly modules.

    licences.py SITE DRACO JOLT

SITE gets licences/third-party.txt, licences/rust-library.html, LICENSE and NOTICE. DRACO and
JOLT are the source folders of Draco and Jolt Physics. Needs cargo, and emsdk's environment (EMSDK).
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "apps/browser/package"))
from licences import Notices, importers  # noqa: E402


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    out, draco, jolt = Path(sys.argv[1]) / "licences", Path(sys.argv[2]), Path(sys.argv[3])
    emscripten = Path(os.environ["EMSDK"]) / "upstream/emscripten"
    notices = Notices()
    crates = notices.add_crates(ROOT / "examples/web/glsl/Cargo.toml", "wasm32-unknown-unknown")
    for name, text in importers():
        notices.add(name, text)
    for name, file in {
        "quickjs-ng": ROOT / "runtime/script/vendor/quickjs/QUICKJS_LICENSE.txt",
        "zstd": ROOT / "runtime/import/splats/vendor/ZSTD_LICENSE.txt",
        "Draco": draco / "LICENSE",
        "Jolt Physics": jolt / "LICENSE",
        "Emscripten": emscripten / "LICENSE",
        "musl": emscripten / "system/lib/libc/musl/COPYRIGHT",
        "libc++": emscripten / "system/lib/libcxx/LICENSE.TXT",
        "libc++abi": emscripten / "system/lib/libcxxabi/LICENSE.TXT",
        "libunwind": emscripten / "system/lib/libunwind/LICENSE.TXT",
        "compiler-rt": emscripten / "system/lib/compiler-rt/LICENSE.TXT",
    }.items():
        notices.add(name, file.read_text(encoding="utf-8"))

    out.mkdir(parents=True, exist_ok=True)
    (out / "third-party.txt").write_text(
        "Third-party code in the browser viewer, and its licences.\n\n"
        "Rust crates in webgpu/glsl.wasm and webgl/glsl.wasm, whose standard library has its notices in rust-library.html:\n\n"
        + "\n".join(crates) + "\n\nIn the other modules: tinfl (public domain), and what is named below.\n"
        + str(notices), encoding="utf-8")
    sysroot = subprocess.run(["rustc", "--print", "sysroot"], check=True, capture_output=True, text=True).stdout.strip()
    shutil.copy(Path(sysroot) / "share/doc/rust/COPYRIGHT-library.html", out / "rust-library.html")
    for name in ("LICENSE", "NOTICE"):
        shutil.copy(ROOT / name, out)


if __name__ == "__main__":
    main()

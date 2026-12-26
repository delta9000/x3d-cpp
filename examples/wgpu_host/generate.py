#!/usr/bin/env python3
"""Write generated/: what the host takes from the browser renderer in examples/web.

  generate.py            write generated/ again after a change to its sources
  generate.py --check    fail if generated/ is not what they give now

Holds the WGSL of the shared Slang shaders, the buffer layout, the stage modes and the
glyph atlas. It is committed, so that a build needs only Cargo. This script needs slangc in
the version that mise.toml pins (SLANGC, or on PATH) and Node.
"""
import filecmp
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
WEB, GENERATED = HERE.parent / "web", HERE / "generated"


def run(*args: object) -> str:
    done = subprocess.run([str(a) for a in args], cwd=HERE, stdout=subprocess.PIPE, text=True, check=False)
    if done.returncode:
        sys.exit(done.returncode)
    return done.stdout


def fingerprint(root: Path) -> str:
    """FNV-1a of the shader sources. build.rs computes the same."""
    value = 0xCBF29CE484222325
    files = {p.relative_to(root).as_posix(): p for p in root.rglob("*") if p.suffix in (".slang", ".json")}
    for name in sorted(files):
        for byte in name.encode() + files[name].read_bytes():
            value = (value ^ byte) * 0x100000001B3 & 0xFFFFFFFFFFFFFFFF
    return f"{value:016x}\n"


def generate(out: Path, site: Path) -> None:
    run(sys.executable, WEB / "gen_bindings.py", HERE / "../../adapters/c_api/include/x3d/x3d_c.h", site)
    run(sys.executable, WEB / "gen_font8x8.py", HERE / "../cpu_raster/cpuraster/font8x8.hpp", site / "font8x8.js")
    run("node", "extract.mjs", site, out)
    names = run(sys.executable, WEB / "gen_shaders.py", WEB / "shaders/modules.json", "vulkan", out).split()
    rows = "".join(f'    ("{name}", include_str!("{name}.wgsl")),\n' for name in names)
    (out / "shaders.rs").write_text(f"pub const SHADERS: &[(&str, &str)] = &[\n{rows}];\n", newline="\n")
    (out / "sources.fnv").write_text(fingerprint(WEB / "shaders"), newline="\n")


def main() -> None:
    if sys.argv[1:] not in ([], ["--check"]):
        sys.exit(__doc__)
    with tempfile.TemporaryDirectory() as tmp:
        out, site = Path(tmp, "generated"), Path(tmp, "web")
        out.mkdir()
        site.mkdir()
        generate(out, site)
        if not sys.argv[1:]:
            shutil.rmtree(GENERATED, ignore_errors=True)
            shutil.copytree(out, GENERATED)
            return
        names = {p.name for d in (out, GENERATED) if d.is_dir() for p in d.iterdir()}
        _, differ, missing = filecmp.cmpfiles(out, GENERATED, names, shallow=False)
        if differ or missing:
            sys.exit(f"generated/ is out of date ({', '.join(sorted(differ + missing))}). Run examples/wgpu_host/generate.py.")


if __name__ == "__main__":
    main()

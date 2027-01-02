#!/usr/bin/env python3
"""Compile the renderers' Slang shaders in examples/web/shaders to WGSL, or to GLSL for WebGL2.

  gen_shaders.py MODULES.json HOST OUT.js           ES module `export const SHADERS` for the site
  gen_shaders.py MODULES.json HOST OUTDIR           one NAME.wgsl per module
  gen_shaders.py MODULES.json HOST OUT.js WGSL2GLES the GLSL of each entry point, by module and name

"modules" in MODULES.json maps each module that every host uses to its "source", with any
"options" to define, "entries" to keep and "header" to put before the WGSL. "hosts" holds
what one HOST adds: options for all its modules, modules of its own, and the names of those it
goes "without". WGSL2GLES is the program of that name in examples/web/glsl.
Needs slangc (SLANGC, or on PATH). Prints the module names.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SLANG_VERSION = (2026, 24, 2)  # the oldest that compiles the shaders correctly


def check_compiler(slangc: str) -> None:
    need = ".".join(map(str, SLANG_VERSION))
    try:
        run = subprocess.run([slangc, "-v"], capture_output=True, text=True, check=False)
    except OSError:
        sys.exit(f"gen_shaders: {slangc} not found. Install Slang {need} (https://github.com/shader-slang/slang/releases) or set SLANGC.")
    found = re.search(r"\d+(?:\.\d+)+", run.stdout + run.stderr)
    if not found or tuple(map(int, found[0].split("."))) < SLANG_VERSION:
        sys.exit(f"gen_shaders: {slangc} is {found[0] if found else 'of unknown version'}, need Slang {need} or newer")


def compile_module(slangc: str, root: Path, options: list[str], module: dict) -> tuple[str, set[Path]]:
    with tempfile.TemporaryDirectory() as tmp:
        out, deps = Path(tmp, "out.wgsl"), Path(tmp, "deps")
        args = [slangc, str(root / module["source"]), "-I", str(root), "-target", "wgsl", "-o", str(out), "-depfile", str(deps),
                # A matrix is indexed by column, as the hosts store it. mul(v, M) is M times v.
                "-matrix-layout-row-major",
                # Workgroup memory starts at zero in WGSL. Entry points of one module may share a binding.
                "-warnings-as-errors", "all", "-warnings-disable", "41017,39001"]
        args += [f"-D{o}" for o in options + module.get("options", [])]
        for entry in module.get("entries", []):
            args += ["-entry", entry]
        run = subprocess.run(args, capture_output=True, text=True, check=False)
        if run.returncode or not out.exists():
            sys.exit(f"gen_shaders: {' '.join(args)}\n{run.stdout}{run.stderr}")
        text = out.read_text()
        # A make rule, which escapes the : and \ of a Windows path.
        rule = re.sub(r"\\([:\\])", r"\1", deps.read_text())
        used = {Path(p).resolve() for p in rule.split(": ", 1)[1].split()}
    # slangc numbers the specialization constants. Give the hosts their names back.
    for name in re.findall(r"^@id\(\d+\) override (\w+)_0 :", text, re.MULTILINE):
        text = re.sub(rf"\b{name}_0\b", name, text)
    text = re.sub(r"^@id\(\d+\) override", "override", text, flags=re.MULTILINE)
    return module.get("header", "") + text, used


def write_gles(translator: str, name: str, wgsl: str) -> dict[str, str]:
    texts = {}
    for stage, entry in re.findall(r"^@(vertex|fragment)\s*fn (\w+)", wgsl, re.MULTILINE):
        run = subprocess.run([translator, stage, entry], input=wgsl, capture_output=True, text=True, check=False)
        if run.returncode:
            sys.exit(f"gen_shaders: {name} {entry}: {run.stderr}")
        texts[entry] = run.stdout
    return texts


def pack_gles(modules: dict[str, dict[str, str]]) -> str:
    """The entry points of a module have most of their functions in common. Each is written once."""
    parts: dict[str, int] = {}
    uses = {name: {entry: [parts.setdefault(p, len(parts)) for p in re.sub(r"^ +", "", text, flags=re.MULTILINE).split("\n\n")]
                   for entry, text in entries.items()} for name, entries in modules.items()}
    return (f"const PARTS = {json.dumps(list(parts), indent=0)};\nconst USES = {json.dumps(uses)};\n"
            "const each = (object, f) => Object.fromEntries(Object.entries(object).map(([k, v]) => [k, f(v)]));\n"
            "export const SHADERS = each(USES, entries => each(entries, uses => uses.map(i => PARTS[i]).join('\\n\\n')));\n")


def main() -> None:
    manifest, host, out = Path(sys.argv[1]).resolve(), sys.argv[2], Path(sys.argv[3])
    translator = sys.argv[4] if len(sys.argv) > 4 else None
    slangc, root = os.environ.get("SLANGC", "slangc"), manifest.parent
    check_compiler(slangc)
    spec = json.loads(manifest.read_text())
    without = spec["hosts"][host].get("without", [])
    entries = {n: m for n, m in {**spec["modules"], **spec["hosts"][host]["modules"]}.items() if n not in without}
    options = spec["hosts"][host]["options"]
    with ThreadPoolExecutor(os.cpu_count()) as pool:
        results = list(pool.map(lambda m: compile_module(slangc, root, options, m), entries.values()))
        modules = {name: text for name, (text, _) in zip(entries, results)}
        if translator:
            modules = dict(zip(modules, pool.map(lambda m: write_gles(translator, *m), modules.items())))
    known = {root / m["source"] for h in spec["hosts"].values() for m in h["modules"].values()}
    # What only a left out module imports is for the other hosts to find.
    if not without and (unused := set(root.rglob("*.slang")) - known.union(*(files for _, files in results))):
        sys.exit(f"{manifest}: in no module: {sorted(str(p.relative_to(root)) for p in unused)}")
    if out.suffix == ".js":
        out.parent.mkdir(parents=True, exist_ok=True)
        head = "// Generated by examples/web/gen_shaders.py from examples/web/shaders.\n"
        out.write_text(head + (pack_gles(modules) if translator else f"export const SHADERS = {json.dumps(modules, indent=2)};\n"))
    else:
        out.mkdir(parents=True, exist_ok=True)
        for name, text in modules.items():
            (out / f"{name}.wgsl").write_text(text)
    print(*modules)


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Check that runtime/ directories include only their own layer or lower ones.

  check_layers.py [--root REPO] [--config layers.json] [--graph] [--fix-config]

layers.json:
  layers  ordered low to high; each names runtime/ directories ("." is the root)
  homes   header -> layer, for a file that belongs to another layer than its directory;
          the .cpp beside it with the same name follows it
  allow   "including file -> included file" -> reason, for an include still to remove

Every home and allow entry must still be needed. A stale entry fails, so both
lists only shrink. --fix-config drops stale entries; it never adds one.
Includes resolve as the compiler resolves them: the including directory, then
the include path in cmake/x3d/header-targets.cmake.
"""
import argparse
import collections
import json
import re
import sys
from pathlib import Path

INCLUDE = re.compile(r'^[ \t]*#[ \t]*include[ \t]*([<"])([^">]+)[">]', re.M)
COMMENT = re.compile(r"/\*.*?\*/", re.S)
SUFFIXES = {".hpp", ".cpp", ".h", ".inc"}
SKIP = {"tests", "test_support", "vendor"}


def scan(root):
    """Return (runtime files, [(file, line, included runtime path)], unresolved)."""
    runtime = root / "runtime"
    listed = re.search(r"set\(X3D_CPP_RUNTIME_PUBLIC_SUBDIRS ([^)]*)\)",
                       (root / "cmake/x3d/header-targets.cmake").read_text())
    if not listed:
        raise SystemExit("check_layers: X3D_CPP_RUNTIME_PUBLIC_SUBDIRS not found")
    path = [root / "generated_cpp_bindings", runtime, root / "include"]
    path += [runtime / name for name in listed[1].split()]
    files = [p for p in sorted(runtime.rglob("*")) if p.suffix in SUFFIXES
             and not SKIP & set(p.relative_to(runtime).parts)]
    by_name = collections.defaultdict(list)
    for file in files:
        by_name[file.name].append(file)
    edges, unresolved = [], []
    for file in files:
        text = COMMENT.sub(lambda m: "\n" * m[0].count("\n"), file.read_text(errors="replace"))
        for match in INCLUDE.finditer(text):
            line = text.count("\n", 0, match.start(2)) + 1
            places = ([file.parent] if match[1] == '"' else []) + path
            hit = next((d / match[2] for d in places if (d / match[2]).is_file()), None)
            if hit is None:
                # Backend targets add their own directory. Only a unique name is safe to follow.
                same = [f for f in by_name[Path(match[2]).name]
                        if match[1] == '"' and f.as_posix().endswith("/" + match[2])]
                if len(same) > 1:
                    unresolved.append((file.relative_to(root).as_posix(), line, match[2]))
                hit = same[0] if len(same) == 1 else None
            if hit is None:
                continue
            hit = hit.resolve()
            if hit.name.endswith(".gen.inc"):
                continue  # generated tables belong to the one file that includes them
            for base in (runtime, root / "include"):
                if hit.is_relative_to(base):
                    edges.append((file.relative_to(runtime).as_posix(), line,
                                  hit.relative_to(runtime).as_posix() if base == runtime
                                  else "include/" + hit.relative_to(base).as_posix()))
    return [f.relative_to(runtime).as_posix() for f in files], edges, unresolved


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    ap.add_argument("--config", type=Path)
    ap.add_argument("--graph", action="store_true", help="print the layer matrix")
    ap.add_argument("--fix-config", action="store_true", help="drop stale entries")
    args = ap.parse_args()
    root = args.root.resolve()
    config_path = args.config or root / "scripts/layers.json"
    config = json.loads(config_path.read_text())
    names = [layer["name"] for layer in config["layers"]]
    rank = {name: i for i, name in enumerate(names)}
    directory = {d: layer["name"] for layer in config["layers"] for d in layer["dirs"]}
    homes, allow = config["homes"], config["allow"]
    files, edges, unresolved = scan(root)

    def natural(file):
        if file.startswith("include/"):
            return names[-1]  # the SDK umbrella sits above everything in runtime/
        top = file.split("/")[0] if "/" in file else "."
        if top not in directory:
            raise SystemExit(f"check_layers: runtime/{top} has no layer in {config_path.name}")
        return directory[top]

    def home(file):
        """The homes key that covers this file, if any."""
        header = file[:-4] + ".hpp" if file.endswith(".cpp") else file
        return file if file in homes else header if header in homes else None

    def layer(file):
        return homes[home(file)] if home(file) else natural(file)

    faults = [f"{f}:{n}: ambiguous include {i!r}" for f, n, i in unresolved]
    used, seen, needed = set(), collections.Counter(), set()
    for a, line, b in edges:
        seen[layer(a), layer(b)] += 1
        # A home is needed while the file's directory would break some include.
        for file in (a, b):
            key = home(file)
            if key:
                x = natural(a) if home(a) == key else layer(a)
                y = natural(b) if home(b) == key else layer(b)
                if rank[x] < rank[y]:
                    needed.add(key)
        if rank[layer(a)] >= rank[layer(b)]:
            continue
        key = f"{a} -> {b}"
        if key in allow:
            used.add(key)
        else:
            faults.append(f"runtime/{a}:{line}: {layer(a)} includes {layer(b)} ({b})")
    stale_homes = sorted(h for h in homes if h not in files or h not in needed)
    stale_allow = sorted(set(allow) - used)
    if args.fix_config:
        config["homes"] = {k: v for k, v in homes.items() if k not in stale_homes}
        config["allow"] = {k: v for k, v in allow.items() if k in used}
        config_path.write_text(json.dumps(config, indent=2) + "\n")
    else:
        faults += [f"{config_path.name}: homes entry no longer needed: {h}" for h in stale_homes]
        faults += [f"{config_path.name}: allow entry no longer needed: {k}" for k in stale_allow]
    if args.graph:
        print("from\\to".ljust(10), *(n[:9].rjust(9) for n in names))
        for a in names:
            print(a.ljust(10), *(str(seen[a, b] or ".").rjust(9) for b in names))
    for fault in faults:
        print(fault, file=sys.stderr)
    if faults:
        return 1
    print(f"check_layers: OK ({len(files)} files, {len(edges)} includes, "
          f"{len(homes)} homes, {len(allow)} allowed)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

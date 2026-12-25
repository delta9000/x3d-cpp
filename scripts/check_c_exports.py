#!/usr/bin/env python3
"""Check that a built libx3d_c exports exactly the functions x3d_c.h declares.

tests/test_c_api_exports.py checks the version script against the header; this
checks the linked binary, so a build that ignores the version script (or a
symbol that leaks from a static dependency) is caught too.

Usage: check_c_exports.py --nm NM [--type-info] LIBRARY HEADER

--type-info allows C++ type information too, which a libx3d_c on the shared
runtime libraries exports (adapters/c_api/CMakeLists.txt).
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path


def declared(header: Path) -> set[str]:
    text = header.read_text(encoding="utf-8")
    return set(re.findall(r"^X3D_C_API\b[^;(]*?\b(x3d_\w+)\s*\(", text, re.M))


def exported(nm: str, library: Path) -> set[str]:
    out = subprocess.run(
        [nm, "-D", "--defined-only", str(library)],
        check=True,
        capture_output=True,
        text=True,
    ).stdout
    names = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 3 and parts[1] in {"T", "W", "V", "D", "B", "R", "i"}:
            names.add(parts[2].split("@")[0])
    return names


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--nm", default="nm")
    parser.add_argument("--type-info", action="store_true")
    parser.add_argument("library", type=Path)
    parser.add_argument("header", type=Path)
    args = parser.parse_args()
    want = declared(args.header)
    have = exported(args.nm, args.library)
    if args.type_info:
        have = {name for name in have if not name.startswith(("_ZTI", "_ZTS"))}
    if not want:
        print("no X3D_C_API declarations found", file=sys.stderr)
        return 1
    missing = sorted(want - have)
    extra = sorted(have - want)
    if missing or extra:
        print(f"missing exports: {missing}", file=sys.stderr)
        print(f"unexpected exports: {extra}", file=sys.stderr)
        return 1
    print(f"{args.library.name}: exports match the header ({len(want)} functions)")
    return 0


if __name__ == "__main__":
    sys.exit(main())

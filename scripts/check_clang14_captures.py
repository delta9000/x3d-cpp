#!/usr/bin/env python3
"""Run a Clang build and fail on lambdas that capture a structured binding.

Clang 14, the oldest supported Clang, rejects `auto [a, b] = f(); [&] { a; }`.
Newer Clang accepts it and reports it under -Wpre-c++20-compat, a group that
also reports every other C++20 feature. This runs the build command, prints its
output without the rest of that group, and fails when the build fails or a
capture is found:

    cmake -S . -B build -DCMAKE_CXX_FLAGS="-Wpre-c++20-compat -Wno-error=pre-c++20-compat"
    scripts/check_clang14_captures.py cmake --build build
"""

from __future__ import annotations

import re
import subprocess
import sys
from collections.abc import Iterable, Iterator

FLAGS = ["-Wpre-c++20-compat", "-Wno-error=pre-c++20-compat"]
GROUP = "-Wpre-c++20-compat]"
CAPTURE = "captured structured bindings"
INCLUDED = re.compile(r"In file included from |\s+from \S+:\d+")
DIAGNOSTIC = re.compile(r".*: (?:warning|error|fatal error): ")
STATUS = re.compile(r"\[\d+/\d+\] |FAILED: |ninja: ")
COUNT = re.compile(r"\d+ warnings? generated\.$")

# Fails under Clang 14. The check is void if the installed Clang stays silent.
PROBE = "struct P { int x; };\nint f(P p) {\n  auto [a] = p;\n  return [&] { return a; }();\n}\n"


def filter_output(lines: Iterable[str], captures: list[str]) -> Iterator[str]:
    """Yield the lines to print; append each distinct capture to `captures`."""
    includes: list[str] = []
    keep = True
    for line in lines:
        text = line.rstrip()
        if INCLUDED.match(text):
            includes.append(line)
            continue
        if DIAGNOSTIC.match(text):
            keep = GROUP not in text
            if not keep and CAPTURE in text and text not in captures:
                captures.append(text)
                keep = True
            if not keep:
                includes.clear()
        elif STATUS.match(text):
            keep = True
        elif COUNT.match(text):
            continue
        if keep:
            yield from includes
            includes.clear()
            yield line
    yield from includes


def probe(compiler: str = "clang++") -> bool:
    """Whether the installed Clang still reports the capture in PROBE."""
    result = subprocess.run(
        [compiler, "-std=c++20", "-fsyntax-only", *FLAGS, "-x", "c++", "-"],
        input=PROBE, capture_output=True, text=True, check=False,
    )
    captures: list[str] = []
    list(filter_output(result.stderr.splitlines(True), captures))
    return bool(captures)


def main(command: list[str]) -> int:
    if not command:
        print(__doc__, file=sys.stderr)
        return 2
    if not probe():
        print("clang++ no longer reports a captured structured binding; update this script.", file=sys.stderr)
        return 1
    captures: list[str] = []
    with subprocess.Popen(
        command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace"
    ) as build:
        assert build.stdout is not None
        for line in filter_output(build.stdout, captures):
            print(line, end="", flush=True)
    if captures:
        print(f"\n{len(captures)} lambda capture(s) of a structured binding, which Clang 14 rejects.")
        print("Capture a copy or a reference by name instead: [&a = a].")
        print("\n".join(captures))
    return build.returncode or bool(captures)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

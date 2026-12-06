"""Hand-written headers carry no using-directives (CLAUDE.md, generated-bindings.md)."""

from __future__ import annotations

import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIRECTIVE = re.compile(r"^\s*using\s+namespace\b", re.M)
# Vendored code and the generated bindings (emitted by src/x3d_cpp_gen) are out of scope.
EXEMPT = ("generated_cpp_bindings/", "third_party/", "/vendor/", "runtime/test_support/doctest/")


def _headers() -> list[str]:
    out = subprocess.run(
        ["git", "ls-files", "*.hpp", "*.h"], cwd=ROOT, check=True, capture_output=True, text=True
    ).stdout.split()
    return [p for p in out if not any(e in p or p.startswith(e) for e in EXEMPT)]


def test_no_using_namespace_in_hand_written_headers() -> None:
    offenders = []
    for rel in _headers():
        text = (ROOT / rel).read_text(encoding="utf-8", errors="replace")
        code = re.sub(r"//[^\n]*", "", text)
        if DIRECTIVE.search(code):
            offenders.append(rel)
    assert not offenders, f"using-directives in headers: {offenders}"

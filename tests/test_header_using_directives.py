"""Headers carry no using-directives (CLAUDE.md, generated-bindings.md)."""

from __future__ import annotations

import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DIRECTIVE = re.compile(r"^\s*using\s+namespace\b", re.M)
# Vendored code is out of scope; the generator emits using-declarations instead.
EXEMPT = ("third_party/", "/vendor/", "runtime/test_support/doctest/")


def _headers() -> list[str]:
    # Include new headers and drop deleted paths even before a move is staged.
    out = subprocess.run(
        ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard", "*.hpp", "*.h"],
        cwd=ROOT,
        check=True,
        capture_output=True,
        text=True,
    ).stdout.split("\0")
    return [
        p for p in out
        if (ROOT / p).is_file() and not any(e in p or p.startswith(e) for e in EXEMPT)
    ]


def test_no_using_namespace_in_headers() -> None:
    offenders = []
    for rel in _headers():
        text = (ROOT / rel).read_text(encoding="utf-8", errors="replace")
        code = re.sub(r"//[^\n]*", "", text)
        if DIRECTIVE.search(code):
            offenders.append(rel)
    assert not offenders, f"using-directives in headers: {offenders}"

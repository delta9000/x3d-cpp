"""The shared C library exports exactly the functions its header declares."""

from __future__ import annotations

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / "adapters/c_api/include/x3d/x3d_c.h"
MAP = ROOT / "adapters/c_api/x3d_c.map"


def _header() -> str:
    return HEADER.read_text(encoding="utf-8")


def _declared() -> set[str]:
    return set(re.findall(r"^X3D_C_API\b[^;(]*?\b(x3d_\w+)\s*\(", _header(), re.M))


def _map() -> str:
    return re.sub(r"/\*.*?\*/", "", MAP.read_text(encoding="utf-8"), flags=re.S)


def test_version_script_lists_every_declared_function_and_nothing_else() -> None:
    body = _map()
    match = re.search(r"global:(.*?)local:\s*\*\s*;", body, re.S)
    assert match, "x3d_c.map needs a global list and `local: *;`"
    exported = set(re.findall(r"\b(\w+)\s*;", match.group(1)))
    declared = _declared()
    assert declared, "no X3D_C_API declarations found"
    assert exported == declared, {
        "missing from map": sorted(declared - exported),
        "not in header": sorted(exported - declared),
    }


def test_version_node_matches_the_header_abi_major() -> None:
    major = re.search(r"#define X3D_C_API_VERSION (\d+)u", _header())
    assert major
    assert re.match(rf"\s*X3D_C_{major.group(1)}\s*\{{", _map())


def test_every_declared_function_is_in_the_reference() -> None:
    pages = (ROOT / "docs/wiki/reference/c-api").glob("*.md")
    named = set(re.findall(r"\bx3d_\w+", "\n".join(p.read_text(encoding="utf-8") for p in pages)))
    assert _declared() <= named, sorted(_declared() - named)

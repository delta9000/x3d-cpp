"""Every X3D_* CMake cache option is listed in the build reference's option table."""

from __future__ import annotations

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def declared_options() -> set[str]:
    names: set[str] = set()
    for path in [ROOT / "CMakeLists.txt", *sorted((ROOT / "cmake").rglob("*.cmake"))]:
        text = path.read_text(encoding="utf-8")
        names.update(re.findall(r"\boption\(\s*(X3D_[A-Z0-9_]+)", text))
        for match in re.finditer(r"\bset\(\s*(X3D_[A-Z0-9_]+)\b(.*?)\)", text, re.S):
            if re.search(r"\bCACHE\s+(?:BOOL|STRING|PATH|FILEPATH)\b", match.group(2)) and "FORCE" not in match.group(2):
                names.add(match.group(1))
    return names


def documented_options() -> set[str]:
    page = (ROOT / "docs/wiki/reference/build-and-tasks.md").read_text(encoding="utf-8")
    section = page.split("## CMake options", 1)[1].split("\n## ", 1)[0]
    return set(re.findall(r"^\| `(X3D_[A-Z0-9_]+)` \|", section, re.M))


def test_every_option_is_documented() -> None:
    declared = declared_options()
    assert "X3D_CPP_BUILD_DRACO" in declared
    assert declared - documented_options() == set()


def test_documented_options_exist() -> None:
    assert documented_options() - declared_options() == set()

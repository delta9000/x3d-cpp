"""The pages that describe the outside formats keep up with the code that writes them."""

from __future__ import annotations

import re
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
REFERENCE = REPO / "docs" / "wiki" / "reference"


def section(page: str, heading: str) -> str:
    """The text of a page from a heading to the next one of its level or above."""
    text = (REFERENCE / page).read_text()
    level = heading.split(" ")[0]
    start = text.index(f"\n{heading}\n") + 1
    end = re.search(rf"\n#{{1,{len(level)}}} ", text[start + len(heading):])
    return text[start:start + len(heading) + end.start()] if end else text[start:]


def constant(path: str, pattern: str) -> str:
    return re.search(pattern, (REPO / path).read_text()).group(1)


def test_the_scenario_page_has_every_line_of_the_help() -> None:
    usage = (REPO / "tools/scene_run.cpp").read_text()
    grammar = usage[usage.index("Scenario lines"):usage.index("T counts from tick 0")]
    lines = re.findall(r'^ {4}" {4}(at T )?([a-z][a-z0-9-]*)', grammar, re.M)
    help_says = {("action" if at else "directive", word) for at, word in lines} | {("directive", "at")}
    page = section("scene-suite.md", "## Scenario")
    directives, actions = page.split("| Action | Effect |")
    page_says = {(kind, word) for kind, table in (("directive", directives), ("action", actions))
                 for row in re.findall(r"^\| (`.*?) \| ", table, re.M)
                 for word in re.findall(r"`([a-z][a-z0-9-]*)", row) if word not in ("up",)}
    assert len(help_says) > 20
    assert page_says == help_says


def test_the_stability_page_has_the_versions_the_code_declares() -> None:
    wire = constant("adapters/x3drc/src/script_host.cpp", r"kWireVersions\[\] = \{\{(\d+, \d+)\}\}").replace(", ", ".")
    assert constant("adapters/x3drc/java/x3drc/script/ScriptHost.java", r'PROTOCOL = "([\d.]+)"') == wire
    assert constant("adapters/x3drc/ecmascript/ecmascript_host.js", r"PROTOCOL = '([\d.]+)'") == wire
    x3drc = re.findall(r"\{(\d+), (\d+)\}",
                       constant("adapters/x3drc/src/server.cpp", r"kVersions\[\] = \{(.*)\};"))
    declared = {
        "X3DRC": " and ".join(".".join(v) for v in x3drc),
        "Script host wire": wire,
        "Runner format": constant("tools/scene_run_detail.hpp", r"kFormat = (\d+);"),
        "`extras.x3d`": constant("runtime/extract/GltfExtras.hpp", r"kGltfExtrasFormat = (\d+);"),
        "`x3d validate --json`": constant("tools/x3d_cli/validate.cpp", r"kFormat = (\d+);"),
        "`--report`": constant("tools/x3d_cli/loss_report.cpp", r"kFormat = (\d+);"),
        "`x3d sim --json`": constant("tools/x3d_cli/sim.cpp", r"kTraceFormat = (\d+);"),
    }
    table = section("api-stability.md", "## Formats and protocols").split("One rule holds")[0]
    rows = re.findall(r"^\| \[(.+?)\]\(.*?\).*? \| ([\d. and]+)[;|]? ?.*$", table, re.M)
    assert {name: version.strip() for name, version in rows} == declared

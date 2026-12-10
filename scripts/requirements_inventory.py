#!/usr/bin/env python3
"""Index review units in a local copy of the official X3D 4.0 Part 1 HTML."""

from __future__ import annotations

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re

from lxml import html


REPO = Path(__file__).resolve().parent.parent
MANIFEST = REPO / "docs/conformance/requirements-sources.json"
BASE = "https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-IS/Part01/"
EXPECTED = {str(i) for i in range(1, 43)} | set("ABCDEFGHIJKLMZ")
PROFILES = {"A": "Core", "B": "Interchange", "C": "Interactive", "D": "MPEG4Interactive",
            "E": "Immersive", "F": "Full", "H": "CADInterchange", "M": "MedicalInterchange"}
LINK = re.compile(r"(?:components/)?[a-zA-Z0-9_-]+\.html")
TITLE_SCOPE = re.compile(r", (?:Annex ([A-Z])|(\d+)\s)")
SECTION = re.compile(r"^((?:[A-Z]|\d+)(?:\.\d+)+)")
HEADINGS = {"h1", "h2", "h3", "h4", "h5", "h6"}
BLOCKS = {"p", "li", "dt", "dd", "pre", "blockquote", "figcaption"}


def normalize(text: str) -> str:
    return " ".join(text.split())


def local_text(element) -> str:
    """Keep inline contents, leaving nested lists and other blocks independent."""
    parts = [element.text or ""]
    for child in element:
        if isinstance(child.tag, str) and child.tag not in BLOCKS | {"ol", "ul", "dl", "table"}:
            parts.append(local_text(child))
        parts.append(child.tail or "")
    return "".join(parts)


def locate_pages(root: Path) -> list[str]:
    content = html.fromstring((root / "Architecture.html").read_bytes())
    links = {link for link in content.xpath("//table//a/@href") if LINK.fullmatch(link)}
    return ["Architecture.html", *sorted(links - {"Architecture.html"})]


def review_units(doc, scope: str):
    """Yield section, kind and normalized content in source order.

    Indexing is deliberately inclusive. A legend, example or informative table
    may contain relevant context, and a single item may contain multiple duties.
    """
    section = scope
    added = Counter()
    for element in doc.xpath("//body//*[self::h1 or self::h2 or self::h3 or self::h4 "
                             "or self::h5 or self::h6 or self::p or self::li or "
                             "self::dt or self::dd or self::pre or self::blockquote or "
                             "self::figcaption or self::table or self::tr]"):
        if element.tag in HEADINGS:
            heading = normalize(element.text_content())
            if match := SECTION.match(heading):
                section = match[1]
                # The MedicalInterchange page is Annex M and retains L labels.
                if scope == "M" and section.startswith("L."):
                    section = "M" + section[1:]
            continue
        if element.tag == "table":
            previous = element.getprevious()
            caption = normalize(previous.text_content()) if previous is not None else ""
            if table := re.match(r"Table (\S+)\s*[—–-]", caption):
                table_number = table[1]
                if scope == "M" and table_number.startswith("L."):
                    table_number = "M" + table_number[1:]
                table_id = f"{section}/table-{table_number}"
            else:
                table_id = f"{section}/table"
            # Iterate at each table so nested list markup stays inside its row.
            for row in element.xpath("./tr|./thead/tr|./tbody/tr|./tfoot/tr"):
                cells = [normalize(cell.text_content()) for cell in row.xpath("./th|./td")]
                if any(cells):
                    added[table_id] += 1
                    yield f"{table_id}/{added[table_id]}", "table", " | ".join(cells)
            continue
        if element.tag == "tr" or any(parent.tag in {"td", "th", "pre"} for parent in element.iterancestors()):
            continue
        if content := normalize(local_text(element)):
            kind = "grammar" if element.tag == "pre" else "prose"
            prefix = f"{section}/{kind}"
            added[prefix] += 1
            yield f"{prefix}/{added[prefix]}", kind, content


def profile_levels(root: Path, sources: list[dict], component_names: dict[str, str]) -> dict:
    # The Full table links to textureprojection.html with the wrong case.
    component_pages = {entry["path"].casefold(): component_names[f'{entry["scope"]}.1.1']
                       for entry in sources if entry["path"].startswith("components/")}
    profiles = {}
    for entry in sources:
        if entry["scope"] not in PROFILES:
            continue
        path = entry["path"]
        doc = html.fromstring((root / path).read_bytes())
        rows = doc.xpath("//a[@name='t-ComponentsAndLevels']/ancestor::p[1]"
                         "/following-sibling::table[1]//tr[td]")
        if not rows:
            raise ValueError(f"{path}: no component-level rows")
        levels = {}
        for row in rows:
            _, level, reference = row.xpath("./td")
            link, = reference.xpath(".//a/@href")
            name = component_pages[link.partition("#")[0].casefold()]
            if name in levels:
                raise ValueError(f"{path}: duplicate component {name}")
            levels[name] = int(normalize(level.text_content()))
        profiles[PROFILES[entry["scope"]]] = dict(sorted(levels.items()))
    return dict(sorted(profiles.items()))


def profile_node_sets(root: Path, sources: list[dict]) -> dict[str, list[str]]:
    """Read the concrete node names from the B–F, H and M node tables."""
    result = {}
    for source in sources:
        scope = source["scope"]
        if scope not in PROFILES or scope == "A":
            continue
        path = source["path"]
        doc = html.fromstring((root / path).read_bytes())
        # The MedicalInterchange page retains L table numbers, which
        # review_units normalizes against the annex's published title.
        prefix = f"{scope}.5/table-{scope}.3/"
        names = [entry.split(" | ", 1)[0] for locator, kind, entry in review_units(doc, scope)
                 if kind == "table" and locator.startswith(prefix) and not locator.endswith("/1")]
        if not names or len(set(names)) != len(names):
            raise ValueError(f"{path}: expected a nonempty, unique profile node set")
        result[PROFILES[scope]] = sorted(names)
    return dict(sorted(result.items()))


def component_prerequisites(root: Path, sources: list[dict], component_names: dict[str, str]) -> dict:
    """Extract the first two columns of each published component support table."""
    names = {name.casefold(): name for name in component_names.values()}
    # The tables also use these labels for the corresponding named components.
    names.update({
        "interpolator": "Interpolation",
        "environmentaldevicesensor": "EnvironmentalSensor",
        "pointdevicesensor": "PointingDeviceSensor",
    })
    result = {}
    for entry in sources:
        if not entry["path"].startswith("components/"):
            continue
        path = entry["path"]
        doc = html.fromstring((root / path).read_bytes())
        matching = []
        for table in doc.xpath("//table"):
            rows = table.xpath("./tr|./thead/tr|./tbody/tr|./tfoot/tr")
            if rows and [normalize(cell.text_content()).casefold()
                         for cell in rows[0].xpath("./th|./td")][:2] == ["level", "prerequisites"]:
                matching.append(rows[1:])
        if len(matching) != 1:
            raise ValueError(f"{path}: expected exactly one component support table")
        levels = {}
        for row in matching[0]:
            cells = row.xpath("./td")
            if not cells or not (level := normalize(cells[0].text_content())).isdigit():
                continue
            if int(level) != len(levels) + 1:
                raise ValueError(f"{path}: unexpected support level {level}")
            required = {}
            value = normalize(" ".join(cells[1].itertext()))
            if value.casefold() != "none":
                for item in re.split(r"(?<=\d)\s*;\s*|(?<=\d)\s+(?=[A-Za-z])", value):
                    match = re.fullmatch(r"(.+?)\s+([1-9]\d*)", item.rstrip(";"))
                    if not match or (key := re.sub(r"\s+", "", match[1]).casefold()) not in names:
                        raise ValueError(f"{path}: unrecognized prerequisite {item!r} at level {level}")
                    name = names[key]
                    if name in required:
                        raise ValueError(f"{path}: repeated prerequisite {name} at level {level}")
                    required[name] = int(match[2])
            levels[level] = dict(sorted(required.items()))
        if not levels:
            raise ValueError(f"{path}: support table has no levels")
        result[component_names[f'{entry["scope"]}.1.1']] = levels
    return dict(sorted(result.items()))


def inventory(root: Path) -> dict:
    sources = []
    component_names = {}
    for path in locate_pages(root):
        source = (root / path).read_bytes()
        doc = html.fromstring(source)
        title = normalize(doc.findtext(".//title", default=""))
        match = TITLE_SCOPE.search(title)
        scope = (match[1] or match[2]) if match else ""
        entry = {"path": path, "scope": scope, "sha256": hashlib.sha256(source).hexdigest()}
        if scope:
            entry["type"] = ("informative" if scope in {"G", "L", "Z"} else
                             "reference" if scope in {"1", "2", "3"} else "normative")
            units = list(review_units(doc, scope))
            counts = Counter(kind for _, kind, _ in units)
            entry["units"] = dict(sorted(counts.items()))
            if path.startswith("components/"):
                clause = f"{scope}.1.1"
                names = [match[1].strip() for locator, _, content in units
                         if locator.startswith(clause + "/")
                         and (match := re.match(r'The name of this component is "([^"]+)"', content))]
                if len(names) != 1:
                    raise ValueError(f"{path}: expected one component name in {clause}")
                component_names[clause] = names[0]
        sources.append(entry)
    by_scope = Counter(source["scope"] for source in sources if source["scope"])
    if set(by_scope) != EXPECTED or any(count != 1 for count in by_scope.values()):
        raise ValueError(f"source scope mismatch: missing {sorted(EXPECTED - set(by_scope))}, "
                         f"unexpected {sorted(set(by_scope) - EXPECTED)}, "
                         f"duplicate {sorted(scope for scope, n in by_scope.items() if n > 1)}")
    return {"standard": "ISO/IEC 19775-1:2023 (X3D 4.0)", "base_url": BASE, "sources": sources,
            "component_names": dict(sorted(component_names.items(), key=lambda item: int(item[0].split(".")[0]))),
            "profiles": profile_levels(root, sources, component_names),
            "profile_node_sets": profile_node_sets(root, sources),
            "component_prerequisites": component_prerequisites(root, sources, component_names)}


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("html", type=Path, help="local Part01 HTML directory")
    modes = parser.add_mutually_exclusive_group(required=True)
    modes.add_argument("--write", action="store_true", help="write the source manifest")
    modes.add_argument("--check", action="store_true", help="compare local sources to the manifest")
    modes.add_argument("--show", metavar="SCOPE", help="print the review units of a chapter or annex")
    args = parser.parse_args()
    data = inventory(args.html)
    if args.show:
        source = next((source for source in data["sources"] if source["scope"] == args.show), None)
        if source is None:
            parser.error(f"no chapter or annex {args.show!r}")
        doc = html.fromstring((args.html / source["path"]).read_bytes())
        for locator, _, content in review_units(doc, args.show):
            print(f"{locator}\t{content}")
        return 0
    if args.write:
        MANIFEST.write_text(json.dumps(data, indent=2) + "\n")
    elif json.loads(MANIFEST.read_text()) != data:
        parser.error("local source hashes or review-unit counts differ from the manifest")
    sections = [source for source in data["sources"] if source["scope"]]
    totals = Counter()
    for section in sections:
        totals.update(section["units"])
    print(f"Part 1 source inventory: {len(data['sources'])} pages; "
          f"{len(sections)} numbered chapters and lettered annexes")
    print("Review units: " + ", ".join(f"{totals[kind]} {kind}" for kind in sorted(totals)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

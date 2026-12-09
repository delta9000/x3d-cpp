#!/usr/bin/env python3
"""Requirements register: the normative sentences of ISO/IEC 19775-1 version 4.0,
counted per clause, and the evidence the repository holds for each clause.

  requirements_register.py count --spec DIR   recount from a local copy of the
                                              standard (Part01 *.md); rewrites
                                              docs/conformance/requirements.json
  requirements_register.py report [-v]        clauses with normative sentences,
                                              and which spec models, scenes and
                                              findings cite them
  requirements_register.py audit [--unmapped] check individual obligation records
                                              and show the remaining source queue

The register holds clause numbers, counts and sentence hashes, never the text.
Format and method: docs/wiki/reference/requirements-register.md.
"""

from __future__ import annotations

import argparse
import collections
import hashlib
import json
import re
import subprocess
import sys
from pathlib import Path

import yaml

REPO = Path(__file__).resolve().parent.parent
REGISTER = REPO / "docs" / "conformance" / "requirements.json"
OBLIGATIONS = REGISTER.with_name("obligations.yaml")
SOURCE_INVENTORY = REGISTER.with_name("requirements-sources.json")
REVIEWS = REGISTER.with_name("obligation-reviews.yaml")
CLAUSES = REPO / "tests" / "scenes" / "spec-clauses.json"
SCENES = REPO / "tests" / "scenes"
FINDINGS = REPO / "docs" / "conformance" / "findings.yaml"
SDK_BASELINE = "47d51ec5a905007ea9f45ed11c9f632aaf73c090"
SDK_APPROVED_DEVIATIONS = {"layer-first-explicit-ordinal": "LAY-ORDINAL-BASE"}

STANDARD = "ISO/IEC 19775-1:2023 (X3D 4.0)"
# The chapters of Part 1 that hold numbered clauses with normative text.
SOURCES = ("concepts.md", "conformance.md", "fieldTypes.md", "components/*.md")

HEADING = re.compile(r"^#{1,6}\s+(\d+(?:\.\d+)+)\s+\S")
NUMBER = re.compile(r"\d+(?:\.\d+)+")
SHALL = re.compile(r"\bshall\b", re.IGNORECASE)
SCENE_CITATION = re.compile(r"§\s*(\d+(?:\.\d+)+)")


# ---------------------------------------------------------------- counting


def sentences(text: str) -> list[str]:
    """The sentences of a clause body: code blocks and NOTE paragraphs dropped
    (they are informative), whitespace folded."""
    text = re.sub(r"```.*?```", " ", text, flags=re.DOTALL)
    paragraphs = [p for p in re.split(r"\n\s*\n", text) if not p.lstrip().startswith("NOTE")]
    flat = " ".join(" ".join(p.split()) for p in paragraphs)
    return [s for s in re.split(r"(?<=[.;])\s+(?=[A-Z(\"'*_])", flat) if s]


def count(spec: Path) -> dict[str, list[str]]:
    """Clause -> the hashes of its sentences that say "shall", in order."""
    files = []
    for pattern in SOURCES:
        files += sorted(spec.glob(pattern))
    if not files:
        raise SystemExit(f"{spec}: none of {', '.join(SOURCES)}")
    known = json.loads(CLAUSES.read_text())
    out: dict[str, list[str]] = {}

    def add(clause: str | None, body: list[str]) -> None:
        if clause is None:
            return
        found = [s for s in sentences("\n".join(body)) if SHALL.search(s)]
        if found:
            out.setdefault(clause, []).extend(
                hashlib.sha256(s.encode()).hexdigest()[:12] for s in found)

    for path in files:
        clause, body = None, []
        for line in path.read_text(errors="ignore").splitlines():
            m = HEADING.match(line)
            if m:
                add(clause, body)
                clause, body = m.group(1), []
                if clause not in known:
                    raise SystemExit(f"{path.name}: clause {clause} is not in {CLAUSES.name}")
            else:
                body.append(line)
        add(clause, body)
    return out


def key(clause: str) -> list[int]:
    return [int(part) for part in clause.split(".")]


def cmd_count(args) -> int:
    found = count(Path(args.spec))
    data = {
        "standard": STANDARD,
        "method": "sentences containing the word shall, per numbered clause of Part 1 "
                  "(clauses 4 to 6 and the component clauses); NOTE paragraphs and code "
                  "blocks excluded. Each entry is the first 12 hex digits of the sentence's "
                  "SHA-256, so a recount shows which sentences changed without the text.",
        "sentences": sum(len(v) for v in found.values()),
        "clauses": {c: found[c] for c in sorted(found, key=key)},
    }
    REGISTER.write_text(json.dumps(data, indent=1) + "\n")
    print(f"{data['sentences']} sentences in {len(found)} clauses -> "
          f"{REGISTER.relative_to(REPO)}")
    return 0


# ---------------------------------------------------------------- evidence


def model_groups():
    sys.path.insert(0, str(REPO))
    from tests import spec_models as sm
    return (sm.all_models(), sm.all_pixel_models(), sm.all_geometry_models())


def model_citations() -> dict[str, set[str]]:
    """Clause -> the spec models with a rule citing it."""
    out: dict[str, set[str]] = collections.defaultdict(set)
    for group in model_groups():
        for name, cls in group.items():
            for rule in cls.rules.values():
                for clause in NUMBER.findall(rule.clause):
                    out[clause].add(name)
    return out


def scene_citations() -> dict[str, set[str]]:
    """Clause -> the scenes whose expectation file cites it (`spec` or a `why`)."""
    out: dict[str, set[str]] = collections.defaultdict(set)
    for path in sorted(SCENES.glob("*/*.yaml")):
        name = str(path.relative_to(SCENES).with_suffix(""))
        doc = yaml.safe_load(path.read_text())
        citations = [*doc["spec"], *(expect["why"] for expect in doc["expect"])]
        for text in citations:
            for clause in SCENE_CITATION.findall(text):
                out[clause].add(name)
    return out


def finding_citations() -> dict[str, set[str]]:
    out: dict[str, set[str]] = collections.defaultdict(set)
    for finding in yaml.safe_load(FINDINGS.read_text()):
        for clause in NUMBER.findall(str(finding.get("clause", ""))):
            out[clause].add(finding["id"])
    return out


def within(clause: str, table: dict[str, set[str]]) -> set[str]:
    """What cites the clause or one of its subclauses."""
    out: set[str] = set()
    for cited, names in table.items():
        if cited == clause or cited.startswith(clause + "."):
            out |= names
    return out


def evidence() -> list[dict]:
    register = json.loads(REGISTER.read_text())
    titles = json.loads(CLAUSES.read_text())
    models, scenes, findings = model_citations(), scene_citations(), finding_citations()
    rows = []
    for clause, hashes in register["clauses"].items():
        rows.append({
            "clause": clause,
            "title": titles.get(clause, ""),
            "sentences": len(hashes),
            "models": sorted(within(clause, models)),
            "scenes": sorted(within(clause, scenes)),
            "findings": sorted(within(clause, findings)),
        })
    return rows


def cmd_report(args) -> int:
    rows = evidence()
    total = sum(r["sentences"] for r in rows)

    def share(pred) -> str:
        picked = [r for r in rows if pred(r)]
        n = sum(r["sentences"] for r in picked)
        return f"{n:4d} sentences in {len(picked):3d} clauses ({100 * n / total:.0f}%)"

    print(f"{STANDARD}: {total} normative sentences in {len(rows)} clauses")
    print(f"  a spec model rule cites the clause : {share(lambda r: r['models'])}")
    print(f"  a scene cites the clause           : {share(lambda r: r['scenes'])}")
    print(f"  a model or a scene                 : {share(lambda r: r['models'] or r['scenes'])}")
    print(f"  neither, but a finding             : "
          f"{share(lambda r: not r['models'] and not r['scenes'] and r['findings'])}")
    print(f"  nothing cites the clause           : "
          f"{share(lambda r: not (r['models'] or r['scenes'] or r['findings']))}")
    bare = sorted((r for r in rows if not (r["models"] or r["scenes"])),
                  key=lambda r: (-r["sentences"], key(r["clause"])))
    print("\nClauses with normative sentences that no model or scene cites:")
    for r in bare if args.verbose else bare[:20]:
        extra = f"  findings: {', '.join(r['findings'])}" if r["findings"] else ""
        print(f"  §{r['clause']:10} {r['sentences']:2d}  {r['title']}{extra}")
    if not args.verbose and len(bare) > 20:
        print(f"  ... and {len(bare) - 20} more (-v lists them all)")
    return 0


# ---------------------------------------------------------------- obligation audit

DISPOSITIONS = ("verified", "partial", "gap", "deviation", "informative", "external")
SURFACES = {"document", "runtime", "host", "binding", "reference"}
ANNEXES = set("ABCDEFGHIJKLMZ")


def audit_evidence() -> set[str]:
    """Resolve test, model, scene, and reference-table evidence identifiers."""
    rules = {f"model:{name}.{rule}" for group in model_groups()
             for name, model in group.items() for rule in model.rules}
    from scripts.check_sai_services import collect_evidence
    native = {f"native:{name}" for name in collect_evidence(REPO)}
    # The renderer registers one CTest per source through a CMake foreach.
    cpu = REPO / "examples/cpu_raster"
    cmake = (cpu / "CMakeLists.txt").read_text()
    suite = re.search(r"set\(CPURASTER_TESTS\s+(.*?)\)", cmake, flags=re.DOTALL)
    if suite and "add_test(NAME x3d_cpuraster_${t}" in cmake:
        native.update(f"native:x3d_cpuraster_{name}" for name in suite[1].split()
                      if (cpu / "tests" / f"{name}.cpp").is_file())
    scenes = set()
    for path in SCENES.glob("*/*.yaml"):
        name = path.relative_to(SCENES).with_suffix("").as_posix()
        for assertion in yaml.safe_load(path.read_text())["expect"]:
            for kind in ("event", "field", "feed"):
                if kind in assertion:
                    target = assertion[kind]
                    if isinstance(target, str):
                        scenes.add(f"scene:{name}:{target}")
    # Component spelling is a reference-data check against the official name
    # clauses, the profile declarations, and generated runtime component names.
    published = json.loads(SOURCE_INVENTORY.read_text())
    profile_config = yaml.safe_load(REGISTER.with_name("profiles.yaml").read_text())
    full_profile = profile_config["profiles"]["Full"]
    node_components = set(re.findall(
        r'\{"[^"]+", \{"([^"]+)",',
        (REPO / "runtime/validate/node_component_table.gen.inc").read_text(),
    ))
    components = {f"reference:component:{clause}:{name}"
                  for clause, name in published["component_names"].items()
                  if name in full_profile and name in node_components}

    # Compare the component levels extracted from the annexes to the actual
    # generated definitions used by ProfileFit. Full has a separate 4.0 table.
    from scripts.gen_profile_tables import profile_line
    runtime_tables = REPO / "runtime/validate"
    shared_profiles = set((runtime_tables / "profile_defs.gen.inc").read_text().splitlines())
    full40 = (runtime_tables / "profile_full_4_0.gen.inc").read_text().splitlines()
    node_inclusions = profile_config.get("node_inclusions", {})
    profiles = {f"reference:profile:{name}"
                for name, levels in published["profiles"].items() if name != "Full"
                and profile_line(name, levels, node_inclusions.get(name, ())) + "," in shared_profiles}
    if profile_line("Full", published["profiles"]["Full"], ()) in full40:
        profiles.add("reference:profile:Full")
    return rules | native | scenes | components | profiles


def audit_errors(rows: list[dict], candidates: set[str], references: set[str],
                 findings: dict[str, dict], evidence: set[str]) -> list[str]:
    errors = []
    seen = set()
    for row in rows:
        ident = row.get("id", "")
        source = row.get("source", "")
        status = row.get("status")
        if not re.fullmatch(r"[a-z][a-z0-9-]*", ident) or ident in seen:
            errors.append(f"invalid or duplicate obligation id {ident!r}")
        seen.add(ident)
        # A sentence hash attaches to a legacy candidate. Table and prose
        # locators use a clause or annex section followed by a named item.
        if "@" in source:
            valid_source = source in candidates
        else:
            locator, _, item = source.partition("/")
            annex = locator.partition(".")[0]
            valid_source = bool(item) and (
                locator in references or
                (annex in ANNEXES and re.fullmatch(r"[A-Z](?:\.\d+)+", locator))
            )
        if not valid_source:
            errors.append(f"{ident}: unknown source locator {source!r}")
        legacy = row.get("legacy", [])
        if not isinstance(legacy, list):
            errors.append(f"{ident}: legacy sentences must be a list")
        else:
            for candidate in legacy:
                if not isinstance(candidate, str) or candidate not in candidates:
                    errors.append(f"{ident}: unknown legacy sentence {candidate!r}")
        if status not in DISPOSITIONS or row.get("surface") not in SURFACES:
            errors.append(f"{ident}: invalid disposition or surface")
        if not row.get("summary"):
            errors.append(f"{ident}: missing summary")
        tests = row.get("evidence", [])
        if status == "verified" and not tests:
            errors.append(f"{ident}: verified obligation needs test evidence")
        if status != "verified" and not row.get("remaining"):
            errors.append(f"{ident}: explain the disposition in remaining")
        for test in tests:
            if test not in evidence:
                errors.append(f"{ident}: unknown test evidence {test!r}")
        finding = row.get("finding")
        if finding and finding not in findings:
            errors.append(f"{ident}: unknown finding {finding!r}")
        if status == "deviation" and findings.get(finding, {}).get("kind") != "deviation":
            errors.append(f"{ident}: deviation needs a deviation finding")
    return errors


def reviewed_sources(inventory: dict, reviews: dict) -> tuple[set[str], list[str]]:
    expected = {source["scope"]: source["sha256"] for source in inventory["sources"] if source["scope"]}
    reviewed = set()
    errors = []
    for scope, review in reviews.items():
        if scope not in expected or review.get("sha256") != expected[scope] or not review.get("summary"):
            errors.append(f"source {scope!r}: missing review summary or mismatched source hash")
        else:
            reviewed.add(scope)
    return set(expected) - reviewed, errors


def sdk_closure_queue(rows: list[dict], baseline: list[dict]) -> dict[str, list[str]]:
    """Reconcile original duties and identify what still prevents SDK closure."""
    original = {row["id"]: row for row in baseline}
    current = {row["id"]: row for row in rows}
    queues: dict[str, list[str]] = {"baseline": [], "ownership": [], "SDK work": []}
    for ident, before in original.items():
        after = current.get(ident)
        if after is None:
            queues["baseline"].append(f"{ident}: original obligation missing")
        elif (after["source"] != before["source"] or
              not set(before.get("legacy", [])) <= set(after.get("legacy", []))):
            queues["baseline"].append(f"{ident}: original source or legacy locator lost")

    for ident, row in current.items():
        status = row["status"]
        split = row.get("split_from")
        if split is not None and (ident in original or not isinstance(split, str) or
                                  split not in original or row["source"] != original[split]["source"]):
            queues["baseline"].append(f"{ident}: a split must retain the source of its original obligation")
        approved = SDK_APPROVED_DEVIATIONS.get(ident)
        if approved and (status != "deviation" or row.get("finding") != approved):
            queues["baseline"].append(f"{ident}: approved compatibility deviation must remain linked to {approved}")
            continue
        if status == "deviation":
            if not approved:
                queues["SDK work"].append(f"{ident}: deviation lacks an approved SDK exception")
            continue

        decision = row.get("sdk")
        if decision is not None:
            disposition = decision.get("disposition") if isinstance(decision, dict) else None
            if disposition not in ("sdk", "host", "optional", "external"):
                queues["ownership"].append(f"{ident}: invalid SDK applicability decision")
                continue
            if disposition != "sdk":
                if not all(isinstance(decision.get(key), str) and decision[key].strip()
                           for key in ("owner", "configuration", "acceptance")):
                    queues["ownership"].append(f"{ident}: SDK disposition needs owner, configuration, and acceptance")
                continue
        elif status == "verified" or (status == "informative" and
                                     original.get(ident, {}).get("status") == "informative"):
            continue
        elif row["surface"] not in ("document", "runtime") or status in ("external", "informative"):
            queues["ownership"].append(f"{ident}: SDK applicability has not been reviewed")
            continue

        if status != "verified":
            queues["SDK work"].append(f"{ident}: {status}")
    return queues


def audit_sdk_closure(rows: list[dict], verbose: bool) -> int:
    loaded = subprocess.run(["git", "show", f"{SDK_BASELINE}:docs/conformance/obligations.yaml"],
                            cwd=REPO, capture_output=True, text=True)
    if loaded.returncode:
        print(f"Unable to read SDK baseline {SDK_BASELINE}: {loaded.stderr.strip()}", file=sys.stderr)
        return 1
    baseline = yaml.safe_load(loaded.stdout)
    queues = sdk_closure_queue(rows, baseline)
    print(f"SDK closure against {SDK_BASELINE[:8]} ({len(baseline)} baseline obligations): " +
          ", ".join(f"{len(entries)} {name}" for name, entries in queues.items()))
    if verbose:
        for name, entries in queues.items():
            for entry in entries:
                print(f"{name}: {entry}")
    return int(any(queues.values()))


def cmd_audit(args) -> int:
    rows = yaml.safe_load(OBLIGATIONS.read_text())
    register = json.loads(REGISTER.read_text())["clauses"]
    candidates = [f"{clause}@{digest}" for clause, hashes in register.items() for digest in hashes]
    findings = {row["id"]: row for row in yaml.safe_load(FINDINGS.read_text())}
    inventory = json.loads(SOURCE_INVENTORY.read_text())
    unreviewed, errors = reviewed_sources(inventory, yaml.safe_load(REVIEWS.read_text()))
    references = set(json.loads(CLAUSES.read_text()))
    references.update(source["scope"] for source in inventory["sources"] if source["scope"])
    errors += audit_errors(rows, set(candidates), references,
                           findings, audit_evidence())
    for error in errors:
        print(f"error: {error}", file=sys.stderr)
    if errors:
        return 1

    mapped = {source for row in rows for source in (row["source"], *row.get("legacy", []))}
    remaining = [source for source in candidates if source not in mapped]
    counts = collections.Counter(row["status"] for row in rows)
    print(f"Obligation audit: {len(rows)} records; " +
          ", ".join(f"{counts[status]} {status}" for status in DISPOSITIONS))
    print(f"Legacy sentence candidates: {len(candidates) - len(remaining)} linked, "
          f"{len(remaining)} unmapped of {len(candidates)}")
    print(f"Official sources awaiting full review: {len(unreviewed)} chapters and annexes")
    if remaining or unreviewed:
        print("Inventory in progress; counts describe reviewed records only.")
    if args.spec:
        recounted = count(Path(args.spec))
        changed = sorted((clause for clause in register.keys() | recounted.keys()
                          if register.get(clause) != recounted.get(clause)), key=key)
        print(f"Source recount: {sum(map(len, recounted.values()))} sentence candidates "
              f"in {len(recounted)} clauses")
        print("Clauses differing from the historical count: " + (", ".join(changed) or "none"))
    if args.unmapped:
        print("\n".join(remaining))
    sdk_closure = getattr(args, "sdk_closure", False)
    if (getattr(args, "complete", False) or sdk_closure) and (remaining or unreviewed):
        print("Full prose review is incomplete.", file=sys.stderr)
        return 1
    return audit_sdk_closure(rows, getattr(args, "verbose_sdk", False)) if sdk_closure else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    c = sub.add_parser("count")
    c.add_argument("--spec", required=True, help="the standard's Part01 folder (Markdown)")
    c.set_defaults(fn=cmd_count)
    r = sub.add_parser("report")
    r.add_argument("-v", "--verbose", action="store_true")
    r.set_defaults(fn=cmd_report)
    audit = sub.add_parser("audit")
    audit.add_argument("--spec", help="compare an optional local Part01 Markdown copy")
    audit.add_argument("--complete", action="store_true", help="require all sources and legacy candidates to be reviewed")
    audit.add_argument("--unmapped", action="store_true", help="list unlinked legacy sentence hashes")
    audit.add_argument("--sdk-closure", action="store_true", help="also require full SDK closure against the pinned baseline")
    audit.add_argument("--verbose-sdk", action="store_true", help="list outstanding obligation IDs in the SDK audit")
    audit.set_defaults(fn=cmd_audit)
    args = ap.parse_args()
    return args.fn(args)


if __name__ == "__main__":
    sys.exit(main())

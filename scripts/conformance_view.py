#!/usr/bin/env python3
"""Conformance view generator — the single zoom-out for X3D SDK conformance.

Joins CODE FACTS (auto-derived, cannot rot) with JUDGMENTS (authored in
docs/conformance/findings.yaml) into one machine model (docs/conformance/model.json)
and the node reference (docs/wiki/reference/nodes/: one page per component and per
node), the status page (docs/wiki/reference/conformance-status.md), the errata page
(docs/wiki/reference/errata.md) and the spec model rules
(docs/wiki/reference/spec-models/rules.md).

  facts    : node exists?  extracts?  has a System wired?  component/level/profile?
             -> derived from generated_cpp_bindings + X3DInterfaceRegistry + runtime/
  fields   : type, access, default, range, since
             -> the 4.1 UOM with the errata.py overlays applied (as the bindings)
  evidence : which scenes cover a node and which fields they assert
             -> tests/scenes/*.yaml
  judgments: behaves per ISO prose?  severity?  status?  clause?  kind?  fields?
             -> docs/conformance/findings.yaml and docs/conformance/findings/*.yaml

Design: x3d-cpp@db23737:docs/superpowers/specs/2026-06-19-conformance-view-design.md

The outputs are not committed: every wiki build renders them first
(scripts/mkdocs_hooks.py), so parallel branches never conflict over them.

CLI:
  conformance_view.py generate           write model.json, the node reference, the status page,
                                         the errata page and the spec model rules
  conformance_view.py check              gate: validate findings + render every output in memory (CI)
"""
from __future__ import annotations

import argparse
import json
import pathlib
import re
import sys
import xml.etree.ElementTree as ET
from dataclasses import dataclass
from typing import Optional

import yaml

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
from scripts.findings_register import load_findings  # noqa: E402

BEHAVIORAL_INTERFACES = {
    "X3DInterpolatorNode",
    "X3DTimeDependentNode",
    "X3DSensorNode",
    "X3DPointingDeviceSensorNode",
    "X3DDragSensorNode",
    "X3DKeyDeviceSensorNode",
    "X3DNetworkSensorNode",
    "X3DEnvironmentalSensorNode",
    "X3DScriptNode",
    "X3DBindableNode",
    "X3DFollowerNode",
    "X3DSequencerNode",
    "X3DTriggerNode",
}

# Abstract interfaces whose registered System attaches to every implementer
# (so a concrete dynamic_cast is never emitted per node). Keep this tiny and
# justified — most systems cast to concrete types or instantiate System<Concrete>.
WIRED_BY_ABSTRACT = {
    "X3DBindableNode",  # BindingSystem services all bindables (Viewpoint/Background/Fog/NavInfo/...)
}

# Behavioral nodes that implement NO behavioral abstract interface (they are
# X3DChildNode) but DO have event-driven semantics — so the "behaves" axis applies.
# EaseInEaseOut: §19.4.4 fraction modifier. Boolean{Filter,Toggle}: §30 event utilities.
# DISEntityManager: §28.4.2 adds and removes entities from network traffic.
BEHAVIORAL_NODES = {"EaseInEaseOut", "BooleanFilter", "BooleanToggle", "DISEntityManager"}

SEVERITIES = {"critical", "major", "minor", "low"}
STATUSES = {"open", "deferred", "fixed", "closed"}
OPEN_STATUSES = {"open", "deferred"}
DONE_STATUSES = {"fixed", "closed"}
# Optional per-finding override of the derived "behaves" axis. Missing System
# detection is inconclusive; an open finding may assert inertness explicitly.
BEHAVES_OVERRIDES = {"inert"}
SEVERITY_ORDER = {"critical": 0, "major": 1, "minor": 2, "low": 3}
# Optional finding kind. Absent = a gap in the runtime. `deviation` = the runtime
# departs from the standard on purpose; `interpretation` = the standard is silent
# or ambiguous and the runtime picks a reading; `uom` = the UOM and the standard
# text disagree (open until a side is chosen or an errata.py overlay applies).
KINDS = {"deviation", "interpretation", "uom"}

GLYPH = {
    "yes": "✓",
    "partial": "◑",
    "no": "✗",
    "inert": "✗",
    "unverified": "?",
    "n/a": "—",
}


@dataclass
class NodeFact:
    name: str
    component: Optional[str]
    level: Optional[int]
    abstract: bool


# Code-fact extractors (pure functions, fixture-tested)
def parse_node_header(name: str, text: str) -> NodeFact:
    comp = re.search(r'componentName\(\)\s*\{\s*return\s*"([^"]+)"', text)
    lvl = re.search(r"componentLevel\(\)\s*\{\s*return\s*(\d+)", text)
    return NodeFact(
        name=name,
        component=comp.group(1) if comp else None,
        level=int(lvl.group(1)) if lvl else None,
        abstract=comp is None,  # abstract base types carry no componentName()
    )


def parse_registry_table(text: str) -> dict[str, set[str]]:
    """Parse `{"Name", {InterfaceId::A, InterfaceId::B}}` rows -> {name: {ifaces}}."""
    table: dict[str, set[str]] = {}
    for m in re.finditer(r'\{"([A-Za-z0-9_]+)",\s*\{([^}]*)\}\}', text):
        ifaces = set(re.findall(r"InterfaceId::([A-Za-z0-9_]+)", m.group(2)))
        table[m.group(1)] = ifaces
    return table


def is_behavioral(ifaces) -> bool:
    return bool(set(ifaces) & BEHAVIORAL_INTERFACES)


def detect_system_targets(text: str, is_system_file: bool = False) -> set[str]:
    """Node types wired by a System.

    Always: concrete `dynamic_cast<[const] Concrete *>` targets + `System<Concrete>`
    template instantiations. In *System files only*, also `== "NodeName"` string
    compares (e.g. ViewDependentSystem wires via nodeTypeName() equality) — scoped
    to System files so codec/reader string compares don't masquerade as wiring.
    """
    # Node types may be written qualified (x3d::nodes::Foo) or via a per-file
    # alias (xn::Foo) after the ADR-0039 namespace split, or bare where a
    # `using namespace` is in scope. Tolerate an optional namespace prefix and
    # capture the final identifier.
    targets: set[str] = set()
    for m in re.finditer(r"dynamic_cast<\s*(?:const\s+)?(?:[A-Za-z0-9_]+::)*([A-Za-z0-9_]+)\s*(?:const\s*)?\*>", text):
        targets.add(m.group(1))
    for m in re.finditer(r"[A-Za-z0-9_]*System<\s*(?:[A-Za-z0-9_]+::)*([A-Za-z0-9_]+)", text):
        targets.add(m.group(1))
    if is_system_file:
        for m in re.finditer(r'==\s*"([A-Z][A-Za-z0-9]+)"', text):
            targets.add(m.group(1))
    targets.discard("NodeT")  # template parameter, not a concrete node
    return targets


def parse_recognized_geometry(text: str) -> set[str]:
    """The extractable geometry set from MeshBuilder::recognizedGeometryType()."""
    m = re.search(r"recognizedGeometryType\([^)]*\)\s*\{(.*?)\}", text, re.S)
    body = m.group(1) if m else ""
    return set(re.findall(r't ?== ?"([A-Za-z0-9]+)"', body))


# Findings (judgments) — schema validation
# Keys a finding may carry (findings.yaml header); any other key would be
# dropped silently from every generated view.
FINDING_KEYS = {"id", "interfaces", "nodes", "component", "clause", "severity",
                "status", "commit", "summary", "note", "behaves", "kind", "fields"}


def validate_finding(f: dict) -> list[str]:
    errs = []
    unknown = sorted(set(f) - FINDING_KEYS)
    if unknown:
        errs.append(f"unknown key(s) {unknown} (want {sorted(FINDING_KEYS)})")
    for req in ("id", "summary"):
        if not f.get(req):
            errs.append(f"missing '{req}'")
    if f.get("severity") not in SEVERITIES:
        errs.append(f"bad severity {f.get('severity')!r} (want {sorted(SEVERITIES)})")
    if f.get("status") not in STATUSES:
        errs.append(f"bad status {f.get('status')!r} (want {sorted(STATUSES)})")
    if not f.get("nodes") and not f.get("interfaces"):
        errs.append("must tag at least one node or interface")
    bo = f.get("behaves")
    if bo is not None and bo not in BEHAVES_OVERRIDES:
        errs.append(f"bad behaves override {bo!r} (want {sorted(BEHAVES_OVERRIDES)})")
    kind = f.get("kind")
    if kind is not None and kind not in KINDS:
        errs.append(f"bad kind {kind!r} (want {sorted(KINDS)})")
    fields = f.get("fields")
    if fields is not None:
        if not isinstance(fields, list) or not all(
                isinstance(x, str) and x.count(".") == 1 for x in fields):
            errs.append("fields must be a list of 'Node.field' strings")
        else:
            outside = sorted(x for x in fields if x.split(".")[0] not in (f.get("nodes") or []))
            if outside:
                errs.append(f"fields name nodes the finding does not tag: {outside}")
    return errs


def field_reference_errors(findings: list[dict], node_fields: dict[str, set[str]]) -> dict[str, list[str]]:
    """`fields` entries that name no field of that node in the bindings model."""
    errors: dict[str, list[str]] = {}
    for f in findings:
        for ref in f.get("fields") or []:
            if not isinstance(ref, str) or ref.count(".") != 1:
                continue  # reported by validate_finding
            node, field = ref.split(".")
            if field not in node_fields.get(node, set()):
                errors.setdefault(f.get("id", "?"), []).append(
                    f"fields: {ref} is not a field of {node}")
    return errors


def findings_schema_errors(findings: list[dict]) -> dict[str, list[str]]:
    """Schema errors per finding (keyed by id, or #index), including ids that
    repeat an earlier finding's id."""
    errors: dict[str, list[str]] = {}
    seen_ids: set[str] = set()
    for i, f in enumerate(findings):
        errs = validate_finding(f)
        fid = f.get("id")
        if fid and fid in seen_ids:
            errs.append(f"duplicate id {fid!r} (ids are stable keys)")
        if fid:
            seen_ids.add(fid)
        if errs:
            key = fid or f"#{i}"
            if key in errors:
                key = f"{key}#{i}"
            errors[key] = errs
    return errors


# Join / classification
def classify_behaves(behavioral: bool, wired: bool, findings: list[dict],
                     scenes: int = 0) -> str:
    if not behavioral:
        return "n/a"
    open_f = [f for f in findings if f.get("status") in OPEN_STATUSES and is_gap(f)]
    # An OPEN finding may explicitly assert the node renders nothing. That is
    # authoritative even if the System heuristic detects a possible target.
    if any(f.get("behaves") == "inert" for f in open_f):
        return "inert"
    if wired and open_f:
        return "partial"
    # No open finding is not proof on its own; a wired node whose spec-derived
    # scene assertions pass in CI is.
    return "yes" if wired and scenes else "unverified"


def is_gap(finding: dict) -> bool:
    """A finding without a `kind` records missing behaviour; a deviation,
    interpretation or UOM disagreement records a decided reading."""
    return finding.get("kind") not in KINDS


def classify_support(behaves: str, findings: list[dict]) -> str:
    """Every node: `gaps` with an open or deferred gap finding, `inert` when one says
    the node does nothing, `interpreted` when its only open findings are a deviation,
    interpretation or UOM disagreement, else `no-known-gaps`. Not a conformance
    claim: a field no finding names may still be unread."""
    if behaves == "inert":
        return "inert"
    open_f = [f for f in findings if f.get("status") in OPEN_STATUSES]
    if any(is_gap(f) for f in open_f):
        return "gaps"
    if open_f:
        return "interpreted"
    return "no-known-gaps"


def node_profiles(component: Optional[str], level: Optional[int], profiles: dict,
                  node: str = "", inclusions: Optional[dict] = None) -> list[str]:
    if not component:
        return []
    lvl = level or 1
    # A profile dict may use "*" as a wildcard (Full includes every component).
    out = [p for p, comps in profiles.items()
           if comps.get(component, comps.get("*", 0)) >= lvl or
           node in (inclusions or {}).get(p, [])]
    return sorted(out, key=lambda p: list(profiles).index(p))


def findings_for(node: NodeFact, ifaces: set[str], findings: list[dict]) -> list[dict]:
    out = []
    for f in findings:
        fnodes = f.get("nodes") or []
        fifaces = set(f.get("interfaces") or [])
        if node.name in fnodes or (not fnodes and (fifaces & ifaces)):
            out.append(f)
    return out


def unresolved_findings(findings: list[dict], nodes: dict[str, NodeFact],
                        all_ifaces: Optional[set[str]] = None) -> list[dict]:
    all_ifaces = all_ifaces or set()
    out = []
    for f in findings:
        fnodes = set(f.get("nodes") or [])
        fifaces = set(f.get("interfaces") or [])
        if (fnodes & nodes.keys()) or (fifaces & all_ifaces):
            continue
        out.append(f)
    return out


# Scene-suite evidence (tests/scenes/)
# Attributes, not fields: never listed on a node page.
NON_FIELDS = {"DEF", "USE", "IS", "class", "id", "style"}


def is_field(field) -> bool:
    """Whether a UOM entry is an X3D field. `style` is one on the font style
    nodes, which declare it with a vocabulary; elsewhere it is the CSS attribute."""
    name = field.x3d_name or field.name
    return name not in NON_FIELDS or (name == "style" and bool(field.simple_type))


def scene_field_refs(doc: dict) -> set[str]:
    """`DEF.field` references a scene's expectations and inputs read or write."""
    refs: set[str] = set()
    for exp in doc.get("expect") or []:
        if not isinstance(exp, dict):
            continue
        for key in ("field", "event"):
            if isinstance(exp.get(key), str):
                refs.add(exp[key])
        if isinstance(exp.get("order"), list):
            refs |= {r for r in exp["order"] if isinstance(r, str)}
    for inp in doc.get("inputs") or []:
        if isinstance(inp, dict) and isinstance(inp.get("send"), str):
            refs.add(inp["send"])
    return {r for r in refs if r.count(".") == 1}


def field_of(ref_field: str, fields: set[str]) -> Optional[str]:
    """Map an event name (set_x, x_changed) to the field it addresses."""
    if ref_field in fields:
        return ref_field
    for name in (ref_field[4:] if ref_field.startswith("set_") else None,
                 ref_field[:-8] if ref_field.endswith("_changed") else None):
        if name and name in fields:
            return name
    return None


def scene_coverage(repo: pathlib.Path, node_fields: dict[str, set[str]]) -> dict[str, dict]:
    """Per node: the scenes that cover it and, per field, the scenes asserting it.

    Read straight from the expectation files: `covers` names the nodes, and a
    `DEF.field` reference resolves through the scene's DEF to a node type."""
    out: dict[str, dict] = {}
    scenes = repo / "tests" / "scenes"
    for spec in sorted(scenes.rglob("*.yaml")):
        scene = spec.with_suffix(".x3d")
        if not scene.exists():
            continue
        doc = yaml.safe_load(spec.read_text()) or {}
        if not isinstance(doc, dict):
            continue
        name = spec.relative_to(scenes).with_suffix("").as_posix()
        entry = {"name": name, "title": str(doc.get("title", ""))}
        for node in doc.get("covers") or []:
            out.setdefault(node, {"scenes": [], "fields": {}})["scenes"].append(entry)
        defs: dict[str, str] = {}
        try:
            for el in ET.parse(scene).getroot().iter():
                if "DEF" in el.attrib:
                    defs[el.attrib["DEF"]] = el.tag
        except ET.ParseError:
            continue  # scene_suite.py lint reports malformed scenes
        for ref in scene_field_refs(doc):
            def_name, ref_field = ref.split(".")
            node = defs.get(def_name)
            field = field_of(ref_field, node_fields.get(node, set())) if node else None
            if field is None:
                continue
            fields = out.setdefault(node, {"scenes": [], "fields": {}})["fields"]
            if name not in fields.setdefault(field, []):
                fields[field].append(name)
    return out


def spec_model_coverage(repo: pathlib.Path, node_fields: dict[str, set[str]]) -> dict[str, dict[str, list[str]]]:
    """Per node: the fields a spec model decides, each with the models' names.

    Read from the `covers` declarations under tests/spec_models/: a field is
    listed when a model predicts its events or its effect from the clause and
    the prediction is compared on every run of scripts/spec_oracle.py."""
    if not (repo / "tests" / "spec_models" / "__init__.py").exists():
        return {}
    if str(repo) not in sys.path:
        sys.path.insert(0, str(repo))
    from tests import spec_models
    out: dict[str, dict[str, list[str]]] = {}
    for node, names in spec_models.field_coverage().items():
        for fname, models in names.items():
            field = field_of(fname, node_fields.get(node, set()))
            if field is None:
                continue  # tests/test_spec_models.py rejects a name no node has
            known = out.setdefault(node, {}).setdefault(field, [])
            known.extend(m for m in models if m not in known)
    return {node: {f: sorted(models) for f, models in sorted(fields.items())}
            for node, fields in sorted(out.items())}


# Field data (the 4.1 UOM with the errata.py overlays, as the bindings see it)
UOM_VERSION = "4.1"


def load_uom_model(repo: pathlib.Path):
    """Parse the vendored UOM and apply the errata overlays exactly as
    `x3d-cpp-gen` does. Returns (nodes, applied_additions, applied_errata)."""
    from x3d_cpp_gen.conformance.errata import (apply_component_levels_model, apply_errata_model,
                                                 apply_field_additions_model,
                                                 apply_texture3d_inheritance_model)
    from x3d_cpp_gen.fieldtypes import FIELD_TYPE_MAPPING, XS_TYPES
    from x3d_cpp_gen.parser import parse_x3d_model
    uom = repo / "src" / "x3d_cpp_gen" / "data" / f"X3dUnifiedObjectModel-{UOM_VERSION}.xml"
    nodes, _ = parse_x3d_model(str(uom), FIELD_TYPE_MAPPING, XS_TYPES)
    additions = apply_field_additions_model(UOM_VERSION, nodes)
    errata = apply_errata_model(UOM_VERSION, nodes)
    apply_component_levels_model(UOM_VERSION, nodes)
    apply_texture3d_inheritance_model(UOM_VERSION, nodes)
    return nodes, additions, errata


# Model builder
def _read(p: pathlib.Path) -> str:
    return p.read_text(errors="ignore")


def node_components(repo: pathlib.Path) -> dict[str, str]:
    """Concrete node -> component, from the generated headers and the UOM alone
    (no x3d_cpp_gen import, so plain-python callers such as CTest can use it)."""
    bindings = repo / "generated_cpp_bindings"
    uom = repo / "src" / "x3d_cpp_gen" / "data" / f"X3dUnifiedObjectModel-{UOM_VERSION}.xml"
    concrete = {e.attrib["name"] for e in ET.parse(uom).findall(".//ConcreteNodes/ConcreteNode")}
    out = {}
    for hpp in sorted([*(bindings / "x3d" / "nodes").glob("*.hpp"),
                       *(bindings / "x3d" / "core").glob("*.hpp")]):
        if hpp.stem in concrete:
            out[hpp.stem] = parse_node_header(hpp.stem, _read(hpp)).component
    return out


def build_model(repo: pathlib.Path) -> dict:
    bindings = repo / "generated_cpp_bindings"
    conf_dir = repo / "docs" / "conformance"
    uom = repo / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"
    concrete_names = {
        element.attrib["name"]
        for element in ET.parse(uom).findall(".//ConcreteNodes/ConcreteNode")
    }

    # 1. nodes (exists) + concrete/abstract
    # Generated headers moved under x3d/{core,nodes}/ (ADR-0039 namespace split);
    # the prior flat glob saw both node and foundation headers, so glob both subdirs
    # to preserve the same file set.
    nodes: dict[str, NodeFact] = {}
    gen_headers = sorted([*(bindings / "x3d" / "nodes").glob("*.hpp"),
                          *(bindings / "x3d" / "core").glob("*.hpp")])
    for hpp in gen_headers:
        name = hpp.stem
        nodes[name] = parse_node_header(name, _read(hpp))

    # 2. registry: node -> interfaces
    registry = parse_registry_table(
        _read(bindings / "x3d" / "nodes" / "X3DInterfaceRegistry.cpp"))
    all_ifaces = set().union(*registry.values()) if registry else set()

    # 3. System wiring (concrete + abstract-expansion)
    targets: set[str] = set()
    # Headers and .cpp files: the standard-runtime attach* wiring lives in
    # runtime/events/X3DSceneBridge.cpp.
    sources = [*(repo / "runtime").rglob("*.hpp"), *(repo / "runtime").rglob("*.cpp")]
    for hpp in sources:
        path = hpp.as_posix()
        # The "behaves" axis is about behavioral event Systems (events/scene/script).
        # runtime/extract/, runtime/geometry/ and the *Extract files in runtime/events/
        # are the "extracts" axis. Files such as MaterialSystem and SceneExtractor wire
        # rendering, not behavior, so they don't count here.
        # runtime/import/ builds documents from foreign models; its casts are
        # authoring, not wiring.
        if any(part in path for part in ("/tests/", "/extract/", "/geometry/", "/import/")) \
                or hpp.stem.endswith("Extract"):
            continue
        is_sys = "system" in hpp.name.lower()
        targets |= detect_system_targets(_read(hpp), is_system_file=is_sys)
    # Restrict to real node types (drops non-node string-compare noise from the
    # System-file scan). This is a heuristic — a behavioral node string-matched
    # in a System file for a non-wiring reason could read as wired; an open finding
    # corrects it to ◑, and wired_detected is emitted for audit.
    wired = {t for t in targets if t in registry}
    for abstract in WIRED_BY_ABSTRACT:
        wired |= {n for n, ifs in registry.items() if abstract in ifs}

    # 4. extraction
    mesh_builder_stem = repo / "runtime" / "geometry" / "MeshBuilder"
    mesh_builder_text = "\n".join(
        _read(path)
        for suffix in (".hpp", ".cpp")
        if (path := mesh_builder_stem.with_suffix(suffix)).exists()
    )
    handled_geom = parse_recognized_geometry(mesh_builder_text)

    # 5/6. findings + profiles + fields + scenes
    findings = load_findings(conf_dir / "findings.yaml")
    finding_errors = findings_schema_errors(findings)
    uom_nodes, _, _ = load_uom_model(repo)
    node_fields = {name: {f.x3d_name or f.name for f in n.fields if is_field(f)}
                   for name, n in uom_nodes.items() if not n.is_abstract}
    for fid, errs in field_reference_errors(findings, node_fields).items():
        finding_errors.setdefault(fid, []).extend(errs)
    coverage = scene_coverage(repo, node_fields)
    modelled = spec_model_coverage(repo, node_fields)
    profiles_doc = yaml.safe_load(_read(conf_dir / "profiles.yaml")) if (conf_dir / "profiles.yaml").exists() else {}
    profiles = profiles_doc.get("profiles", {}) if isinstance(profiles_doc, dict) else {}

    # 7. per-node join (the UOM's concrete nodes only)
    components: dict[str, dict] = {}
    for name, nf in nodes.items():
        if name not in concrete_names:
            continue
        ifaces = registry.get(name, set())
        behavioral = is_behavioral(ifaces) or name in BEHAVIORAL_NODES
        geometry = "X3DGeometryNode" in ifaces
        node_findings = findings_for(nf, ifaces, findings)
        cov = coverage.get(name, {"scenes": [], "fields": {}})
        extracts = ("n/a" if not geometry else ("yes" if name in handled_geom else "no"))
        behaves = classify_behaves(behavioral, name in wired, node_findings,
                                   len(cov["scenes"]))
        comp = components.setdefault(nf.component, {
            "name": nf.component, "nodes": [], "levels": set(),
            "profiles": [], "findings": [],
        })
        comp["levels"].add(nf.level or 1)
        comp["nodes"].append({
            "name": name, "level": nf.level, "exists": True,
            "extracts": extracts, "behaves": behaves,
            "behavioral": behavioral, "geometry": geometry,
            "interfaces": sorted(ifaces),
            "profiles": node_profiles(nf.component, nf.level, profiles, name,
                                      profiles_doc.get("node_inclusions", {})),
            "clause": _finding_clause(node_findings),
            "findings": sorted({f["id"] for f in node_findings if f.get("id")}),
            "support": classify_support(behaves, node_findings),
            "field_count": len(node_fields.get(name, ())),
            "scenes": [sc["name"] for sc in cov["scenes"]],
            "field_scenes": {k: sorted(v) for k, v in sorted(cov["fields"].items())},
            "field_models": modelled.get(name, {}),
        })

    # 8. attribute findings to components + finalize
    for f in findings:
        for comp_name in _finding_components(f, nodes, registry):
            if comp_name in components:
                components[comp_name]["findings"].append(f.get("id"))
    for comp in components.values():
        comp["levels"] = sorted(comp["levels"])
        comp["nodes"].sort(key=lambda n: n["name"])
        comp["findings"] = sorted(set(filter(None, comp["findings"])))
        comp["profiles"] = sorted(
            {p for n in comp["nodes"] for p in n["profiles"]},
            key=lambda p: list(profiles).index(p) if p in profiles else 99,
        )

    comp_list = sorted(components.values(), key=lambda c: c["name"])

    # 9. summary + integrity
    unresolved = unresolved_findings(findings, nodes, all_ifaces)
    open_by_sev: dict[str, int] = {}
    for f in findings:
        # severity-guarded so a schema-invalid finding can't crash the model before
        # cmd_check/cmd_generate report the schema error cleanly.
        if f.get("status") in OPEN_STATUSES and f.get("severity") in SEVERITIES:
            open_by_sev[f["severity"]] = open_by_sev.get(f["severity"], 0) + 1
    inert = [n["name"] for c in comp_list for n in c["nodes"] if n["behaves"] == "inert"]

    return {
        "meta": {
            "generator": "scripts/conformance_view.py",
            "node_count": sum(len(c["nodes"]) for c in comp_list),
            "wired_detected": sorted(t for t in wired if t in registry),
            "extractable_geometry": sorted(handled_geom),
            "finding_schema_errors": finding_errors,
        },
        "summary": {
            "component_count": len(comp_list),
            "finding_count": len(findings),
            "open_by_severity": open_by_sev,
            "closed_count": sum(1 for f in findings if f.get("status") in DONE_STATUSES),
            "deferred_count": sum(1 for f in findings if f.get("status") == "deferred"),
            "inert_behavioral_nodes": sorted(inert),
        },
        "components": comp_list,
        "findings": findings,
        "unresolved_findings": unresolved,
    }


def _finding_clause(node_findings: list[dict]) -> str:
    cls = [f.get("clause") for f in node_findings if f.get("clause")]
    return "; ".join(dict.fromkeys(cls))


def _finding_components(f: dict, nodes: dict[str, NodeFact], registry: dict) -> set[str]:
    if f.get("component"):
        return {f["component"]}
    comps = set()
    for n in f.get("nodes") or []:
        nf = nodes.get(n)
        if nf and nf.component:
            comps.add(nf.component)
    # Interface tag spreads to all implementers only when no explicit nodes are
    # given (mirrors findings_for); an explicit node list scopes the finding.
    if not f.get("nodes"):
        for iface in f.get("interfaces") or []:
            for n, ifs in registry.items():
                if iface in ifs and (nf := nodes.get(n)) and nf.component:
                    comps.add(nf.component)
    return comps


# Rendering (the node reference under docs/wiki/reference/)
REPO_BLOB = "https://github.com/delta9000/x3d-cpp/blob/main"
NODES_DIR = pathlib.Path("docs") / "wiki" / "reference" / "nodes"
STATUS_PAGE = pathlib.Path("docs") / "wiki" / "reference" / "conformance-status.md"
ERRATA_PAGE = pathlib.Path("docs") / "wiki" / "reference" / "errata.md"
SPEC_RULES_PAGE = pathlib.Path("docs") / "wiki" / "reference" / "spec-models" / "rules.md"
BEHAVES_TEXT = {
    "yes": "Wired, covered by scenes, no open finding",
    "partial": "Wired, with open findings",
    "inert": "Inert (an open finding says so)",
    "unverified": "No scene evidence yet",
    "n/a": "Not an event-driven node",
}
SUPPORT_GLYPH = {"no-known-gaps": "✓", "interpreted": "≈", "gaps": "◑", "inert": "✗"}
SUPPORT_TEXT = {
    "no-known-gaps": "No open finding",
    "interpreted": "Deliberate reading of the standard (see errata)",
    "gaps": "Open findings below",
    "inert": "Inert (an open finding says so)",
}
EXTRACTS_TEXT = {"yes": "Extracted as geometry", "no": "Not extracted", "n/a": "Not a geometry node"}


def _md(text) -> str:
    """Escape text for a Markdown table cell or paragraph."""
    text = " ".join(str(text or "").split())
    return (text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
            .replace("|", "\\|").replace("*", "\\*").replace("_", "\\_"))


def _frontmatter(title: str, summary: str, tags: list[str]) -> list[str]:
    return ["---", f"title: {json.dumps(title)}", f"summary: {json.dumps(summary)}",
            f"tags: [{', '.join(tags)}]", "related: []", "---", ""]


def _generated_note(sources: str) -> str:
    return (f"_Generated by `scripts/conformance_view.py` from {sources}. "
            "Every wiki build regenerates it; do not edit this page._")


def _version(v) -> str:
    return f"{v[0]}.{v[1]}"


def _range(f) -> str:
    lo = f"[{f.min_inclusive}" if f.min_inclusive is not None else (
        f"({f.min_exclusive}" if f.min_exclusive is not None else "")
    hi = f"{f.max_inclusive}]" if f.max_inclusive is not None else (
        f"{f.max_exclusive})" if f.max_exclusive is not None else "")
    if not lo and not hi:
        return ""
    return f"{lo or '(-∞'}, {hi or '∞)'}"


def _default(f) -> str:
    if f.default is None or f.default == "":
        return ""
    return f"`{' '.join(f.default.split())}`" if len(f.default) <= 60 else "`…`"


def _finding_line(f: dict) -> str:
    kind = f" · {f['kind']}" if f.get("kind") else ""
    commit = f" `{f['commit']}`" if f.get("commit") else ""
    clause = f" ({_md(f['clause'])})" if f.get("clause") else ""
    return (f"- **{f['id']}** [{f.get('severity')}/{f.get('status', '?')}{kind}{commit}]"
            f"{clause}: {_md(f.get('summary', ''))}")


def _sorted_findings(findings: list[dict]) -> list[dict]:
    return sorted(findings, key=lambda f: (SEVERITY_ORDER.get(f.get("severity"), 9), f.get("id", "")))


def render_index(model: dict) -> str:
    s = model["summary"]
    nodes = [n for c in model["components"] for n in c["nodes"]]
    covered = sum(1 for n in nodes if n["scenes"])
    fields = sum(n["field_count"] for n in nodes)
    modelled = sum(len(n["field_models"]) for n in nodes)
    in_scenes = sum(len(n["field_scenes"]) for n in nodes)
    either = sum(len(set(n["field_models"]) | set(n["field_scenes"])) for n in nodes)
    L = _frontmatter("Node reference",
                     "Every X3D node: fields, defaults, conformance status, findings, scene and spec model coverage.",
                     ["reference", "conformance", "nodes"])
    L += ["# Node reference", "",
          _generated_note("the X3D 4.1 UOM, `src/x3d_cpp_gen/conformance/errata.py`, "
                          "`docs/conformance/findings.yaml`, `tests/scenes/` and "
                          "`tests/spec_models/`"), "",
          "Each component page lists its nodes; each node page gives the field table "
          "the bindings use, the node's findings, the scenes that test it and the "
          "[spec models](../spec-models/index.md) that check it. "
          "Corrections to the UOM and deliberate departures from the standard are "
          "collected on the [errata](../errata.md) page. The "
          "[conformance status](../conformance-status.md) page lists every known gap.", ""]
    sev = s["open_by_severity"]
    parts = [f"{sev[k]} {k}" for k in sorted(sev, key=lambda k: SEVERITY_ORDER.get(k, 9))]
    L += ["| Measure | Value |", "|---|---|",
          f"| Nodes | {len(nodes)} in {s['component_count']} components |",
          f"| Nodes with a scene | {covered} |",
          f"| Fields | {fields:,} |",
          f"| Fields a spec model decides | {modelled:,} in {sum(1 for n in nodes if n['field_models'])} nodes |",
          f"| Fields a scene reads or sends | {in_scenes:,} |",
          f"| Fields with neither | {fields - either:,} |",
          f"| Open or deferred findings | {', '.join(parts) or 'none'} ({s['deferred_count']} deferred) |",
          f"| Fixed or closed findings | {s['closed_count']} |"]
    if s["inert_behavioral_nodes"]:
        L.append(f"| Inert event-driven nodes | {', '.join(s['inert_behavioral_nodes'])} |")
    L += ["", "## Components", "",
          "| Component | Levels | Nodes | Support | With a scene | Fields in scenes | Fields under a model | Extract | Behaves | Open findings | Profiles |",
          "|---|---|---|---|---|---|---|---|---|---|---|"]
    for c in model["components"]:
        geom = [n for n in c["nodes"] if n["geometry"]]
        beh = [n for n in c["nodes"] if n["behavioral"]]
        extract = (f"{sum(1 for n in geom if n['extracts'] == 'yes')}/{len(geom)}"
                   if geom else "—")
        behaves = _behaves_rollup(beh) if beh else "—"
        opens = _open_findings(c, model)
        gaps = _sev_summary(opens) if opens else "—"
        profs = ", ".join(_abbrev(p) for p in c["profiles"]) or "—"
        with_scene = sum(1 for n in c["nodes"] if n["scenes"])
        support = " ".join(f"{sum(1 for n in c['nodes'] if n['support'] == k)}{g}"
                           for k, g in SUPPORT_GLYPH.items()
                           if any(n["support"] == k for n in c["nodes"]))
        asserted = (f"{sum(len(n['field_scenes']) for n in c['nodes'])}"
                    f"/{sum(n['field_count'] for n in c['nodes'])}")
        under_model = sum(len(n["field_models"]) for n in c["nodes"]) or "—"
        L.append(f"| [{c['name']}]({c['name']}/index.md) | {','.join(map(str, c['levels']))} "
                 f"| {len(c['nodes'])} | {support} | {with_scene} | {asserted} | {under_model} | {extract} "
                 f"| {behaves} | {gaps} | {profs} |")
    L += ["", "## Legend", "", "| Column | Meaning |", "|---|---|",
          "| Support | Every node: ✓ no open finding · ≈ only a deliberate deviation or interpretation is open "
          "· ◑ open or deferred gap findings · ✗ inert. "
          "✓ means no gap is recorded; it does not prove that every field is honoured |",
          "| Fields in scenes | Fields that at least one scene in `tests/scenes/` reads or sends, of all fields. "
          "A default or stored-value check counts, so this shows where scenes look, not that the runtime uses the value |",
          "| Fields under a model | Fields whose events or effect a [spec model](../spec-models/index.md) predicts from the clause; "
          "the prediction is compared in generated cases on every run of the models, each under a named rule. "
          "What a model leaves open is listed with the model |",
          "| Extract | Geometry nodes the extractor turns into meshes, of all geometry nodes |",
          "| Behaves | Event-driven nodes: ✓ wired, covered by scenes and no open finding · "
          "◑ wired with open findings · ? no scene evidence yet · ✗ inert (explicit finding) |",
          "| Open findings | Open and deferred findings by severity |",
          "| Profiles | Inter = Interchange, Iact = Interactive, Imm = Immersive |", ""]
    return "\n".join(L)


def render_component(model: dict, comp: dict) -> str:
    L = _frontmatter(f"{comp['name']} component",
                     f"Nodes of the X3D {comp['name']} component and their conformance status.",
                     ["reference", "conformance", "nodes"])
    L += [f"# {comp['name']} component", "",
          _generated_note("the bindings, findings, scenes and spec models"), "",
          f"Levels {', '.join(map(str, comp['levels']))} · profiles: "
          f"{', '.join(comp['profiles']) or 'none'}. Status columns are explained in the "
          "[node reference](../index.md#legend).", "",
          "| Node | Level | Support | Extract | Behaves | Scenes | Fields in scenes | Fields under a model | Open findings |",
          "|---|---|---|---|---|---|---|---|---|"]
    by_id = {f.get("id"): f for f in model["findings"]}
    for n in comp["nodes"]:
        opens = [i for i in n["findings"] if by_id.get(i, {}).get("status") in OPEN_STATUSES]
        L.append(f"| [{n['name']}]({n['name']}.md) | {n['level'] or ''} "
                 f"| {SUPPORT_GLYPH[n['support']]} "
                 f"| {GLYPH[n['extracts']]} | {GLYPH[n['behaves']]} | {len(n['scenes']) or '—'} "
                 f"| {len(n['field_scenes'])}/{n['field_count']} "
                 f"| {len(n['field_models']) or '—'} "
                 f"| {', '.join(opens) or '—'} |")
    L.append("")
    return "\n".join(L)


def render_node(model: dict, comp: dict, n: dict, uom, floors, additions, errata) -> str:
    name = n["name"]
    by_id = {f.get("id"): f for f in model["findings"]}
    node_findings = [by_id[i] for i in n["findings"] if i in by_id]
    L = _frontmatter(name, f"Fields, status, findings and scene coverage of the X3D {name} node.",
                     ["reference", "nodes", comp["name"].lower(), name.lower()])
    L += [f"# {name}", "", _generated_note("the UOM, errata, findings, scenes and spec models"), ""]
    models = sorted({m for names in n["field_models"].values() for m in names})
    if uom.class_description:
        L += [_md(uom.class_description), ""]
    bases = [b for b in [uom.base_type, *uom.additional_base_types] if b]
    spec = f"[{name}]({uom.specification_url})" if uom.specification_url else "—"
    from x3d_cpp_gen.conformance.errata import component_levels_for
    level_note = "".join(
        f" (the UOM says {c['from']}, see [errata](../../errata.md#component-levels))"
        for c in component_levels_for(UOM_VERSION) if c["node"] == name)
    L += ["| Property | Value |", "|---|---|",
          f"| Component | [{comp['name']}](index.md), level {n['level'] or 1}{level_note} |",
          f"| Since | X3D {_version(floors.node(name))} |",
          f"| Profiles | {', '.join(n['profiles']) or '—'} |",
          f"| Specification | {spec} (4.1 draft) |",
          f"| Inherits | {', '.join(bases) or '—'} |",
          f"| containerField | `{uom.container_field.default}` |" if uom.container_field else
          "| containerField | — |",
          f"| Support | {SUPPORT_GLYPH[n['support']]} {SUPPORT_TEXT[n['support']]} |",
          f"| Extraction | {EXTRACTS_TEXT[n['extracts']]} |",
          f"| Behaviour | {GLYPH[n['behaves']]} {BEHAVES_TEXT[n['behaves']]} |",
          f"| Scenes | {len(n['scenes'])}, touching {len(n['field_scenes'])} of {n['field_count']} fields |",
          (f"| [Spec models](../../spec-models/index.md) | "
           f"{', '.join(f'[{m}](../../spec-models/rules.md#{m.lower()})' for m in models)}, deciding "
           f"{len(n['field_models'])} of {n['field_count']} fields |" if models else
           "| [Spec models](../../spec-models/index.md) | None |"), ""]

    # field notes: overlays and findings that name the field
    notes: dict[str, list[str]] = {}
    for e in errata:
        if e["node"] == name:
            notes.setdefault(e["field"], []).append(
                f"UOM erratum: {e['attr']} `{e['from']}` → `{e['to']}` ([errata](../../errata.md#uom-corrections))")
    for a in additions:
        if a["node"] == name:
            notes.setdefault(a["field"], []).append(
                "Not in the UOM; added from the standard ([errata](../../errata.md#fields-the-uom-omits))")
    for f in node_findings:
        for ref in f.get("fields") or []:
            node, field = ref.split(".")
            if node == name:
                if f.get("status") in OPEN_STATUSES:
                    label = (f.get("kind") or "gap").capitalize()
                    notes.setdefault(field, []).append(f"**{label}:** {f['id']} ({f.get('status')})")
                else:
                    kind = f", {f['kind']}" if f.get("kind") else ""
                    notes.setdefault(field, []).append(f"{f['id']} ({f.get('status')}{kind})")
    L += ["## Fields", "",
          "In scenes counts the scenes that read or send the field. Spec models names "
          "the models that predict the field's events or effect from the clause. Notes "
          "name the errata and findings about it.", "",
          "| Field | Type | Access | Default | Range | Since | In scenes | Spec models | Notes |",
          "|---|---|---|---|---|---|---|---|---|"]
    for fld in sorted(uom.fields, key=lambda f: (f.x3d_name or f.name).lower()):
        fname = fld.x3d_name or fld.name
        if not is_field(fld):
            continue
        scenes = len(n["field_scenes"].get(fname, []))
        L.append(f"| `{fname}` | {fld.type} | {fld.accessType} | {_default(fld)} | {_md(_range(fld))} "
                 f"| {_version(floors.field(name, fname))} | {scenes or '—'} "
                 f"| {', '.join(n['field_models'].get(fname, [])) or '—'} "
                 f"| {'; '.join(notes.get(fname, [])) } |")
    L.append("")

    opens = _sorted_findings([f for f in node_findings if f.get("status") in OPEN_STATUSES])
    done = _sorted_findings([f for f in node_findings if f.get("status") not in OPEN_STATUSES])
    L += ["## Findings", ""]
    if opens:
        for f in opens:
            L.append(_finding_line(f))
            if f.get("note"):
                L.append(f"    - {_md(f['note'])}")
    else:
        L.append("No open or deferred findings.")
    L.append("")
    if done:
        L += [f'??? note "Fixed and closed findings ({len(done)})"', ""]
        L += ["    " + _finding_line(f) for f in done]
        L.append("")

    L += ["## Scenes", ""]
    if n["scenes"]:
        for sc in n["scenes"]:
            L.append(f"- [`{sc}`]({REPO_BLOB}/tests/scenes/{sc}.yaml)")
    else:
        L.append("No scene in `tests/scenes/` covers this node yet.")
    L.append("")
    return "\n".join(L)


def _node_linker(model: dict):
    """Names -> links to their node pages, from a page in docs/wiki/reference/."""
    comp_of = {n["name"]: c["name"] for c in model["components"] for n in c["nodes"]}

    def links(names) -> str:
        return ", ".join(f"[{x}](nodes/{comp_of[x]}/{x}.md)" if x in comp_of else x for x in names)
    return links


def clause_evidence(repo: pathlib.Path) -> list[dict]:
    """The requirements register's clauses with the models and scenes that cite them."""
    if not (repo / "docs" / "conformance" / "requirements.json").exists():
        return []
    from scripts.requirements_register import evidence
    return evidence()


def render_status(model: dict, clauses: list[dict]) -> str:
    """The one-page answer to what is known to be missing and how much is tested."""
    nodes = [n for c in model["components"] for n in c["nodes"]]
    opens = _sorted_findings([f for f in model["findings"] if f.get("status") in OPEN_STATUSES])
    gaps = [f for f in opens if is_gap(f)]
    readings = [f for f in opens if not is_gap(f)]
    deviations = _sorted_findings([f for f in model["findings"] if f.get("kind") == "deviation"])
    node_links = _node_linker(model)

    def tested(n: dict) -> int:
        return len(set(n["field_models"]) | set(n["field_scenes"]))

    def share(part: int, whole: int) -> str:
        return f"{part:,} of {whole:,} ({100 * part / whole:.0f}%)" if whole else "—"

    def finding_table(findings: list[dict], what: str) -> list[str]:
        if not findings:
            return ["None recorded."]
        out = [f"| {what} | Nodes | Clause | Severity | Finding |", "|---|---|---|---|---|"]
        for f in findings:
            where = node_links(f.get("nodes") or f.get("interfaces") or [])
            out.append(f"| {_md(f['summary'])} | {where} | {_md(f.get('clause', ''))} "
                       f"| {f['severity']} | `{f['id']}` |")
        return out

    L = _frontmatter("Conformance status",
                     "What x3d-cpp is known to leave out of the X3D standard, where it departs from it on purpose, and how much of it the tests reach.",
                     ["reference", "conformance"])
    L += ["# Conformance status", "",
          _generated_note("`docs/conformance/`, `tests/scenes/` and `tests/spec_models/`"), "",
          "x3d-cpp aims at the published X3D 4.0 standard (ISO/IEC 19775-1:2023) and the 4.1 "
          "draft. Nobody has certified it. This page lists the gaps that are known and shows how "
          "far the tests reach. A node without a gap here may still have one that nobody has found.", "",
          "## Summary", "", "| Question | Answer |", "|---|---|",
          f"| Known gaps in the runtime | {len(gaps)} |",
          f"| Open questions in the standard | {len(readings)} |",
          f"| Deliberate departures from the standard | {len(deviations)} |",
          f"| Nodes in at least one test scene | {share(sum(1 for n in nodes if n['scenes']), len(nodes))} |",
          f"| Nodes that a spec model checks | {share(sum(1 for n in nodes if n['field_models']), len(nodes))} |",
          f"| Fields that a scene or a spec model uses | {share(sum(map(tested, nodes)), sum(n['field_count'] for n in nodes))} |"]
    if clauses:
        L.append("| Normative sentences (\"shall\") in a clause that a test cites | "
                 + share(sum(c["sentences"] for c in clauses if c["models"] or c["scenes"]),
                         sum(c["sentences"] for c in clauses)) + " |")
    L += ["", "A [scene](scene-suite.md) is a small world with hand-written expectations. A "
          "[spec model](spec-models/index.md) is an executable reading of a clause, compared with the "
          "runtime over random cases, and is the stronger evidence. A cited clause is one that a test "
          "looks at, not one that it covers in full; see the "
          "[requirements register](requirements-register.md).", "",
          "## Known gaps", "", *finding_table(gaps, "What is missing"), "",
          "## Open questions in the standard", "",
          "The standard is silent, ambiguous or contradicts itself here, and the runtime's reading may "
          "change.", "", *finding_table(readings, "Question"), "",
          "## Deliberate departures", "", *finding_table(deviations, "What differs"), "",
          "The [errata page](errata.md) also lists the settled readings and the corrections to the X3D "
          "object model.", "",
          "## Tests by component", "",
          "The three test columns count fields. Untested fields are those that no scene and no spec model "
          "uses, which is where an unknown gap is most likely. Unit tests are not counted.", "",
          "| Component | Nodes | Fields | In spec models | In scenes | Untested | Known gaps |",
          "|---|---|---|---|---|---|---|"]
    for c in model["components"]:
        ns = c["nodes"]
        total = sum(n["field_count"] for n in ns)
        found = sum(1 for f in _open_findings(c, model) if is_gap(f))
        L.append(f"| [{c['name']}](nodes/{c['name']}/index.md) | {len(ns)} | {total} "
                 f"| {sum(len(n['field_models']) for n in ns)} | {sum(len(n['field_scenes']) for n in ns)} "
                 f"| {total - sum(map(tested, ns))} | {found or '—'} |")
    L += ["", "The [node reference](nodes/index.md) breaks this down to each field.", ""]
    return "\n".join(L)


def render_errata(model: dict, erratum_records: list[dict], addition_records: list[dict],
                  level_records: list[dict]) -> str:
    L = _frontmatter("Errata and deviations",
                     "Where the bindings correct the X3D UOM, where the UOM and the standard still disagree, and where the runtime departs from the standard on purpose.",
                     ["reference", "conformance", "errata"])
    L += ["# Errata and deviations", "",
          _generated_note("`src/x3d_cpp_gen/conformance/errata.py` and `docs/conformance/findings.yaml`"), "",
          "| Section | Source | Effect |", "|---|---|---|",
          "| [UOM corrections](#uom-corrections) | `ERRATA` in `errata.py` | The bindings use the corrected attribute |",
          "| [Fields the UOM omits](#fields-the-uom-omits) | `FIELD_ADDITIONS` in `errata.py` | The bindings gain the field |",
          "| [Component levels](#component-levels) | `COMPONENT_LEVELS` in `errata.py` | `componentLevel()`, profile fit and these pages use the standard's level |",
          "| [UOM and standard disagreements](#uom-and-standard-disagreements) | Findings with `kind: uom` | Open: the bindings follow the UOM. Fixed or closed: the summary says which side the bindings follow |",
          "| [Deliberate deviations](#deliberate-deviations) | Findings with `kind: deviation` | The runtime departs from the standard |",
          "| [Interpretations](#interpretations) | Findings with `kind: interpretation` | The standard is silent or ambiguous; the runtime picks a reading |",
          "",
          "Each overlay is guarded by the value it replaces, so it stops applying once "
          "a corrected UOM is vendored.", ""]

    node_links = _node_linker(model)

    L += ["## UOM corrections", "",
          "| Version | Field | Correction | Reason | Upstream |", "|---|---|---|---|---|"]
    for e in erratum_records:
        L.append(f"| {e['version']} | {node_links(e['nodes'])} `{e['field']}` "
                 f"| {e['attr']} `{e['from']}` → `{e['to']}` | {_md(e['reason'])} "
                 f"| {_md(e.get('corrected_in', ''))} |")
    L += ["", "## Fields the UOM omits", "",
          "| Version | Field | Type | Source | Upstream |", "|---|---|---|---|---|"]
    for a in addition_records:
        L.append(f"| {a['version']} | {node_links(a['nodes'])} `{a['field']}` "
                 f"| {a['type']} {a['accessType']} | [{_md(a['source'])}]({a['source_url']}) "
                 f"| {_md(a.get('corrected_in', ''))} |")
    L += ["", "## Component levels", "",
          "| Version | Node | Component | UOM level | Standard level | Source | Upstream |",
          "|---|---|---|---|---|---|---|"]
    for c in level_records:
        L.append(f"| {c['version']} | {node_links([c['node']])} | {c['component']} | {c['from']} "
                 f"| {c['to']} | {_md(c['source'])} | {_md(c.get('corrected_in', ''))} |")

    def finding_table(kind: str) -> list[str]:
        rows = [f for f in model["findings"] if f.get("kind") == kind]
        out = ["| Finding | Status | Nodes | Clause | Summary |", "|---|---|---|---|---|"]
        for f in sorted(rows, key=lambda f: (f.get("status") not in OPEN_STATUSES, f["id"])):
            out.append(f"| {f['id']} | {f.get('status')} | {node_links(f.get('nodes') or [])} "
                       f"| {_md(f.get('clause', ''))} | {_md(f['summary'])} |")
        return out if rows else ["None."]

    L += ["", "## UOM and standard disagreements", "", *finding_table("uom"),
          "", "## Deliberate deviations", "", *finding_table("deviation"),
          "", "## Interpretations", "", *finding_table("interpretation"), ""]
    return "\n".join(L)


def _open_findings(comp: dict, model: dict) -> list[dict]:
    ids = set(comp["findings"])
    return [f for f in model["findings"]
            if f.get("id") in ids and f.get("status") in OPEN_STATUSES]


def _behaves_rollup(beh: list[dict]) -> str:
    bits = []
    for key, glyph in (("yes", "✓"), ("partial", "◑"), ("unverified", "?"), ("inert", "✗")):
        count = sum(1 for n in beh if n["behaves"] == key)
        if count:
            bits.append(f"{count}{glyph}")
    return " ".join(bits) or "—"


def _sev_summary(findings: list[dict]) -> str:
    by = {}
    for f in findings:
        by[f["severity"]] = by.get(f["severity"], 0) + 1
    abbr = {"critical": "crit", "major": "maj", "minor": "min", "low": "low"}
    return ", ".join(f"{by[k]} {abbr[k]}"
                     for k in sorted(by, key=lambda k: SEVERITY_ORDER.get(k, 9)))


def _abbrev(p: str) -> str:
    return {"Interchange": "Inter", "Interactive": "Iact", "Immersive": "Imm",
            "Full": "Full", "Core": "Core", "CADInterchange": "CAD",
            "MedicalInterchange": "Med"}.get(p, p)


def render_spec_rules(repo: pathlib.Path) -> str:
    """Every spec model's rules, grouped by module, from tests/spec_models/."""
    if str(repo) not in sys.path:
        sys.path.insert(0, str(repo))
    import inspect
    from tests import spec_models
    from tests.spec_models import framework
    L = _frontmatter("Spec model rules",
                     "Every spec model under tests/spec_models: its module, the nodes it checks, "
                     "and each rule with its clause and kind.",
                     ["reference", "testing", "conformance", "spec-models"])
    L += ["# Spec model rules", "",
          _generated_note("`tests/spec_models/`"), "",
          "A rule's kind is `determined` when the clause decides the outcome, `reading` when "
          "the clause is ambiguous and the statement is the reading taken, and `open` when the "
          "outcome is not compared ([Rules](index.md#rules)). `python3 scripts/spec_oracle.py "
          "rules` prints the same list.", ""]
    def text(t) -> str:  # rule and docstring prose: brackets are never links
        return _md(t).replace("[", "\\[").replace("]", "\\]")

    families = [("Behaviour models", spec_models.MODULES, "behaviour.md"),
                ("Geometry models", spec_models.GEOMETRY_MODULES, "geometry.md"),
                ("Pixel models", spec_models.PIXEL_MODULES, "pixels.md")]
    counts = []
    for title, modules, page in families:
        models = [cls for m in modules for cls in m.MODELS]
        rules = sum(len(cls.rules) for cls in models)
        counts.append(f"| [{title}]({page}) | {len(modules)} | {len(models)} | {rules:,} |")
    L += ["| Family | Modules | Models | Rules |", "|---|---|---|---|", *counts, ""]
    for title, modules, _page in families:
        L += [f"## {title}", ""]
        for module in modules:
            short = module.__name__.rsplit(".", 1)[-1]
            L += [f"### `{short}.py`", ""]
            doc = inspect.getdoc(module) or ""
            for para in [p for p in doc.split("\n\n") if p.strip()]:
                L += [text(para), ""]
            for cls in module.MODELS:
                name = cls.__name__
                covers = cls.covers
                if isinstance(covers, dict):
                    nodes = ", ".join(sorted(covers))
                else:
                    nodes = getattr(cls, "node", "") or getattr(cls, "root", "")
                needs = f" Needs the `{'`, `'.join(cls.requires)}` runner backend." if getattr(
                    cls, "requires", ()) else ""
                L += [f"#### {name}", "", f"Checks {_md(nodes) or '—'}.{needs}", "",
                      "| Rule | Clause | Kind | Statement |", "|---|---|---|---|"]
                rules = dict(cls.rules)
                if issubclass(cls, framework.Model):
                    rules[framework.SILENT] = framework.SILENT_RULE
                for rid, rule in rules.items():
                    L.append(f"| `{rid}` | §{_md(rule.clause)} | {rule.kind} | {text(rule.text)} |")
                L.append("")
    return "\n".join(L).rstrip() + "\n"


# Output + CLI
def render_outputs(repo: pathlib.Path, model: dict) -> dict[pathlib.Path, str]:
    """Every generated file, keyed by its path relative to the repo."""
    from x3d_cpp_gen.conformance.errata import COMPONENT_LEVELS, ERRATA, FIELD_ADDITIONS
    from x3d_cpp_gen.emit.versions import VersionFloors
    uom_nodes, additions, errata = load_uom_model(repo)
    floors = VersionFloors(UOM_VERSION)
    out = {
        pathlib.Path("docs/conformance/model.json"): json.dumps(model, indent=2, sort_keys=True) + "\n",
        NODES_DIR / "index.md": render_index(model),
        STATUS_PAGE: render_status(model, clause_evidence(repo)),
        ERRATA_PAGE: render_errata(model, ERRATA, FIELD_ADDITIONS, COMPONENT_LEVELS),
    }
    if (repo / "tests" / "spec_models" / "__init__.py").exists():
        out[SPEC_RULES_PAGE] = render_spec_rules(repo)
    for comp in model["components"]:
        out[NODES_DIR / comp["name"] / "index.md"] = render_component(model, comp)
        for n in comp["nodes"]:
            out[NODES_DIR / comp["name"] / f"{n['name']}.md"] = render_node(
                model, comp, n, uom_nodes[n["name"]], floors, additions, errata)
    return out


def write_outputs(repo: pathlib.Path, model: dict) -> None:
    files = render_outputs(repo, model)
    nodes_dir = repo / NODES_DIR
    for old in sorted(nodes_dir.rglob("*.md")) if nodes_dir.exists() else []:
        if old.relative_to(repo) not in files:
            old.unlink()
    for rel, text in files.items():
        path = repo / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        if not path.exists() or path.read_text() != text:
            path.write_text(text)
    for d in sorted(nodes_dir.iterdir()) if nodes_dir.exists() else []:
        if d.is_dir() and not any(d.iterdir()):
            d.rmdir()


def cmd_generate(repo: pathlib.Path) -> int:
    model = build_model(repo)
    if model["meta"]["finding_schema_errors"]:
        print("findings.yaml schema errors:", file=sys.stderr)
        for fid, errs in model["meta"]["finding_schema_errors"].items():
            print(f"  {fid}: {errs}", file=sys.stderr)
        return 1
    write_outputs(repo, model)
    s = model["summary"]
    print(f"conformance: {s['component_count']} components, {model['meta']['node_count']} nodes, "
          f"{s['finding_count']} findings ({sum(s['open_by_severity'].values())} open, "
          f"{s['closed_count']} closed).")
    if model["unresolved_findings"]:
        print("WARNING: stale findings:",
              [f.get("id") for f in model["unresolved_findings"]], file=sys.stderr)
    return 0


def cmd_check(repo: pathlib.Path) -> int:
    model = build_model(repo)
    errs = model["meta"]["finding_schema_errors"]
    if errs:
        print("CONFORMANCE GATE: findings.yaml schema errors:", file=sys.stderr)
        for fid, e in errs.items():
            print(f"  {fid}: {e}", file=sys.stderr)
        return 1
    if model["unresolved_findings"]:
        print("CONFORMANCE GATE: stale findings reference unknown nodes/interfaces:",
              file=sys.stderr)
        for f in model["unresolved_findings"]:
            print(f"  {f.get('id')}: nodes={f.get('nodes')} interfaces={f.get('interfaces')}",
                  file=sys.stderr)
        return 1
    files = render_outputs(repo, model)
    print(f"Conformance view OK: findings are valid and {len(files)} generated files render.")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["generate", "check"])
    ap.add_argument("--repo", default=None, help="repo root (default: auto)")
    args = ap.parse_args(argv)
    repo = pathlib.Path(args.repo) if args.repo else pathlib.Path(__file__).resolve().parents[1]
    return cmd_generate(repo) if args.command == "generate" else cmd_check(repo)


if __name__ == "__main__":
    sys.exit(main())

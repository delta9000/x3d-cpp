"""Tests for the conformance-view generator (scripts/conformance_view.py).

Drives the pure extractors + join with small inline fixtures, validates the
findings schema, and runs one smoke test over the real repo (generation must
succeed with no unresolved findings).
"""

import importlib.util
import pathlib
import sys

import pytest

REPO = pathlib.Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location(
    "conformance_view", REPO / "scripts" / "conformance_view.py"
)
cv = importlib.util.module_from_spec(_spec)
sys.modules["conformance_view"] = cv  # so @dataclass can resolve the module
_spec.loader.exec_module(cv)


# node header parsing
def test_parse_node_header_concrete():
    text = """
    class Box : public virtual X3DGeometryNode {
      static std::string componentName() { return "Geometry3D"; }
      static int componentLevel() { return 1; }
    };
    """
    n = cv.parse_node_header("Box", text)
    assert n.name == "Box"
    assert n.component == "Geometry3D"
    assert n.level == 1
    assert n.abstract is False


def test_parse_node_header_abstract_has_no_component():
    # Abstract base types carry no componentName(); they are not concrete nodes.
    text = "class X3DGeometryNode : public virtual X3DNode {\n};\n"
    n = cv.parse_node_header("X3DGeometryNode", text)
    assert n.abstract is True


# registry table parsing
REGISTRY = """
const std::unordered_map<std::string, std::vector<InterfaceId>>& table() {
    static const std::unordered_map<std::string, std::vector<InterfaceId>> t = {
        {"Box", {InterfaceId::X3DGeometryNode, InterfaceId::X3DNode}},
        {"TimeSensor", {InterfaceId::X3DChildNode, InterfaceId::X3DSensorNode, InterfaceId::X3DTimeDependentNode}},
        {"SplinePositionInterpolator", {InterfaceId::X3DChildNode, InterfaceId::X3DInterpolatorNode, InterfaceId::X3DNode}},
    };
    return t;
}
"""


def test_parse_registry_maps_node_to_interfaces():
    table = cv.parse_registry_table(REGISTRY)
    assert table["Box"] == {"X3DGeometryNode", "X3DNode"}
    assert "X3DTimeDependentNode" in table["TimeSensor"]
    assert "X3DInterpolatorNode" in table["SplinePositionInterpolator"]


def test_behavioral_classification():
    table = cv.parse_registry_table(REGISTRY)
    assert cv.is_behavioral(table["TimeSensor"]) is True
    assert cv.is_behavioral(table["SplinePositionInterpolator"]) is True
    assert cv.is_behavioral(table["Box"]) is False


# System-wiring detection
def test_detect_system_targets_concrete_and_template():
    text = """
    void attach(X3DNode *node) {
      if (auto *n = dynamic_cast<TimeSensor *>(node)) { ... }
    }
    systems.push_back(std::make_shared<SplineInterpolatorSystem<SplinePositionInterpolator, SFVec3f>>());
    systems.push_back(std::make_shared<InterpolatorSystem<ScalarInterpolator, float>>(...));
    """
    targets = cv.detect_system_targets(text)
    assert "TimeSensor" in targets
    assert "SplinePositionInterpolator" in targets
    assert "ScalarInterpolator" in targets
    # NodeT is a template parameter, not a concrete node — must be excluded.
    assert "NodeT" not in targets
    assert "X3DNode" not in targets


def test_detect_system_targets_const_cast():
    text = "if (dynamic_cast<const x3d::nodes::LinePickSensor *>(node) != nullptr) {}"
    assert "LinePickSensor" in cv.detect_system_targets(text)


def test_detect_system_targets_string_compare_in_system_file():
    # ViewDependentSystem wires by nodeTypeName() string compare, not dynamic_cast.
    text = '''
    void attach(X3DNode *node) {
      const std::string t = node->nodeTypeName();
      if (t == "LOD") {}
      else if (t == "ProximitySensor" || node->nodeTypeName() == "VisibilitySensor") {}
    }
    '''
    targets = cv.detect_system_targets(text, is_system_file=True)
    assert {"ProximitySensor", "VisibilitySensor", "LOD"} <= targets
    # The same string-compare in a NON-system file is ignored (codec/reader noise).
    assert "ProximitySensor" not in cv.detect_system_targets(text, is_system_file=False)


# findings schema
def test_validate_finding_accepts_good():
    f = {
        "id": "INTERP-01",
        "interfaces": ["X3DInterpolatorNode"],
        "nodes": ["SplinePositionInterpolator"],
        "severity": "critical",
        "status": "closed",
        "summary": "ok",
    }
    assert cv.validate_finding(f) == []


@pytest.mark.parametrize(
    "mutate",
    [
        lambda f: f.pop("id"),
        lambda f: f.update(severity="catastrophic"),
        lambda f: f.update(status="wip"),
        lambda f: f.pop("summary"),
    ],
)
def test_validate_finding_rejects_bad(mutate):
    f = {
        "id": "X",
        "interfaces": [],
        "nodes": ["Box"],
        "severity": "minor",
        "status": "open",
        "summary": "s",
    }
    mutate(f)
    assert cv.validate_finding(f) != []


def test_validate_finding_rejects_unknown_key():
    f = {"id": "X", "nodes": ["Box"], "severity": "minor", "status": "closed",
         "summary": "s", "resolution": "dropped from every view"}
    assert any("resolution" in e for e in cv.validate_finding(f))


def test_duplicate_finding_ids_are_schema_errors():
    f = {"id": "FOL-6", "nodes": ["Box"], "severity": "minor", "status": "open", "summary": "s"}
    errs = cv.findings_schema_errors([dict(f), dict(f)])
    assert any("duplicate id" in e for es in errs.values() for e in es)
    assert cv.findings_schema_errors([dict(f), dict(f, id="FOL-7")]) == {}


def test_real_findings_register_is_clean():
    findings = cv.load_findings(REPO / "docs" / "conformance" / "findings.yaml")
    assert cv.findings_schema_errors(findings) == {}


# findings loading robustness
def test_load_findings_rejects_non_list(tmp_path):
    bad = tmp_path / "findings.yaml"
    bad.write_text("key: value\n")  # a mapping, not a list
    with pytest.raises(ValueError):
        cv.load_findings(bad)


def test_load_findings_empty_ok(tmp_path):
    empty = tmp_path / "findings.yaml"
    empty.write_text("")
    assert cv.load_findings(empty) == []


def test_load_findings_adds_the_files_of_the_directory(tmp_path):
    (tmp_path / "findings.yaml").write_text("- id: A-1\n")
    (tmp_path / "findings").mkdir()
    (tmp_path / "findings" / "b.yaml").write_text("- id: C-1\n- id: B-1\n")
    (tmp_path / "findings" / "a.yaml").write_text("- id: D-1\n")
    found = cv.load_findings(tmp_path / "findings.yaml")
    assert [f["id"] for f in found] == ["A-1", "D-1", "C-1", "B-1"]


def test_every_reader_of_the_register_uses_load_findings():
    from scripts import requirements_register, scene_suite
    assert scene_suite.load_findings is requirements_register.load_findings
    readers = [p.name for p in (REPO / "scripts").glob("*.py") if '"findings.yaml"' in p.read_text()]
    assert sorted(readers) == ["conformance_view.py", "findings_register.py"]


# behaves classification join
def test_classify_behaves_non_behavioral_is_na():
    assert cv.classify_behaves(behavioral=False, wired=False, findings=[]) == "n/a"


def test_classify_behaves_unverified_when_behavioral_unwired():
    assert cv.classify_behaves(behavioral=True, wired=False, findings=[]) == "unverified"


def test_classify_behaves_partial_when_open_finding():
    f = [{"status": "open"}]
    assert cv.classify_behaves(behavioral=True, wired=True, findings=f) == "partial"


def test_classify_behaves_no_open_finding_is_not_proof():
    assert cv.classify_behaves(behavioral=True, wired=True, findings=[]) == "unverified"
    f = [{"status": "closed"}]
    assert cv.classify_behaves(behavioral=True, wired=True, findings=f) == "unverified"


def test_classify_behaves_closed_finding_does_not_imply_wiring():
    assert (
        cv.classify_behaves(behavioral=True, wired=False, findings=[{"status": "closed"}])
        == "unverified"
    )


def test_classify_behaves_inert_requires_explicit_open_override():
    finding = {"status": "open", "behaves": "inert"}
    assert cv.classify_behaves(True, False, [finding]) == "inert"
    assert cv.classify_behaves(True, True, [finding]) == "inert"
    assert cv.classify_behaves(True, False, [{"status": "open"}]) == "unverified"
    assert cv.classify_behaves(True, True, [{"status": "closed", "behaves": "inert"}]) == "unverified"


def test_unverified_has_question_mark_in_rendered_status():
    assert cv.GLYPH["unverified"] == "?"
    assert cv._behaves_rollup([{"behaves": "unverified"}]) == "1?"


# profile membership
def test_node_profiles():
    profiles = {
        "Interchange": {"Geometry3D": 2, "Interpolation": 2},
        "Full": {"Geometry3D": 4, "Interpolation": 4},
    }
    # Geometry3D level-1 node is in both.
    assert set(cv.node_profiles("Geometry3D", 1, profiles)) == {"Interchange", "Full"}
    # A level-3 Geometry3D node exceeds Interchange's level-2 cap -> Full only.
    assert cv.node_profiles("Geometry3D", 3, profiles) == ["Full"]
    # A component absent from all profiles -> none.
    assert cv.node_profiles("Nurbs", 1, profiles) == []


# referential integrity
def test_unresolved_findings_flagged():
    nodes = {"Box": cv.NodeFact("Box", "Geometry3D", 1, False)}
    findings = [
        {"id": "GOOD", "nodes": ["Box"], "interfaces": [], "status": "open",
         "severity": "minor", "summary": "s"},
        {"id": "STALE", "nodes": ["NoSuchNode"], "interfaces": [], "status": "open",
         "severity": "minor", "summary": "s"},
    ]
    unresolved = cv.unresolved_findings(findings, nodes)
    ids = {u["id"] for u in unresolved}
    assert "STALE" in ids
    assert "GOOD" not in ids


# real-repo smoke
def test_real_repo_generates_clean():
    model = cv.build_model(REPO)
    assert model["meta"]["node_count"] == 267
    node_names = {n["name"] for c in model["components"] for n in c["nodes"]}
    assert "X3DSingleTextureTransformNode" not in node_names
    assert "X3DStatement" not in node_names
    assert "Box" in node_names
    assert model["summary"]["component_count"] > 20
    # Extraction facts live with MeshBuilder's implementation, whether that is
    # inline in the header or compiled in the adjacent source file.
    assert "Box" in model["meta"]["extractable_geometry"]
    # Every committed finding must resolve to a real node/interface.
    assert model["unresolved_findings"] == [], (
        "stale findings reference unknown nodes/interfaces: "
        f"{[u['id'] for u in model['unresolved_findings']]}"
    )
    interp = next(c for c in model["components"] if c["name"] == "Interpolation")
    names = {n["name"] for n in interp["nodes"]}
    assert "SplinePositionInterpolator" in names


def test_interchange_explicit_multitexture_inclusion():
    profiles = {"Interchange": {"Texturing": 2}}
    inclusions = {"Interchange": ["MultiTexture"]}
    assert cv.node_profiles("Texturing", 3, profiles, "MultiTexture", inclusions) == ["Interchange"]
    assert cv.node_profiles("Texturing", 4, profiles, "MovieTexture", inclusions) == []


# finding kind and fields
def _finding(**extra):
    f = {"id": "F", "nodes": ["NurbsSet"], "status": "open", "severity": "minor",
         "summary": "s"}
    f.update(extra)
    return f


def test_kind_and_fields_validate():
    assert cv.validate_finding(_finding(kind="deviation", fields=["NurbsSet.bboxDisplay"])) == []
    assert any("bad kind" in e for e in cv.validate_finding(_finding(kind="bug")))
    assert any("Node.field" in e for e in cv.validate_finding(_finding(fields=["bboxDisplay"])))
    # a field must belong to a node the finding tags
    assert any("does not tag" in e for e in cv.validate_finding(_finding(fields=["Box.size"])))


def test_field_references_must_exist():
    node_fields = {"NurbsSet": {"bboxDisplay", "visible"}}
    good = _finding(fields=["NurbsSet.visible"])
    bad = _finding(id="B", fields=["NurbsSet.nope"])
    assert cv.field_reference_errors([good, bad], node_fields) == {
        "B": ["fields: NurbsSet.nope is not a field of NurbsSet"]}


def test_style_is_a_field_of_the_font_style_nodes_only():
    nodes, _, _ = cv.load_uom_model(cv.pathlib.Path(__file__).resolve().parents[1])
    with_style = {name for name, node in nodes.items()
                  if not node.is_abstract and "style" in {f.x3d_name or f.name for f in node.fields if cv.is_field(f)}}
    assert with_style == {"FontStyle", "ScreenFontStyle"}


# scene evidence
def test_scene_field_refs_read_expectations_and_inputs():
    doc = {"inputs": [{"at": 0.1, "send": "Set.set_visible", "value": False}],
           "expect": [{"field": "Set.bboxDisplay"}, {"event": "T.fraction_changed"},
                      {"order": ["A.children", "B.children"]}, {"feed": "items"}]}
    assert cv.scene_field_refs(doc) == {
        "Set.set_visible", "Set.bboxDisplay", "T.fraction_changed", "A.children", "B.children"}


def test_field_of_maps_event_aliases():
    fields = {"visible", "fraction_changed"}
    assert cv.field_of("set_visible", fields) == "visible"
    assert cv.field_of("visible_changed", fields) == "visible"
    assert cv.field_of("fraction_changed", fields) == "fraction_changed"
    assert cv.field_of("nope", fields) is None


def test_scenes_make_a_wired_node_verified():
    assert cv.classify_behaves(True, True, [], scenes=1) == "yes"
    assert cv.classify_behaves(True, False, [], scenes=1) == "unverified"
    assert cv.classify_behaves(True, True, [{"status": "open"}], scenes=3) == "partial"


def test_spec_model_coverage_maps_event_names_to_fields(tmp_path):
    fields = {"ScalarInterpolator": {"set_fraction", "key", "keyValue", "value_changed"},
              "TimeSensor": {"startTime", "isActive", "enabled"}}
    covered = cv.spec_model_coverage(REPO, fields)
    assert covered["ScalarInterpolator"]["set_fraction"] == ["ScalarInterpolator"]
    assert covered["ScalarInterpolator"]["value_changed"] == ["ScalarInterpolator"]
    assert covered["TimeSensor"]["startTime"] == ["TimeSensor"]
    # A node the field table does not know is left out; a repo without models has none.
    assert "PointLight" not in covered
    assert cv.spec_model_coverage(tmp_path, fields) == {}


def test_real_repo_lists_the_fields_under_a_spec_model():
    model = cv.build_model(REPO)
    nodes = {n["name"]: n for c in model["components"] for n in c["nodes"]}
    assert "TimeSensor" in nodes["TimeSensor"]["field_models"]["fraction_changed"]
    assert nodes["PointLight"]["field_models"]["attenuation"] == ["LitFace"]
    assert nodes["WorldInfo"]["field_models"] == {}
    for n in nodes.values():
        assert len(n["field_models"]) <= n["field_count"], n["name"]
    files = cv.render_outputs(REPO, model)
    sensor = files[cv.NODES_DIR / "Time" / "TimeSensor.md"]
    assert ("| [Spec models](../../spec-models/index.md) | [TimeSensor](../../spec-models/rules.md#timesensor), "
            "[TimeSensorPause](../../spec-models/rules.md#timesensorpause), deciding ") in sensor
    assert "| `fraction_changed` | SFFloat | outputOnly |  |  | 3.0 |" in sensor
    row = next(line for line in sensor.splitlines() if line.startswith("| `fraction_changed`"))
    assert row.split("|")[8].strip() == "TimeSensor, TimeSensorPause"
    assert "| [Spec models](../../spec-models/index.md) | None |" in files[cv.NODES_DIR / "Core" / "WorldInfo.md"]
    index = files[cv.NODES_DIR / "index.md"]
    modelled = sum(len(n["field_models"]) for n in nodes.values())
    with_model = sum(1 for n in nodes.values() if n["field_models"])
    assert f"| Fields a spec model decides | {modelled:,} in {with_model} nodes |" in index
    assert "| Fields with neither | " in index


def test_real_repo_node_reference():
    model = cv.build_model(REPO)
    files = cv.render_outputs(REPO, model)
    pages = [p for p in files if p.parts[:4] == ("docs", "wiki", "reference", "nodes")]
    # index + one page per component + one page per node
    assert len(pages) == 1 + model["summary"]["component_count"] + model["meta"]["node_count"]
    layer_set = files[cv.NODES_DIR / "Layering" / "LayerSet.md"]
    assert "| `order` | MFInt32 |" in layer_set
    assert "LAY-ORDINAL-BASE (closed, deviation)" in layer_set
    errata = files[cv.ERRATA_PAGE]
    assert "## Deliberate deviations" in errata and "LAY-ORDINAL-BASE" in errata
    assert "`hasSound`" in errata


def test_status_page_separates_gaps_readings_and_deviations():
    model = cv.build_model(REPO)
    page = cv.render_status(model, cv.clause_evidence(REPO))
    known, rest = page.split("## Open questions in the standard")
    questions, rest = rest.split("## Deliberate departures")
    departures = rest.split("## Tests by component")[0]
    sections = {"known": known, "questions": questions, "departures": departures}
    for f in model["findings"]:
        where = [name for name, text in sections.items() if f"`{f['id']}`" in text]
        is_open = f["status"] in cv.OPEN_STATUSES
        expected = {"known"} if is_open and cv.is_gap(f) else set()
        expected |= {"questions"} if is_open and not cv.is_gap(f) else set()
        expected |= {"departures"} if f.get("kind") == "deviation" else set()
        assert set(where) == expected, f["id"]
    assert '| Normative sentences ("shall") in a clause that a test cites |' in page
    assert "| Normative sentences" not in cv.render_status(model, [])


def test_support_covers_every_node():
    assert cv.classify_support("n/a", []) == "no-known-gaps"
    assert cv.classify_support("n/a", [{"status": "deferred"}]) == "gaps"
    assert cv.classify_support("inert", [{"status": "open"}]) == "inert"
    assert cv.classify_support("yes", [{"status": "fixed"}]) == "no-known-gaps"
    assert cv.classify_support("yes", [{"status": "open", "kind": "deviation"}]) == "interpreted"
    assert cv.classify_support("yes", [{"status": "open", "kind": "deviation"},
                                       {"status": "open"}]) == "gaps"
    assert cv.classify_behaves(True, True, [{"status": "open", "kind": "deviation"}],
                               scenes=1) == "yes"
    assert cv.validate_finding(_finding(kind="interpretation")) == []


def test_node_components_matches_the_model():
    # scene_suite (run by CTest without x3d_cpp_gen) uses the light lookup.
    model = cv.build_model(REPO)
    assert cv.node_components(REPO) == {n["name"]: c["name"]
                                        for c in model["components"] for n in c["nodes"]}

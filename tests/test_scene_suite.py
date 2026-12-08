"""The scene suite's static rules and comparators (no C++ build needed)."""

from __future__ import annotations

import copy

import pytest

from scripts import scene_suite as suite


@pytest.fixture(scope="module")
def registers():
    return suite.known_nodes(), suite.open_findings()


def test_every_committed_scene_lints(registers) -> None:
    nodes, findings = registers
    scenes = suite.discover([])
    assert scenes
    for scene in scenes:
        suite.lint(suite.load(scene), nodes, findings)
        assert scene.with_suffix(".recorded.json").exists(), scene


def test_scratch_copies_beside_a_scene_are_not_scenes(tmp_path) -> None:
    (tmp_path / "a.x3d").write_text("<X3D/>")
    (tmp_path / ".a.noroutes.x3d").write_text("<X3D/>")
    assert [p.name for p in suite.discover([str(tmp_path)])] == ["a.x3d"]


def broken(mutate):
    case = suite.load(suite.SCENES / "Interpolation" / "position-interpolator.x3d")
    case.doc = copy.deepcopy(case.doc)
    mutate(case.doc)
    return case


@pytest.mark.parametrize(
    ("mutate", "message"),
    [
        (lambda d: d["expect"][0].pop("why"), "cite the § clause"),
        (lambda d: d["expect"][0].update(at=0.15), "not on a tick"),
        (lambda d: d["expect"][0].update(field="Nobody.value_changed"), "not a DEF"),
        (lambda d: d["expect"][0].update(nearly=1), "unknown keys"),
        (lambda d: d["covers"].append("TimeSensor"), "has no <TimeSensor>"),
        (lambda d: d.update(component="Time"), "not the directory name"),
        (lambda d: d["expect"][0].update(finding="NO-SUCH-FINDING"), "is not open"),
        (lambda d: d["inputs"][0].update(at=5), "outside the run"),
        (lambda d: d["expect"][0].update(why="§19.4.99: no such clause"), "not a clause"),
        (lambda d: d["spec"].append("§23.9.1 Nothing"), "not a clause"),
        (lambda d: d["spec"].append("§43.4.1 GaussianSplats"), "not a clause of ISO/IEC 19775-1$"),
        (lambda d: d["spec"].append("ISO/IEC 19775-1 4.1 draft §43.9.9 Nothing"), "4.1 draft"),
    ],
)
def test_lint_rejects(registers, mutate, message) -> None:
    with pytest.raises(suite.SceneError, match=message):
        suite.lint(broken(mutate), *registers)


def test_value_comparison() -> None:
    assert suite.same("5 0 0", [5, 0, 0], 1e-5)
    assert suite.same("1e-7 1", "0 1.000001", 1e-5)
    assert not suite.same("5 0 0", "5 0 0.01", 1e-5)
    assert not suite.same("5 0", "5 0 0", 1e-5)
    assert suite.same("true", True, 1e-5)
    assert suite.same('"a b" "c"', '"a b" "c"', 1e-5)
    # 4 rad about +Y is the same rotation as 2.2832 rad about -Y.
    assert suite.same("0 1 0 4", "0 -1 0 2.28318531", 1e-5, "rotation")
    assert suite.same("1 0 0 0", "0 0 1 0", 1e-5, "rotation")
    assert not suite.same("0 1 0 1", "0 1 0 1.1", 1e-5, "rotation")
    assert suite.compare("3", {"min": 2, "max": 3}) is None
    assert suite.compare("3", {"max": 2}) is not None
    assert suite.compare({"a": 1}, {"keys": ["a"]}) is None
    assert suite.compare({"a": 1}, {"keys": ["b"]}) is not None


def test_recorded_comparison_ignores_float_noise() -> None:
    a = {"ticks": [{"t": 0.1, "changes": [["N.f", "1 2 3"]], "delta": [0, 0, 1, 0, 0, 0]}]}
    b = copy.deepcopy(a)
    b["ticks"][0]["changes"][0][1] = "1.00000001 2 3"
    assert suite.differs(a, b) is None
    b["ticks"][0]["changes"][0][1] = "1.1 2 3"
    assert "N.f" not in (suite.differs(a, b) or "") and suite.differs(a, b)
    b = copy.deepcopy(a)
    b["ticks"][0]["delta"][2] = 2
    assert suite.differs(a, b)


def test_citations_of_other_standards_are_not_checked() -> None:
    suite.check_citations("ISO/IEC 19777-1 §4.3.5.2.1 and §29.2.10", "why")
    with pytest.raises(suite.SceneError, match="§4.3.5.2.1"):
        suite.check_citations("§4.3.5.2.1", "why")


def test_quoted_string_compares_by_content() -> None:
    assert suite.same('"WALK"', "WALK", 1e-5)
    assert suite.same("FRACTION FRACTION", '"FRACTION" "FRACTION"', 1e-5)
    assert not suite.same('"WALK"', "FLY", 1e-5)


def test_default_fields_keeps_names_and_drops_values() -> None:
    text = (
        '<X3D profile="Immersive"><head><meta name="a" content="b"/></head><Scene>'
        '<Shape DEF="S"><Box size="2 2 2" containerField="geometry"/></Shape>'
        "<Transform USE='T' translation='1 0 0'/></Scene></X3D>"
    )
    out = suite.default_fields(text)
    assert '<meta name="a" content="b"/>' in out
    assert '<Box containerField="geometry"/>' in out
    assert "<Transform USE='T'/>" in out
    assert '<Shape DEF="S">' in out


def test_lint_accepts_a_41_draft_citation() -> None:
    suite.check_citations("ISO/IEC 19775-1 4.1 draft §43.4.1 GaussianSplats", "spec")
    suite.check_citations("19777-1 §7.9.9 is another standard and is not checked", "spec")

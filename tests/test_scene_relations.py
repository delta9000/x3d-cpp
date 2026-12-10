"""The scene relations' rewrites and their trace mappings (no C++ build needed)."""

from __future__ import annotations

import stat
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_relations as rel
from scripts import scene_suite as suite

HEAD = '<X3D profile="Immersive" version="4.0"><Scene>'
TAIL = "</Scene></X3D>"


def case_of(tmp_path: Path, body: str, inputs: list | None = None, t0: float = 0) -> suite.Case:
    scene = tmp_path / "scene.x3d"
    scene.write_text(HEAD + body + TAIL)
    defs = {el.get("DEF"): el.tag for el in ET.fromstring(scene.read_text()).iter() if el.get("DEF")}
    doc = {"run": {"fps": 2, "duration": 1, "t0": t0}, "inputs": inputs or [], "expect": []}
    return suite.Case(scene, scene.with_suffix(".yaml"), doc, defs)


def make(name: str, case: suite.Case) -> rel.Variant:
    return rel.RELATIONS[name].make(case, case.scene.read_text())


def scene_of(variant: rel.Variant) -> ET.Element:
    return ET.fromstring(variant.text).find("Scene")


def result(*ticks: list) -> dict:
    return {"routes": {"bound": 0, "rejected": 0}, "feeds": [],
            "ticks": [{"t": i / 2, "changes": changes, "delta": [0] * 6}
                      for i, changes in enumerate(ticks)]}


# ------------------------------------------------------------------ rename


def test_rename_moves_every_reference_and_reverses_the_sort_order(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock"/><Transform DEF="Arm"><Shape USE="Box"/>'
                   '</Transform><ROUTE fromNode="Clock" fromField="time" toNode="Arm" '
                   'toField="set_scale"/>',
                   inputs=[{"at": 0, "send": "Arm.addChildren", "value": "Clock"},
                           {"at": 0, "send": "Clock.description", "value": '"Clock"'}])
    variant = make("rename", case)
    scene = scene_of(variant)
    clock, arm = scene.find("TimeSensor").get("DEF"), scene.find("Transform").get("DEF")
    assert {clock, arm}.isdisjoint({"Clock", "Arm"})
    assert clock < arm, "Arm sorts before Clock; the new names sort the other way round"
    route = scene.find("ROUTE")
    assert (route.get("fromNode"), route.get("toNode")) == (clock, arm)
    sends = variant.case.doc["inputs"]
    assert sends[0] == {"at": 0, "send": f"{arm}.addChildren", "value": clock}
    assert sends[1]["value"] == '"Clock"', "a quoted string is not a node name"
    assert case.doc["inputs"][0]["send"] == "Arm.addChildren", "the case itself is untouched"


def test_rename_restores_names_in_changes_and_feeds(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock"/><Shape DEF="Thing"/>')
    variant = make("rename", case)
    clock = scene_of(variant).find("TimeSensor").get("DEF")
    thing = scene_of(variant).find("Shape").get("DEF")
    seen = result([[f"{clock}.isActive", "true"]])
    seen["feeds"] = [{"t": 0, "feed": {"items": {thing: {"origin": [0, 0, 0]}}}}]
    back = variant.restore(seen)
    assert back["ticks"][0]["changes"] == [["Clock.isActive", "true"]]
    assert list(back["feeds"][0]["feed"]["items"]) == ["Thing"]


def test_rename_keeps_a_name_the_scene_spells_elsewhere(tmp_path) -> None:
    case = case_of(tmp_path, '<Viewpoint DEF="Door"/><Anchor DEF="Link" url=\'"#Door"\'/>')
    scene = scene_of(make("rename", case))
    assert scene.find("Viewpoint").get("DEF") == "Door"
    assert scene.find("Anchor").get("DEF") != "Link"


def test_rename_keeps_what_an_import_and_an_export_name_outside(tmp_path) -> None:
    case = case_of(tmp_path, '<Inline DEF="Part" url=\'"part.x3d"\'/>'
                   '<IMPORT inlineDEF="Part" importedDEF="Wheel"/><Shape DEF="Body"/>'
                   '<EXPORT localDEF="Body"/>')
    scene = scene_of(make("rename", case))
    imported, exported = scene.find("IMPORT"), scene.find("EXPORT")
    assert imported.get("importedDEF") == "Wheel" and imported.get("AS") not in (None, "Wheel")
    assert imported.get("inlineDEF") == scene.find("Inline").get("DEF") != "Part"
    assert exported.get("AS") == "Body" and exported.get("localDEF") != "Body"


def test_rename_does_not_apply_without_a_name(tmp_path) -> None:
    with pytest.raises(rel.NotApplicable):
        make("rename", case_of(tmp_path, "<Shape/>"))


# -------------------------------------------------------------------- wrap


def test_wrap_groups_each_run_of_root_nodes_and_leaves_statements(tmp_path) -> None:
    case = case_of(tmp_path, '<ProtoDeclare name="P"><ProtoBody><Group/></ProtoBody></ProtoDeclare>'
                   '<Shape DEF="A"/><Shape DEF="B"/><ROUTE fromNode="A" fromField="x" toNode="B" '
                   'toField="y"/><Shape DEF="C"/><LayerSet DEF="L"/>')
    variant = make("wrap", case)
    scene = scene_of(variant)
    assert [child.tag for child in scene] == ["ProtoDeclare", "Transform", "ROUTE", "Transform",
                                             "LayerSet"]
    assert [[n.get("DEF") for n in group] for group in scene.findall("Transform")] == [["A", "B"],
                                                                                       ["C"]]
    seen = result([["Transform#0.children", "A B"], ["A.visible", "false"]])
    assert variant.restore(seen)["ticks"][0]["changes"] == [["A.visible", "false"]]


def test_wrap_uses_a_type_the_scene_has_no_unnamed_node_of(tmp_path) -> None:
    scene = scene_of(make("wrap", case_of(tmp_path, '<Transform><Shape DEF="A"/></Transform>')))
    assert [child.tag for child in scene] == ["Group"]
    with pytest.raises(rel.NotApplicable):
        make("wrap", case_of(tmp_path, "<Transform><Group/></Transform>"))
    with pytest.raises(rel.NotApplicable):
        make("wrap", case_of(tmp_path, '<LayerSet DEF="L"/>'))


# ------------------------------------------------------------------- shift


def test_shift_moves_the_clock_every_schedule_and_the_times_sent(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock" startTime="2" cycleInterval="3"/>'
                   '<TimeSensor DEF="Plain"/><TimeSensor USE="Clock"/>',
                   inputs=[{"at": 0, "send": "Clock.set_stopTime", "value": 5},
                           {"at": 0, "send": "Clock.set_cycleInterval", "value": 5}], t0=1)
    variant = make("shift", case)
    clock, plain, use = scene_of(variant).findall("TimeSensor")
    assert float(clock.get("startTime")) == 2 + rel.SHIFT
    assert float(clock.get("stopTime")) == rel.SHIFT, "an unwritten time is 0, and moves too"
    assert clock.get("cycleInterval") == "3", "a length of time stays"
    assert all(float(plain.get(name)) == rel.SHIFT for name in rel.SCHEDULE)
    assert use.attrib == {"USE": "Clock"}
    assert variant.case.doc["run"]["t0"] == 1 + rel.SHIFT
    sends = variant.case.doc["inputs"]
    assert float(sends[0]["value"]) == 5 + rel.SHIFT and sends[1]["value"] == 5


def test_shift_restores_times_of_day_and_leaves_lengths(tmp_path) -> None:
    variant = make("shift", case_of(tmp_path, '<TimeSensor DEF="Clock"/>'))
    late = rel.SHIFT
    seen = result([["Clock.cycleTime", f"{late}"], ["Clock.isActive", "true"]],
                  [["Clock.elapsedTime", "0.5"], ["Clock.time", f"{late + 0.5}"],
                   ["Clock.cycleTime", f"{late}"]])
    back = variant.restore(seen)
    # cycleTime starts at -1 (§5.3.15), so being sent 0 is a change in both runs.
    assert back["ticks"][0]["changes"] == [["Clock.cycleTime", "0"], ["Clock.isActive", "true"]]
    assert back["ticks"][1]["changes"] == [["Clock.elapsedTime", "0.5"], ["Clock.time", "0.5"],
                                           ["Clock.cycleTime", "0"]]


@pytest.mark.parametrize("body", [
    '<Script DEF="S"/>',
    ('<ProtoDeclare name="P"><ProtoInterface><field name="at" type="SFTime" '
     'accessType="inputOutput"/></ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>'),
    ('<TimeSensor DEF="Clock"/><NavigationInfo DEF="Nav"/><ROUTE fromNode="Clock" '
     'fromField="cycleTime" toNode="Nav" toField="set_transitionTime"/>'),
])
def test_shift_does_not_apply_where_a_scene_reads_the_clock_as_a_number(tmp_path, body) -> None:
    with pytest.raises(rel.NotApplicable):
        make("shift", case_of(tmp_path, body))


def test_every_time_field_of_the_object_model_is_classified() -> None:
    names = {name for fields in rel.TIME_FIELDS.values() for name in fields}
    lengths = names - rel.ABSOLUTE
    assert rel.ABSOLUTE <= names | {"set_startTime", "set_triggerTime"}
    assert lengths == {
        "attack", "autoRefresh", "autoRefreshTimeLimit", "bufferDuration", "cycleInterval",
        "delayTime", "disableTime", "duration", "duration_changed", "elapsedTime",
        "frameDuration", "maxDelayTime", "readInterval", "release", "tailTime", "tau", "timeOut",
        "transitionDuration", "transitionTime", "updateInterval", "writeInterval",
    }, "a new SFTime field must be put in ABSOLUTE or added here as a length of time"


# ------------------------------------------- attributes, routes, metadata


def test_attributes_are_written_in_reverse(tmp_path) -> None:
    scene = scene_of(make("attributes", case_of(tmp_path, '<Shape DEF="A" visible="false"/>')))
    assert list(scene.find("Shape").attrib) == ["visible", "DEF"]


def test_routes_are_reversed_in_place(tmp_path) -> None:
    body = ('<Shape DEF="A"/><ROUTE fromNode="A" fromField="one" toNode="A" toField="x"/>'
            '<Shape DEF="B"/><ROUTE fromNode="A" fromField="two" toNode="A" toField="x"/>')
    scene = scene_of(make("routes", case_of(tmp_path, body)))
    assert [child.tag for child in scene] == ["Shape", "ROUTE", "Shape", "ROUTE"]
    assert [r.get("fromField") for r in scene.findall("ROUTE")] == ["two", "one"]
    with pytest.raises(rel.NotApplicable):
        make("routes", case_of(tmp_path, '<Shape DEF="A"/>'))


def test_metadata_goes_first_in_every_node_that_has_none(tmp_path) -> None:
    body = ('<Shape DEF="A"><Box/></Shape><Shape USE="A"/>'
            '<Group><MetadataSet DEF="M" containerField="metadata"/></Group>'
            '<ROUTE fromNode="A" fromField="x" toNode="A" toField="y"/>')
    scene = scene_of(make("metadata", case_of(tmp_path, body)))
    shape, use, group, route = list(scene)
    assert [child.tag for child in shape] == ["MetadataString", "Box"]
    assert shape.find("Box")[0].tag == "MetadataString"
    assert len(use) == 0 and len(route) == 0
    assert [child.tag for child in group] == ["MetadataSet"]
    with pytest.raises(rel.NotApplicable):
        make("metadata", case_of(tmp_path, "<Group><MetadataString/></Group>"))


# ------------------------------------------------------------- comparison


RUNNER = '''#!{python}
import json, re, sys
scene = open(sys.argv[1]).read()
names = re.findall(r'DEF="([^"]+)"', scene)
start = re.search(r'startTime="([^"]+)"', scene)
changes = [[names[0] + ".time", start.group(1) if start else "7"]]
if "Group" in scene and {flaw}:
    changes.append([names[0] + ".visible", "false"])
print(json.dumps({{"scriptEngine": False, "physics": False,
                  "routes": {{"bound": 0, "rejected": 0}}, "feeds": [],
                  "ticks": [{{"t": 0.0, "changes": changes, "delta": [0] * 6}}]}}))
'''


def runner(tmp_path: Path, flaw: bool) -> str:
    path = tmp_path / "runner.py"
    path.write_text(RUNNER.format(python=sys.executable, flaw=flaw))
    path.chmod(path.stat().st_mode | stat.S_IXUSR)
    return str(path)


def test_a_relation_holds_when_the_restored_trace_is_the_same(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock" startTime="7"/><Transform/>')
    found = rel.check_scene(case, list(rel.RELATIONS.values())[3:], runner(tmp_path, False), "")
    assert found == {"rename": None, "wrap": None, "attributes": None,
                     "routes": "n/a: no scope with two ROUTE statements", "metadata": None,
                     "shift": None}
    assert not list(tmp_path.glob(".scene.*")), "the rewritten scenes are removed"


def test_a_difference_names_the_first_place_the_behaviour_moved(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock" startTime="7"/><Transform/>')
    found = rel.check_scene(case, [rel.RELATIONS["wrap"]], runner(tmp_path, True), "")
    assert found["wrap"] == ".ticks[0].changes: 1 entries recorded, 2 now"


def test_a_scene_needing_a_backend_the_runner_lacks_is_skipped(tmp_path) -> None:
    case = case_of(tmp_path, '<TimeSensor DEF="Clock"/>')
    case.doc["requires"] = ["physics"]
    with pytest.raises(rel.Unbuilt):
        rel.check_scene(case, [rel.RELATIONS["rename"]], runner(tmp_path, False), "")

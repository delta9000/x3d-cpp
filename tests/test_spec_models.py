"""The spec models' static rules, generators and comparison (no C++ build needed)."""

from __future__ import annotations

import math
import os
import random
import xml.etree.ElementTree as ET
from pathlib import Path

import pytest

from scripts import scene_suite as suite
from tests import spec_models
from tests.spec_models import (
    binding,
    cascade,
    envsensors,
    event_utilities,
    followers,
    geospatial,
    grouping,
    hanim,
    interpolation,
    keys,
    navigation,
    networking,
    nurbs,
    particles,
    picking,
    pointing,
    timepause,
    text,


    sound,
)
from tests.spec_models import framework as fw
from tests.spec_models import time as time_models
from tests.spec_models import x3dmath as xm

REPO = Path(__file__).resolve().parent.parent
UOM = REPO / "src" / "x3d_cpp_gen" / "data" / "X3dUnifiedObjectModel-4.1.xml"
MODELS = spec_models.all_models()
CLOCK = fw.Clock(16, 0.0, 40)


@pytest.fixture(scope="module")
def node_fields() -> dict[str, dict[str, tuple[str, str]]]:
    """node -> field -> (type, accessType), from the object model the bindings come from."""
    return {
        node.get("name"): {f.get("name"): (f.get("type"), f.get("accessType"))
                           for f in node.findall("InterfaceDefinition/field")}
        for node in ET.parse(UOM).findall(".//ConcreteNodes/ConcreteNode")
    }


def field_of(fields: dict[str, tuple[str, str]], name: str) -> tuple[str, str] | None:
    """A field by its name, or by the set_ / _changed form of an inputOutput field."""
    if name in fields:
        return fields[name]
    for stripped in (name.removeprefix("set_"), name.removesuffix("_changed")):
        if stripped != name and fields.get(stripped, ("", ""))[1] == "inputOutput":
            return fields[stripped]
    return None


def instance(cls: type[fw.Model], seed: int = 0) -> fw.Model:
    return cls(random.Random(f"{cls.__name__}:{seed}"), CLOCK)


# ------------------------------------------------------------ declarations


def model_field(cls: type[fw.Model], node_fields, fname: str) -> tuple[str, str] | None:
    """A model's field name, "field" on its root element or "Sub.field" on a part."""
    sub, _, bare = fname.rpartition(".")
    node = cls.parts[sub] if sub else (cls.root or cls.node)
    declared = getattr(cls, "script_fields", {}).get(sub, {})   # a Script's author fields
    return field_of({**node_fields[node], **declared}, bare)


# A model of the event model itself tests a statement, not a node.
STATEMENTS = {"ROUTE", "ExternProtoDeclare"}


@pytest.mark.parametrize("name", sorted(MODELS))
def test_model_names_real_fields_and_clauses(name: str, node_fields) -> None:
    cls = MODELS[name]
    for node in {cls.node, cls.root or cls.node, *cls.parts.values()} - STATEMENTS:
        assert node in node_fields, f"{name}: no node {node}"
    assert cls.root or cls.node not in STATEMENTS, f"{name}: a statement model needs a root node"
    for fname, ftype in {**cls.outputs, **cls.stored}.items():
        found = model_field(cls, node_fields, fname)
        assert found, f"{name}: no field {fname}"
        assert found[0] == ftype, f"{name}: {fname} is {found[0]}, the model says {ftype}"
    for fname in cls.outputs:
        assert model_field(cls, node_fields, fname)[1] in ("outputOnly", "inputOutput"), fname
    for fname in cls.covers:
        assert model_field(cls, node_fields, fname), f"{name}: covers unknown field {fname}"
    assert cls.rules, name
    for rid, rule in cls.rules.items():
        assert rule.clause in suite.known_clauses(), f"{name}.{rid}: no clause {rule.clause}"
        assert rule.kind in ("determined", "reading", "open"), f"{name}.{rid}"
        assert rule.text.endswith("."), f"{name}.{rid}: state the rule as a sentence"
        assert rid != fw.SILENT, f"{name}: '{fw.SILENT}' is the harness's own rule"


def test_every_model_is_registered_once() -> None:
    listed = [cls.__name__ for module in spec_models.MODULES for cls in module.MODELS]
    assert len(listed) == len(set(listed)) == len(MODELS)
    # A solo model drives the one viewer or pointer of its scene and tests how its
    # parts behave together, so it may share its node with another model.
    nodes = [cls.node for cls in MODELS.values() if not cls.solo]
    assert len(nodes) == len(set(nodes)), "two models for one node"


# -------------------------------------------------------------- generation


@pytest.mark.parametrize("name", sorted(MODELS))
def test_generation_is_deterministic(name: str) -> None:
    def text(seed: int) -> tuple[str, str]:
        clock, models = fw.build_cases(MODELS[name], seed, 6)
        cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
        return fw.scene_text([(n, m) for n, m, _ in cases]), fw.scenario_text(clock, cases)

    assert text(3) == text(3)
    assert text(3) != text(4)


@pytest.mark.parametrize("name", sorted(MODELS))
def test_predictions_use_declared_rules_fields_and_ticks(name: str) -> None:
    cls = MODELS[name]
    for seed in range(3):
        clock, models = fw.build_cases(cls, seed, 8)
        for model in models:
            assert all(0 <= s.tick < clock.ticks for s in model.sends)
            assert model.sends == sorted(model.sends, key=lambda s: s.tick)
            p = model.predict(model.sends)
            again = model.predict(model.sends)
            assert (p.initial, p.events, p.stored) == (again.initial, again.events, again.stored), \
                "predict() must not change the model"
            for fname, (_, rule) in p.initial.items():
                assert fname in cls.stored or fname in cls.outputs
                assert rule in cls.rules
            for tick, outs in p.events.items():
                assert 0 <= tick < clock.ticks
                for o in outs:
                    assert o.field in cls.outputs, o
                    assert o.rule in cls.rules, o
                    assert all(r in cls.rules for r in o.also), o
                    assert o.presence in (fw.MUST, fw.MAY, fw.NEVER, fw.OPEN)
                    if cls.rules[o.rule].kind == "open":
                        assert o.presence in (fw.MAY, fw.OPEN), \
                            f"{name}: open rule {o.rule} decides a value"
            for tick, stored in p.stored.items():
                assert 0 <= tick < clock.ticks
                for fname, (_, rule) in stored.items():
                    assert fname in cls.stored and rule in cls.rules


def test_generated_scene_is_well_formed_xml() -> None:
    for name, cls in MODELS.items():
        _, models = fw.build_cases(cls, 0, 4)
        root = ET.fromstring(fw.scene_text([(f"N{i}", m) for i, m in enumerate(models)]))
        named = {n.get("DEF"): n.tag for n in root.iter() if n.get("DEF")}
        for i in range(4):
            assert named.get(f"N{i}") == (cls.root or cls.node), name
            for sub, tag in cls.parts.items():
                assert named.get(f"N{i}_{sub}") == tag, f"{name}: no {tag} N{i}_{sub}"
        others = set(named) - {f"N{i}" for i in range(4)}
        assert all(d.split("_")[0] in {f"N{i}" for i in range(4)} for d in others), \
            f"{name}: a helper node's DEF must start with its instance's name: {others}"


def test_a_part_field_is_addressed_on_its_own_node() -> None:
    assert fw.address("N3", "fraction_changed") == "N3.fraction_changed"
    assert fw.address("N3", "Body.position") == "N3_Body.position"
    result = {
        "initial": {"N1.enabled": "true", "N1_Body.position": "0 0 0", "N10_Body.position": "9 9 9"},
        "ticks": [{"tick": 0, "events": [["N1_Body.position", "0 1 0"], ["N10.enabled", "false"]],
                   "changes": [["N1_Body.position", "0 1 0"]]}],
    }
    seen = fw.observe(result, "N1", {"enabled", "Body.position"})
    assert seen.initial == {"enabled": "true", "Body.position": "0 0 0"}
    assert seen.events == {0: {"Body.position": ["0 1 0"]}}
    assert seen.stored[0] == {"enabled": "true", "Body.position": "0 1 0"}
    result["ticks"].append({"tick": 1, "events": [], "changes": []})
    batch = fw.observe_cases(result, {"N1": {"enabled", "Body.position"},
                                      "N10": {"Body.position"}})
    assert batch["N1"].events == seen.events
    assert batch["N1"].stored == {0: seen.stored[0], 1: seen.stored[0]}
    assert batch["N10"].events == {0: {"enabled": ["false"]}}
    assert batch["N10"].stored == {0: {"Body.position": "9 9 9"},
                                   1: {"Body.position": "9 9 9"}}
    model = instance(interpolation.ScalarInterpolator)
    lines = fw.scenario_text(CLOCK, [("N2", model, [fw.Send(1, "Body.set_position", "SFVec3f",
                                                            (1.0, 2.0, 3.0))])]).splitlines()
    assert lines[-1] == "at 0.0625 send N2_Body.set_position 1 2 3"


def test_actions_are_written_as_runner_lines() -> None:
    model = instance(interpolation.ScalarInterpolator)
    sends = [fw.Send(2, "set_fraction", "SFFloat", 0.5), fw.act(2, "pointer 0 0 10 0 0 -1"),
             fw.act(3, "send {name}.set_fraction 0.25"), fw.act(4, "button 1")]
    lines = fw.scenario_text(CLOCK, [("N7", model, sends)]).splitlines()
    assert lines[-4:] == ["at 0.125 send N7.set_fraction 0.5", "at 0.125 pointer 0 0 10 0 0 -1",
                          "at 0.1875 send N7.set_fraction 0.25", "at 0.25 button 1"]
    assert fw.act(1, "key-char a down").field == "key-char"


def test_a_solo_model_runs_each_case_in_its_own_scene(monkeypatch, tmp_path) -> None:
    class Alone(interpolation.ScalarInterpolator):
        solo = True

    runs: list[tuple[str, str, str]] = []

    def fake(runner, scene, scenario, workdir, stem, files=None):
        runs.append((stem, scene, scenario))
        return {"initial": {}, "ticks": []}

    monkeypatch.setattr(fw, "run_runner", fake)
    clock, models = fw.build_cases(Alone, 5, 3)
    cases = [(f"N{i}", m, m.sends) for i, m in enumerate(models)]
    assert len(fw.run_scenes("bin", clock, cases, Alone, tmp_path, "Alone-5")) == 3
    assert [stem for stem, _, _ in runs] == ["Alone-5-0", "Alone-5-1", "Alone-5-2"]
    for i, (_, scene, scenario) in enumerate(runs):
        assert scene.count('DEF="') == 1 and f'DEF="N{i}"' in scene
        assert all(f"N{i}." in line for line in scenario.splitlines() if "N" in line)
    runs.clear()
    fw.run_scenes("bin", clock, cases, interpolation.ScalarInterpolator, tmp_path, "S-5")
    assert [stem for stem, _, _ in runs] == ["S-5"]


# ---------------------------------------------------------- values and codec


@pytest.mark.parametrize(
    ("ftype", "value"),
    [
        ("SFBool", True), ("SFInt32", -7), ("SFFloat", xm.f32(0.1)), ("SFTime", 1.5e9 + 1 / 64),
        ("SFVec3f", (1.0, -2.5, xm.f32(1 / 3))), ("SFRotation", (0.0, 1.0, 0.0, xm.f32(1.2))),
        ("MFFloat", [0.0, 0.25, 1.0]), ("MFVec2f", [(0.0, 1.0), (2.0, 3.0)]), ("MFBool", [True, False]),
        ("MFInt32", []), ("MFVec3f", []), ("SFVec3d", (6378137.125, -1e-9, 1 / 3)),
    ],
)
def test_values_survive_the_text_round_trip(ftype: str, value) -> None:
    def single(v):
        """The value as the runtime holds it: single precision except times."""
        if isinstance(v, (list, tuple)):
            return type(v)(single(x) for x in v)
        wide = ftype in fw.DOUBLES or fw.sf_of(ftype) in fw.DOUBLE_VECTORS
        return xm.f32(v) if isinstance(v, float) and not wide else v

    assert single(fw.decode(ftype, fw.encode(ftype, value))) == value


def test_an_absolute_bound_replaces_the_relative_tolerance() -> None:
    per_component = fw.Want(((4.0e6, 37.5, 120.0),), atol=(1e-2, 1e-8, 1e-3))
    assert per_component.accepts("SFVec3d", (4.0e6 + 9e-3, 37.5 - 9e-9, 120.0 + 9e-4))
    assert not per_component.accepts("SFVec3d", (4.0e6, 37.5 + 2e-8, 120.0))
    one = fw.Want((2.5,), atol=0.1)
    assert one.accepts("SFFloat", 2.59) and not one.accepts("SFFloat", 2.61)
    # A time matches within the bound, and never within less than 8 ulp.
    assert fw.Want((1e9,), atol=0.0).accepts("SFTime", 1e9 + 4 * math.ulp(1e9))
    assert fw.Want((1e9,), atol=0.5).accepts("SFTime", 1e9 + 0.4)
    assert not fw.Want((1e9,), atol=0.5).accepts("SFTime", 1e9 + 0.6)
    # Falsifying moves every component past 20 times its bound.
    broken = fw._broken("SFVec3d", per_component)
    assert not per_component.accepts("SFVec3d", broken.values[0])


def test_times_keep_every_bit() -> None:
    t = 1.5e9 + 1 / 64
    assert float(xm.fmt64(t)) == t
    assert not fw.same("SFTime", t, t + 1e-3, 2e-5, 1.0)


def test_rotations_compare_as_rotations() -> None:
    quarter = (0.0, 1.0, 0.0, math.pi / 2)
    assert fw.same("SFRotation", (0.0, -1.0, 0.0, -math.pi / 2), quarter, 2e-5, 1.0)
    assert fw.same("SFRotation", (0.0, 1.0, 0.0, math.pi / 2 + 2 * math.pi), quarter, 2e-5, 1.0)
    assert fw.same("SFRotation", (1.0, 0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), 2e-5, 1.0)
    assert not fw.same("SFRotation", (0.0, 1.0, 0.0, math.pi / 2 + 0.01), quarter, 2e-5, 1.0)


def test_malformed_runner_text_is_a_mismatch_not_a_crash() -> None:
    with pytest.raises(ValueError):
        fw.decode("SFVec3f", "1 2")
    with pytest.raises(ValueError):
        fw.decode("SFFloat", "1 2")


# ---------------------------------------------------------------- comparing


class Probe(fw.Model):
    """A stand-in node: echoes one float, stores one integer."""

    node = "Probe"
    outputs = {"out": "SFFloat"}
    stored = {"kept": "SFInt32"}
    rules = {"echo": fw.Rule("4.4.8.3", "The value sent is the value received."),
             "quiet": fw.Rule("4.4.8.3", "FALSE sends nothing."),
             "keep": fw.Rule("4.4.2.2", "The field keeps its value."),
             "maybe": fw.Rule("4.4.8.3", "The clause allows an event or none; one sent "
                              "carries the value."),
             "either": fw.Rule("4.4.8.3", "The clause leaves the events open.", "open")}

    def configure(self, rng) -> None:
        pass

    def predict(self, sends) -> fw.Prediction:
        return probe_prediction()


def probe_prediction() -> fw.Prediction:
    p = fw.Prediction()
    p.initial["kept"] = (fw.exact(3), "keep")
    p.emit(0, "out", fw.exact(1.5), "echo")
    p.emit(1, "out", fw.ANY, "quiet", fw.NEVER)
    p.emit(2, "out", fw.exact(2.0), "maybe", fw.MAY)
    p.emit(3, "out", fw.ANY, "either", fw.OPEN)
    p.store(1, "kept", fw.exact(4), "keep")
    return p


def seen(events: dict, stored: dict | None = None, initial: str = "3") -> fw.Observed:
    return fw.Observed({"kept": initial},
                       {k: {"out": v} for k, v in events.items()}, stored or {1: {"kept": "4"}})


def check(observed: fw.Observed):
    return fw.compare(Probe(random.Random(0), CLOCK), probe_prediction(), observed, 5)


def test_agreement_counts_one_observation_per_rule_decision() -> None:
    mismatches, hits = check(seen({0: ["1.5"]}))
    assert mismatches == []
    # echo once; quiet once; keep twice (initial + stored); the absent optional event and the
    # open tick once each; tick 4 silent.
    assert dict(hits) == {"echo": 1, "quiet": 1, "keep": 2, "open:maybe": 1, "open:either": 1,
                          fw.SILENT: 1}


def test_an_optional_event_that_is_sent_is_checked_under_its_rule() -> None:
    mismatches, hits = check(seen({0: ["1.5"], 2: ["2"]}))
    assert mismatches == []
    assert hits["maybe"] == 1 and "open:maybe" not in hits


@pytest.mark.parametrize(
    ("events", "stored", "initial", "rule", "what"),
    [
        ({0: ["1.6"]}, None, "3", "echo", "event"),                 # wrong value
        ({}, None, "3", "echo", "event"),                           # missing event
        ({0: ["1.5", "1.5"]}, None, "3", fw.SILENT, "event"),       # one event too many
        ({0: ["1.5"], 1: ["0"]}, None, "3", "quiet", "event"),      # forbidden event
        ({0: ["1.5"], 4: ["9"]}, None, "3", fw.SILENT, "event"),    # event with no cause
        ({0: ["1.5"]}, {1: {"kept": "5"}}, "3", "keep", "stored"),  # wrong stored value
        ({0: ["1.5"]}, None, "2", "keep", "initial"),               # wrong initial value
        ({0: ["nonsense"]}, None, "3", "echo", "event"),            # unreadable value
    ],
)
def test_each_kind_of_difference_is_reported(events, stored, initial, rule, what) -> None:
    mismatches, _ = check(seen(events, stored, initial))
    assert [(m.rule, m.what) for m in mismatches] == [(rule, what)]


def test_open_and_optional_outcomes_are_never_differences() -> None:
    for events in ({0: ["1.5"], 2: ["2"]}, {0: ["1.5"], 3: ["7", "8", "9"]}):
        mismatches, _ = check(seen(events))
        assert mismatches == []



def test_an_optional_event_sent_with_another_value_differs_under_its_rule() -> None:
    mismatches, hits = check(seen({0: ["1.5"], 2: ["2.5"]}))
    assert [(m.rule, m.tick, m.expected, m.actual) for m in mismatches] == [
        ("maybe", 2, "2 or no event", "2.5")]
    assert hits["maybe"] == 1


def test_falsifying_a_rule_makes_an_agreeing_run_differ() -> None:
    model = Probe(random.Random(0), CLOCK)
    agreeing = seen({0: ["1.5"], 2: ["2"]})
    original = probe_prediction()
    for rule in ("echo", "quiet", "keep", "maybe"):
        p = original.copy_for_falsification()
        assert fw.break_rule(model, p, rule) > 0
        mismatches, _ = fw.compare(model, p, agreeing, 5)
        assert mismatches and all(m.rule == rule for m in mismatches), rule
    assert fw.compare(model, original, agreeing, 5)[0] == []
    p = original.copy_for_falsification()
    assert fw.break_rule(model, p, "either") == 0, "an open rule decides nothing to falsify"


def test_an_optional_event_no_case_sends_cannot_fail(monkeypatch) -> None:
    """Falsifying a rule that only allows events changes nothing when none is sent."""
    def run(_runner, _clock, cases, *_args):
        events = {0: ["1.5"]}
        return [{"initial": {f"{name}.kept": "3"},
                 "ticks": [{"tick": k, "events": [(f"{name}.out", v) for v in events.get(k, [])],
                            "changes": [(f"{name}.kept", "4")] if k == 1 else []}
                           for k in range(CLOCK.ticks)]}
                for name, _, _ in cases]

    monkeypatch.setattr(fw, "run_scenes", run)
    caught, missed, unsent = fw.selfcheck_seed("bin", Probe, 0, 2, Path("."))
    assert {"echo", "quiet", "keep"} <= caught
    assert "maybe" in missed and unsent == {"maybe"}


def test_an_open_field_leaves_its_tick_s_other_fields_falsifiable() -> None:
    class Pair(Probe):
        outputs = {"out": "SFFloat", "other": "SFFloat"}

    model = Pair(random.Random(0), CLOCK)
    p = fw.Prediction()
    p.emit(0, "out", fw.exact(1.5), "echo")
    p.emit(0, "other", fw.ANY, "either", fw.OPEN)
    assert fw.break_rule(model, p, "echo") == 1
    mismatches, _ = fw.compare(model, p, seen({0: ["1.5"]}), 5)
    assert [m.rule for m in mismatches] == ["echo"]


def test_relative_events_use_watched_values_from_the_same_tick() -> None:
    model = Probe(random.Random(0), CLOCK)
    p = fw.Prediction()
    want = fw.Relative((("kept", "SFInt32"),), lambda count: fw.exact(count / 2))
    p.emit(1, "out", want, "echo")
    both = seen({1: ["2"]}, {1: {"kept": "4"}})
    assert fw.compare(model, p, both, 4)[0] == []
    missing = seen({1: ["2"]}, {1: {}})
    assert "kept" in fw.compare(model, p, missing, 4)[0][0].expected
    assert fw.break_rule(model, p, "echo") == 1
    assert fw.compare(model, p, both, 4)[0][0].rule == "echo"


def test_frame_checks_use_the_named_placement_and_falsify() -> None:
    class FeedProbe(Probe):
        feed_ticks = (0,)
        mesh_ticks = (1,)

    model = FeedProbe(random.Random(0), CLOCK)
    script = fw.scenario_text(CLOCK, [("N1", model, []), ("N2", model, [])])
    assert script.count("at 0.0 feed") == 1
    assert script.count("at 0.0625 mesh") == 1
    observed = fw.observe({
        "initial": {}, "ticks": [],
        "feeds": [{"tick": 0, "feed": {"items": {
            "N1": {"boundsMin": [0, 0, 0]}, "N1_Part": {"boundsMin": [1, 0, 0]},
            "N2_Part": {"boundsMin": [5, 0, 0]},
        }}}],
        "meshes": [{"tick": 1, "items": {"N1_Part": {"positions": [1, 0, 0]}}}],
    }, "N1", set())
    p = fw.Prediction()
    p.frames[0] = [
        fw.FrameCheck("", "echo", "root at the origin", lambda item: item["boundsMin"][0] == 0),
        fw.FrameCheck("Part", "echo", "child at x=1", lambda item: item["boundsMin"][0] == 1),
        fw.FrameCheck("Unknown", "either", "no sample", lambda item: None if not item else False),
    ]
    p.frames[1] = [
        fw.FrameCheck("Part", "echo", "vertex at x=1",
                      lambda item: item["positions"] == [1, 0, 0], "mesh"),
    ]
    failures, hits = fw.compare(model, p, observed, 2)
    assert failures == [] and hits["echo"] == 3 and hits["open:either"] == 1
    assert fw.break_rule(model, p, "echo") == 3
    assert len(fw.compare(model, p, observed, 2)[0]) == 3


@pytest.mark.parametrize("name", sorted(MODELS))
def test_every_checked_rule_can_be_falsified_somewhere(name: str) -> None:
    """Each non-open rule decides at least one prediction over a few seeds."""
    cls = MODELS[name]
    left = {rid for rid, rule in cls.rules.items() if rule.kind != "open"}
    for seed in range(40):
        if not left:
            break
        for model in fw.build_cases(cls, seed, 25)[1]:
            for rid in list(left):
                if fw.break_rule(model, model.predict(model.sends), rid):
                    left.discard(rid)
    assert not left, f"{name}: no generated case reaches {sorted(left)}"


# ------------------------------------------------- values worked out by hand
# Each expectation below is computed from the clause's formula, not from a run.


def value(want: fw.Want):
    assert len(want.values) == 1
    return want.values[0]


def test_text_length_and_maxextent_use_the_major_axis() -> None:
    natural = [(1.0, 2.0), (1.0, 4.0), (1.0, 6.0)]
    # Vertical: requested 8, the second line keeps 4, and the missing
    # third length keeps 6. maxExtent 4 halves every major dimension.
    lines = text.ExpectedLines(1, 3, (8.0, 0.0), 4.0)
    assert value(lines(natural, natural)) == [(1.0, 4.0), (1.0, 2.0), (1.0, 3.0)]


def test_text_block_spacing_and_minor_alignment() -> None:
    font = text.Font(True, True, True, 2.0, 1.5, ("", "MIDDLE"))
    block = text.ExpectedBlock(font)
    # Three horizontal lines of height 2 have baselines 3 apart.
    size = value(block([(2.0, 2.0), (3.0, 2.0), (4.0, 2.0)]))
    assert size == (4.0, 8.0)
    assert value(text.ExpectedOrigin(font)(size, (0.0, 0.0, 0.0))) == (0.0, 4.0, 0.0)


def test_text_vertical_alignment_uses_both_direction_flags() -> None:
    font = text.Font(False, False, False, 1.0, 1.0, ("END", "BEGIN"))
    # Columns advance left. The first column's right edge is 0. Characters
    # advance upwards, so END puts the top of every column at 0.
    assert value(text.ExpectedOrigin(font)((5.0, 6.0), (0.0, 0.0, 0.0))) == (-5.0, 0.0, 0.0)


def test_particle_ramp_interpolates_hsv_and_holds_the_last_key() -> None:
    assert particles.ramp(0.0, 0.5) == (1.0, 0.0, 0.0, 1.0)
    assert particles.ramp(0.25, 0.5) == (1.0, 1.0, 0.0, 1.0)
    assert particles.ramp(0.75, 0.5) == (0.0, 1.0, 0.0, 1.0)


def test_particle_source_support_is_tighter_than_a_bounding_box() -> None:
    assert particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.0]}}, True)
    assert not particles.Particles.simplex({"particles": {"positions": [0.6, 0.6, 0.0]}}, True)
    assert particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.4]}})
    assert not particles.Particles.simplex({"particles": {"positions": [0.2, 0.3, 0.6]}})


def test_particle_acceleration_cannot_exceed_the_steady_wind_speed() -> None:
    # With acceleration 2, age 0.25 reaches 0.5 and age 0.75 reaches the cap 1.
    snapshot = {"particles": {"ages": [0.25, 0.75], "velocities": [0.5, 0, 0, 1, 0, 0]}}
    assert particles.Particles.accelerates(snapshot, 2.0, 1.0)
    assert not particles.Particles.accelerates(snapshot, 2.0)
    assert particles.Particles.accelerates({}, 2.0) is None


def test_linear_interpolation_19_2_2() -> None:
    m = instance(interpolation.ScalarInterpolator)
    key, kv = [0.0, 0.5, 1.0], [0.0, 10.0, 0.0]
    assert m.evaluate(key, kv, 0.25) == (fw.exact(5.0, scale=64.0), "between")
    assert m.evaluate(key, kv, 0.5) == (fw.exact(10.0, scale=64.0), "at-key")
    assert m.evaluate(key, kv, -1.0)[1] == "clamp-low"
    assert value(m.evaluate(key, kv, 7.0)[0]) == 0.0
    # A key given twice is a step: either value is allowed exactly there, and
    # each side of it interpolates towards its own value.
    step, sv = [0.0, 0.5, 0.5, 1.0], [0.0, 1.0, 5.0, 6.0]
    want, rule = m.evaluate(step, sv, 0.5)
    assert (want.values, rule) == ((1.0, 5.0), "repeated-key")
    assert value(m.evaluate(step, sv, 0.25)[0]) == 0.5
    assert value(m.evaluate(step, sv, 0.75)[0]) == 5.5


def test_color_interpolates_in_hsv_19_4_1() -> None:
    m = instance(interpolation.ColorInterpolator)
    # Red (hue 0) to blue (hue 240): the shorter way round passes magenta (300),
    # not green (120), and an RGB blend would give (0.5, 0, 0.5).
    want, rule = m.evaluate([0.0, 1.0], [(1.0, 0.0, 0.0), (0.0, 0.0, 1.0)], 0.5)
    assert rule == "between"
    assert value(want) == pytest.approx((1.0, 0.0, 1.0))


def test_orientation_takes_the_shortest_path_19_4_6() -> None:
    m = instance(interpolation.OrientationInterpolator)
    y0, y90 = (0.0, 1.0, 0.0, 0.0), (0.0, 1.0, 0.0, math.pi / 2)
    assert fw.same("SFRotation", value(m.evaluate([0.0, 1.0], [y0, y90], 0.5)[0]),
                   (0.0, 1.0, 0.0, math.pi / 4), 2e-5, 1.0)
    # 0 to 270 degrees is 90 degrees the other way: halfway is -45, not 135.
    y270 = (0.0, 1.0, 0.0, 3 * math.pi / 2)
    assert fw.same("SFRotation", value(m.evaluate([0.0, 1.0], [y0, y270], 0.5)[0]),
                   (0.0, 1.0, 0.0, -math.pi / 4), 2e-5, 1.0)


def test_normals_follow_the_arc_19_4_5() -> None:
    m = instance(interpolation.NormalInterpolator)
    want, _ = m.evaluate([0.0, 1.0], [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0)], 0.5)
    r = math.sqrt(0.5)
    assert value(want)[0] == pytest.approx((r, r, 0.0))      # a chord midpoint has length 0.707


def test_spline_with_given_velocities_is_the_hermite_cubic_19_2_4() -> None:
    m = instance(interpolation.SplineScalarInterpolator)
    st = {"key": [0.0, 1.0], "keyValue": [0.0, 1.0], "keyVelocity": [0.0, 0.0],
          "closed": False, "normalizeVelocity": False}
    for s in (0.25, 0.5, 0.75):
        want, rules = m.evaluate(st, s)
        assert value(want) == pytest.approx(3 * s * s - 2 * s ** 3)      # h01 with zero tangents
        assert "given-velocity" in rules
    # Unit end velocities over a unit interval reproduce the straight line.
    st["keyVelocity"] = [1.0, 1.0]
    assert value(m.evaluate(st, 0.3)[0]) == pytest.approx(0.3)


def test_ease_in_ease_out_19_4_4() -> None:
    eased = interpolation.EaseInEaseOut.eased
    assert eased(0.5, 0.0, 0.0) == (0.5, ["constant"])                   # no easing: identity
    # easeOut 0.5, easeIn 0.5: t = 1, parabola u^2 / 0.5 then its mirror.
    assert eased(0.25, 0.5, 0.5)[0] == pytest.approx(0.125)
    assert eased(0.75, 0.5, 0.5)[0] == pytest.approx(0.875)
    assert eased(0.5, 0.5, 0.5)[0] == pytest.approx(0.5)
    # A pair summing above 1 is scaled to sum to 1 first.
    assert eased(0.25, 1.0, 1.0) == (pytest.approx(0.125), ["ease-out", "rescale"])


def test_sequencer_selection_30_2_4() -> None:
    select = event_utilities.SequencerModel.select
    key = [0.0, 0.25, 0.25, 0.5, 1.0, 1.0]
    assert select(key, -1.0) == ([0], "interval")
    assert select(key, 0.1) == ([0], "interval")
    assert select(key, 0.25) == ([1], "repeated-key")
    assert select(key, 0.3) == ([2], "interval")
    assert select(key, 0.5) == ([3], "interval")
    assert select(key, 1.0) == ([4, 5], "last-repeated")
    assert select(key, 2.0) == ([5], "past-last-repeated")
    assert select(key[:5], 2.0) == ([4], "interval")


def test_time_sensor_fraction_8_4_1() -> None:
    f = time_models.fraction_at
    assert f(10.0, 10.0, 2.0) == 0.0          # at startTime
    assert f(10.5, 10.0, 2.0) == 0.25
    assert f(12.0, 10.0, 2.0) == 1.0          # a cycle's end is 1, not 0
    assert f(13.0, 10.0, 2.0) == 0.5
    assert f(14.0, 10.0, 2.0) == 1.0


def test_nurbs_curve_point_and_tangent_27_2_3() -> None:
    # A quadratic with clamped knots is the Bezier arc (1-t)^2 P0 + 2t(1-t) P1 + t^2 P2.
    pts, ones = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (1.0, 1.0, 0.0)], [1.0, 1.0, 1.0]
    U = [0.0, 0.0, 0.0, 1.0, 1.0, 1.0]
    C, dC = nurbs.curve_at(pts, ones, U, 3, 0.5)
    assert C == pytest.approx((0.75, 0.25, 0.0))
    assert xm.normalize(dC) == pytest.approx(xm.normalize((1.0, 1.0, 0.0)))   # (P1-P0) + (P2-P1)
    assert xm.normalize(nurbs.curve_at(pts, ones, U, 3, 0.0)[1]) == pytest.approx((1.0, 0.0, 0.0))
    # Homogeneous control points (finding NRB-4): the middle point is w (1, 1),
    # and the curve is the unit quarter circle.
    w = math.sqrt(0.5)
    arc = [(1.0, 0.0, 0.0), (w, w, 0.0), (0.0, 1.0, 0.0)]
    assert nurbs.curve_at(arc, [1.0, w, 1.0], U, 3, 0.5)[0] == pytest.approx((w, w, 0.0))
    # 27.4.7: the fraction is the knot parameter, so knots on [0, 2] and a
    # fraction of 1 give half of a straight segment.
    line = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0)]
    assert nurbs.curve_at(line, [1.0, 1.0], [0.0, 0.0, 2.0, 2.0], 2, 1.0)[0] == pytest.approx(
        (2.0, 0.0, 0.0))
    assert nurbs.clamp_to_domain([0.0, 0.0, 2.0, 2.0], 2, 1, 3.0) == (2.0, True)


def test_nurbs_knot_vectors_27_2_3() -> None:
    assert nurbs.knot_candidates([], 3, 3) == (
        [[0.0, 0.0, 0.0, 1.0, 1.0, 1.0], [0.0, 0.2, 0.4, 0.6, 0.8, 1.0]], True)
    assert nurbs.knot_candidates([0.0, 0.0, 1.0, 1.0], 2, 2) == ([[0.0, 0.0, 1.0, 1.0]], False)
    assert nurbs.knot_candidates([1.0, 0.0, 1.0, 1.0], 2, 2) is None            # decreasing
    assert nurbs.knot_candidates([0.0, 1.0, 1.0, 1.0, 2.0, 3.0], 3, 3) is None   # interior run of 3
    assert nurbs.snap_to_knot([0.0, 0.0, 0.8, 1.0, 1.0], 1, 3, xm.f32(0.8)) == 0.8


def test_nurbs_surface_point_and_ccw_normal_27_4_9() -> None:
    quad = [(0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (1.0, 1.0, 0.0)]
    U = [0.0, 0.0, 1.0, 1.0]
    S, Su, Sv = nurbs.surface_at(quad, [1.0] * 4, U, U, 2, 2, 2, 2, 0.25, 0.75)
    assert S == pytest.approx((0.25, 0.75, 0.0))
    # The quad (u,v), (u-1,v), (u-1,v-1), (u,v-1) runs counter-clockwise seen
    # from +Z, so that is the normal's side.
    assert xm.normalize(nurbs.cross(Su, Sv)) == pytest.approx((0.0, 0.0, 1.0))
    w = math.sqrt(0.5)
    turns = nurbs.Turns((nurbs.rotation_onto((0.0, 0.0, 1.0), (1.0, 0.0, 0.0)),))
    assert turns.accepts("SFRotation", (0.0, 1.0, 0.0, math.pi / 2))
    assert turns.accepts("SFRotation", (w, 0.0, w, math.pi))     # another roll, same tangent
    assert not turns.accepts("SFRotation", (1.0, 0.0, 0.0, math.pi / 2))


def test_hsv_round_trip_and_slerp_endpoints() -> None:
    for rgb in ((1.0, 0.0, 0.0), (0.25, 0.5, 0.75), (0.2, 0.2, 0.2), (0.0, 0.0, 0.0)):
        assert xm.hsv_to_rgb(xm.rgb_to_hsv(rgb)) == pytest.approx(rgb)
    a, b = xm.quat((0.0, 0.0, 1.0, 0.3)), xm.quat((1.0, 0.0, 0.0, 1.1))
    assert xm.quat_slerp(a, b, 0.0) == pytest.approx(a)
    assert xm.quat_slerp(a, b, 1.0) == pytest.approx(b)


def test_box_texture_coordinates_13_3_1() -> None:
    tc = pointing.box_texcoord
    half = (1.0, 2.0, 0.5)
    # Front (+Z), seen from +Z with +Y up: s follows +X, t follows +Y.
    assert tc((0.5, -1.0, 0.5), half, (2, 1)) == pytest.approx((0.75, 0.25))
    # Back (-Z), seen from -Z: s follows -X.
    assert tc((0.5, -1.0, -0.5), half, (2, -1)) == pytest.approx((0.25, 0.25))
    # Right (+X), seen from +X: s follows -Z.
    assert tc((1.0, 0.0, 0.25), half, (0, 1)) == pytest.approx((0.25, 0.5))
    # Left (-X), seen from -X: s follows +Z.
    assert tc((-1.0, 0.0, 0.25), half, (0, -1)) == pytest.approx((0.75, 0.5))
    # Top (+Y), seen from above with -Z up: s follows +X, t follows -Z.
    assert tc((-0.5, 2.0, -0.25), half, (1, 1)) == pytest.approx((0.25, 0.75))
    # Bottom (-Y), seen from below with +Z up: t follows +Z.
    assert tc((-0.5, -2.0, -0.25), half, (1, -1)) == pytest.approx((0.25, 0.25))


def test_rays_pick_the_nearest_box_20_2_3() -> None:
    sensed = pointing.Box((2.0, 2.0, 2.0), pointing.transform((0, 0, 0), (0, 1, 0, math.pi / 2),
                                                                (1.0, 1.0, 2.0)))
    # Rotated a quarter turn about Y and stretched along local Z, the box spans x in [-2, 2].
    hit = pointing.pick(sensed, [], (5.0, 0.5, 0.0), (-1.0, 0.0, 0.0))
    assert hit.over and hit.t == pytest.approx(3.0)
    assert hit.face == (2, 1) and hit.local == pytest.approx((0.0, 0.5, 1.0))
    blocker = pointing.Box((1.0, 1.0, 1.0), pointing.transform((3.0, 0.5, 0.0), (0, 0, 1, 0),
                                                                 (1.0, 1.0, 1.0)))
    blocked = pointing.pick(sensed, [blocker], (5.0, 0.5, 0.0), (-1.0, 0.0, 0.0))
    assert not blocked.over and blocked.robust
    assert not pointing.pick(sensed, [], (5.0, 3.0, 0.0), (-1.0, 0.0, 0.0)).over
    # A bearing along an edge of the box is not robust, so the generator draws another.
    assert not pointing.pick(sensed, [], (5.0, 1.0, 0.0), (-1.0, 0.0, 0.0)).robust


def test_field_coverage_names_each_models_node_and_fields() -> None:
    from tests import spec_models
    covered = spec_models.field_coverage()
    assert covered["IntegerTrigger"]["set_boolean"] == ["IntegerTrigger"]
    assert covered["PointLight"]["attenuation"] == ["LitFace"]
    for name, cls in MODELS.items():
        for fname in cls.covers:
            sub, _, bare = fname.rpartition(".")
            node = cls.parts[sub] if sub else (cls.root or cls.node)
            assert name in covered[node][bare], (name, fname)


# ------------------------------------------------- a runner without a backend


def oracle_args(**given):
    import argparse
    values = dict(cmd="run", runner="runner", renderer=None, models=None, requires=None,
                  seeds=2, first=0, batch=3, jobs=1, report=None, repro=None)
    return argparse.Namespace(**{**values, **given})


def test_a_model_the_runner_cannot_run_is_skipped_and_said_so(monkeypatch, capsys) -> None:
    from scripts import spec_oracle as oracle

    def no_backend(*_args, **_kwargs):
        raise fw.Skipped("the runner has no physics backend")

    monkeypatch.setattr(fw, "run_seed", no_backend)
    monkeypatch.setattr(fw, "selfcheck_seed", no_backend)
    models = {"IntegerTrigger": MODELS["IntegerTrigger"]}
    report: dict[str, dict] = {}
    assert oracle.run_behaviour(oracle_args(), models, report, None) == 0
    out = capsys.readouterr().out
    assert "skip IntegerTrigger: the runner has no physics backend" in out
    assert "0 models, 0 cases" in out and "(1 models skipped)" in out
    assert report["IntegerTrigger"]["skipped"] == "the runner has no physics backend"
    # Asked for by --requires, a model that cannot run fails the run.
    assert oracle.run_behaviour(oracle_args(requires="physics"), models, {}, None) == 1
    assert "FAIL IntegerTrigger: the runner has no physics backend" in capsys.readouterr().out


def test_requires_selects_the_models_that_need_a_backend(monkeypatch) -> None:
    from scripts import spec_oracle as oracle

    assert MODELS["TimeSensor"].requires == ()
    with pytest.raises(SystemExit, match="no selected model requires scriptEngine"):
        oracle.families(oracle_args(requires="scriptEngine"))
    monkeypatch.setattr(MODELS["TimeSensor"], "requires", ("scriptEngine",))
    behaviour, pixel, geometry = oracle.families(oracle_args(requires="scriptEngine"))
    assert list(behaviour) == ["TimeSensor"] and pixel == {} and geometry == {}
    behaviour, _, _ = oracle.families(oracle_args(requires="physics"))
    assert behaviour and all("physics" in cls.requires for cls in behaviour.values())
    behaviour, _, geometry = oracle.families(oracle_args())
    assert geometry, "without --requires the geometry models run with the runner"
    assert len(behaviour) == len(MODELS), "without --requires every model is selected"
# ------------------------------------------------------------ key devices


def outs_at(p: fw.Prediction, tick: int, field: str) -> list[tuple]:
    return [(o.want.values, o.rule, o.presence) for o in p.events.get(tick, []) if o.field == field]


def test_an_absolute_tolerance_replaces_the_relative_one() -> None:
    near = fw.exact((1.0, 2.0, 3.0), atol=1e-3)
    assert near.accepts("SFVec3f", (1.0009, 2.0, 3.0))
    assert not near.accepts("SFVec3f", (1.0011, 2.0, 3.0))
    late = fw.exact(1000.0, atol=1e-4)
    assert late.accepts("SFTime", 1000.00009)
    assert not late.accepts("SFTime", 1000.00011)
    # Without atol a time compares within 8 ulp.
    assert not fw.exact(1000.0).accepts("SFTime", 1000.00009)
    # Falsification moves a value past the bound.
    assert not near.accepts("SFVec3f", fw._perturbed("SFVec3f", (1.0, 2.0, 3.0), near))
    assert not late.accepts("SFTime", fw._perturbed("SFTime", 1000.0, late))


def test_a_string_is_the_runner_s_text() -> None:
    assert fw.decode("SFString", "a界") == "a界"
    assert fw.decode("SFString", "") == ""
    assert fw.encode("SFString", "x y") == "x y"
    assert fw.same("SFString", "ab", "ab", 2e-5, 1.0)
    assert not fw.same("SFString", "ab", "a", 2e-5, 1.0)


def test_a_string_sensor_builds_deletes_and_terminates_21_4_2() -> None:
    model = instance(keys.StringSensor)
    model.enabled0 = {"": True, "Peer": False, "Keys": False}
    model.deletion0 = {"": True, "Peer": True}
    sends = [fw.act(1, "key-char a down"), fw.act(2, "key-char a up"),
             fw.act(3, "key-char \u754c down"), fw.act(4, "key-delete"), fw.act(5, "key-enter")]
    p = model.predict(sends)
    assert outs_at(p, 1, "enteredText") == [(("a",), "entered", fw.MUST)]
    assert outs_at(p, 1, "isActive") == [((True,), "begin", fw.MUST)]
    assert outs_at(p, 2, "enteredText") == [((), "release-silent", fw.NEVER)]
    assert outs_at(p, 3, "enteredText") == [(("a\u754c",), "entered", fw.MUST)]
    assert outs_at(p, 3, "isActive") == [((), "mid-string", fw.NEVER)]
    # Deletion takes the whole UTF-8 character.
    assert outs_at(p, 4, "enteredText") == [(("a",), "delete", fw.MUST)]
    assert outs_at(p, 5, "finalText") == [(("a",), "final", fw.MUST)]
    assert outs_at(p, 5, "enteredText") == [((), "final-reset", fw.NEVER)]
    assert outs_at(p, 5, "isActive") == [((False,), "terminate", fw.MUST)]
    # The disabled Peer hears none of it.
    assert outs_at(p, 1, "Peer.enteredText") == [((), "disabled", fw.NEVER)]


def test_enabling_a_key_sensor_hands_the_keyboard_over_21_2() -> None:
    model = instance(keys.KeySensor)
    model.enabled0 = {"": True, "Peer": False, "Text": False}
    model.deletion0 = {"Text": True}
    p = model.predict([fw.Send(1, "Peer.set_enabled", "SFBool", True),
                       fw.act(2, "key-action 13 down"), fw.act(3, "key-action 13 up")])
    assert outs_at(p, 1, "enabled") == [((False,), "exclusive", fw.MUST)]
    assert outs_at(p, 1, "Peer.enabled") == [((True,), "echo", fw.MUST)]
    assert outs_at(p, 1, "Peer.isActive") == [((True,), "enable-active", fw.MUST)]
    assert outs_at(p, 2, "actionKeyPress") == [((), "disabled", fw.NEVER)]
    assert outs_at(p, 2, "Peer.actionKeyPress") == [((13,), "action-press", fw.MUST)]
    assert outs_at(p, 3, "Peer.actionKeyRelease") == [((13,), "action-release", fw.MUST)]
    assert outs_at(p, 3, "Peer.isActive") == [((False,), "release-inactive", fw.MUST)]


def test_a_proximity_sensor_times_its_edges_along_the_motion_22_4_1() -> None:
    model = instance(envsensors.ProximitySensor)
    model.frame_t, model.frame_r, model.frame_s = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1, 1, 1)
    model.frame = pointing.transform(model.frame_t, model.frame_r, model.frame_s)
    model.to_sensor = pointing.invert(model.frame)
    model.center, model.size, model.enabled = (0.0, 0.0, 0.0), (2.0, 2.0, 2.0), True
    still, turned = (0.0, 0.0, 1.0, 0.0), (0.0, 1.0, 0.0, 0.5)
    p = model.predict([
        fw.act(0, envsensors.pose_text((0.0, 0.0, 5.0), still)),
        fw.act(1, envsensors.pose_text((0.0, 0.0, 0.0), still)),
        fw.act(2, envsensors.pose_text((0.0, 0.0, 0.0), turned)),
        fw.act(3, envsensors.pose_text((0.0, 0.0, -5.0), turned)),
        fw.Send(4, "set_center", "SFVec3f", (0.0, 0.0, -5.0)),
    ])
    dt = 1.0 / CLOCK.fps
    assert outs_at(p, 0, "isActive") == []
    # From z = 5 to z = 0 the line meets the face z = 1 at 4/5 of the way.
    assert outs_at(p, 1, "isActive") == [((True,), "enter", fw.MUST)]
    assert value(next(o.want for o in p.events[1] if o.field == "enterTime")) == \
        pytest.approx(CLOCK.time(0) + 0.8 * dt)
    assert outs_at(p, 1, "position_changed") == [(((0.0, 0.0, 0.0),), "enter-pose", fw.MUST)]
    # A head turn changes the orientation only.
    assert outs_at(p, 2, "position_changed") == [((), "per-field", fw.NEVER)]
    assert outs_at(p, 2, "orientation_changed")[0][1:] == ("pose", fw.MUST)
    # From z = 0 to z = -5 the line leaves through z = -1 at 1/5 of the way.
    assert value(next(o.want for o in p.events[3] if o.field == "exitTime")) == \
        pytest.approx(CLOCK.time(2) + 0.2 * dt)
    assert outs_at(p, 3, "orientation_changed")[0][1:] == ("exit-pose", fw.MAY)
    # The box moved onto the still viewer: entered now, with the whole pose.
    assert outs_at(p, 4, "isActive") == [((True,), "region", fw.MUST)]
    assert value(next(o.want for o in p.events[4] if o.field == "enterTime")) == CLOCK.time(4)
    assert outs_at(p, 4, "orientation_changed")[0][1:] == ("region", fw.MUST)


def test_a_transform_sensor_reports_its_target_in_its_own_frame_22_4_2() -> None:
    model = instance(envsensors.TransformSensor)
    still = (0.0, 0.0, 1.0, 0.0)
    model.frame_t, model.frame_r, model.frame_s = (0.0, 0.0, 0.0), still, 1.0
    model.holder_t, model.holder_r, model.half = (0.0, 0.0, 0.0), still, 0.0
    model.center, model.size, model.enabled = (1.0, 0.0, 0.0), (2.0, 2.0, 2.0), True
    model.target_t, model.target_r = (5.0, 0.0, 0.0), still
    turned = (0.0, 1.0, 0.0, 0.5)
    p = model.predict([
        fw.Send(1, "Target.set_translation", "SFVec3f", (1.0, 0.5, 0.0)),
        fw.Send(2, "Target.set_rotation", "SFRotation", turned),
        fw.Send(3, "set_center", "SFVec3f", (1.0, 0.0, 5.0)),
    ])
    assert outs_at(p, 0, "isActive") == []
    # An empty Transform is the point at its origin.
    assert outs_at(p, 1, "isActive") == [((True,), "point-target", fw.MUST)]
    assert outs_at(p, 1, "enterTime") == [((CLOCK.time(1),), "event-time", fw.MUST)]
    # Not measured from center.
    assert outs_at(p, 1, "position_changed") == [(((1.0, 0.5, 0.0),), "enter-pose", fw.MUST)]
    assert outs_at(p, 2, "position_changed") == [((), "per-field", fw.NEVER)]
    assert outs_at(p, 2, "orientation_changed")[0][1:] == ("pose", fw.MUST)
    # The box moved off the target: nothing about the pose changed.
    assert outs_at(p, 3, "isActive") == [((False,), "region", fw.MUST)]
    assert outs_at(p, 3, "exitTime") == [((CLOCK.time(3),), "event-time", fw.MUST)]
    assert outs_at(p, 3, "position_changed")[0][1:] == ("exit-pose", fw.MAY)


def test_a_visibility_sensor_sees_ahead_and_not_behind_22_4_3() -> None:
    model = instance(envsensors.VisibilitySensor)
    for d in ((0.0, 0.0, -1.0), (1.0, 0.0, 0.0), (0.0, 0.6, 0.8), (0.0, 0.0, 1.0)):
        r = envsensors.looking_along(d, 0.3)
        assert xm.rotate(xm.quat(r), (0.0, 0.0, -1.0)) == pytest.approx(d, abs=1e-6)
    model.frame_t, model.frame_r, model.frame_s = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), 1.0
    box = ((0.0, 0.0, -5.0), (1.0, 1.0, 1.0))
    ahead, behind = (0.0, 0.0, 1.0, 0.0), (0.0, 1.0, 0.0, math.pi)
    assert model.seen((0.0, 0.0, 0.0), ahead, *box) is True
    assert model.seen((0.0, 0.0, 0.0), behind, *box) is False
    # Turned 30 degrees, beyond 80% of half the 45 degree field of view: undecided.
    assert model.seen((0.0, 0.0, 0.0), (0.0, 1.0, 0.0, math.pi / 6), *box) is None
    # A box with no volume has no effect on the view.
    assert model.seen((0.0, 0.0, 0.0), ahead, (0.0, 0.0, -5.0), (1.0, 0.0, 1.0)) is False


def damper(order: int, tau: float, tol: float) -> fw.Model:
    model = instance(followers.ScalarDamper)
    model.order, model.tau, model.tolerance = order, tau, tol
    model.initial_value = model.initial_destination = 0.0
    return model


def test_a_damper_tests_the_end_before_each_step_39_3_2() -> None:
    a = math.exp(-1.0)   # tau is one frame
    p = damper(1, 1.0 / CLOCK.fps, 0.1).predict([fw.Send(1, "set_destination", "SFFloat", 1.0)])
    assert outs_at(p, 0, "value_changed") == [((0.0,), "init-same", fw.MUST)]
    assert outs_at(p, 1, "isActive") == [((True,), "start", fw.MUST)]
    assert outs_at(p, 1, "value_changed") == []   # nothing to send: silent
    for k, want in ((2, 1 - a), (3, 1 - a * a), (4, 1 - a ** 3)):
        assert value(next(o.want for o in p.events[k] if o.field == "value_changed")) == \
            pytest.approx(want)
    # Before the fourth step the difference a^3 = 0.0498 is within 0.1.
    assert outs_at(p, 5, "value_changed") == [((1.0,), "end", fw.MUST)]
    assert outs_at(p, 5, "isActive") == [((False,), "end", fw.MUST)]


def test_a_damper_follows_the_destination_received_earlier_39_2() -> None:
    a = math.exp(-1.0)
    p = damper(1, 1.0 / CLOCK.fps, 0.001).predict([
        fw.Send(1, "set_destination", "SFFloat", 1.0),
        fw.Send(3, "set_destination", "SFFloat", 3.0),
        fw.Send(5, "set_value", "SFFloat", -1.0),
    ])
    # The step into tick 3 still chases 1; the one into tick 4 chases 3.
    at3 = value(next(o.want for o in p.events[3] if o.field == "value_changed"))
    assert at3 == pytest.approx(1 - a * a)
    assert value(next(o.want for o in p.events[4] if o.field == "value_changed")) == \
        pytest.approx(3 + (at3 - 3) * a)
    # set_value stops the transition; the next tick restarts it from -1.
    assert outs_at(p, 5, "value_changed") == [((-1.0,), "set-value", fw.MUST)]
    assert outs_at(p, 5, "isActive") == [((False,), "set-value-stop", fw.MUST)]
    assert outs_at(p, 6, "isActive") == [((True,), "set-value-restart", fw.MUST)]
    assert value(next(o.want for o in p.events[6] if o.field == "value_changed")) == \
        pytest.approx(3 - 4 * a)


def test_a_chaser_adds_overlapping_transitions_39_3_1() -> None:
    model = instance(followers.ScalarChaser)
    model.duration, model.initial_value, model.initial_destination = 0.5, 0.0, 0.0
    dt = 1.0 / CLOCK.fps
    p = model.predict([fw.Send(1, "set_destination", "SFFloat", 1.0),
                       fw.Send(5, "set_destination", "SFFloat", 3.0)])
    r = followers.chaser_r
    assert outs_at(p, 1, "isActive") == [((True,), "start", fw.MUST)]
    # Tick 6: one transition of 1 is 5/8 through, the second of 2 is 1/8 through.
    assert value(next(o.want for o in p.events[6] if o.field == "value_changed")) == \
        pytest.approx(r(5 * dt / 0.5) + 2 * r(dt / 0.5))
    # duration after the last event the output is the destination.
    assert outs_at(p, 13, "value_changed") == [((3.0,), "end", fw.MUST)]
    assert outs_at(p, 13, "isActive") == [((False,), "end", fw.MUST)]


def test_a_paused_time_sensor_freezes_its_clock_8_2_4_4() -> None:
    model = instance(timepause.TimeSensorPause)
    model.interval, model.loop, model.start = 1.0, True, CLOCK.time(0)
    dt = 1.0 / CLOCK.fps
    p = model.predict([fw.Send(4, "set_pauseTime", "SFTime", CLOCK.time(8)),
                       fw.Send(10, "set_resumeTime", "SFTime", CLOCK.time(12))])
    assert outs_at(p, 8, "isPaused") == [((True,), "pause", fw.MUST)]
    assert p.stored[8]["pauseTime"][0].values == (CLOCK.time(8),)
    assert outs_at(p, 10, "fraction_changed") == []          # paused: silent
    assert outs_at(p, 12, "isPaused") == [((False,), "resume", fw.MUST)]
    # The clock stood at 8 ticks for the 4 ticks paused.
    assert outs_at(p, 12, "fraction_changed") == [((8 * dt,), "resume-continue", fw.MUST)]
    assert outs_at(p, 13, "fraction_changed") == [((9 * dt,), "run", fw.MUST)]
    assert outs_at(p, 13, "time") == [((CLOCK.time(13),), "run", fw.MUST)]


def test_a_line_pick_reports_each_crossing_in_sensor_coordinates_38_4_1() -> None:
    model = instance(picking.LinePickSensor)
    model.n, model.half, model.pos = 2, [(0.5, 0.5, 0.5)] * 2, [(0.0, 0.0, 0.0), (3.0, 0.0, 0.0)]
    model.frame_t, model.frame_r, model.frame_s = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (2.0,) * 3
    model.sort, model.line = "ALL_SORTED", [(-1.0, 0.0, 0.0), (1.0, 0.0, 0.0)]   # x -2..2 in world
    p = model.predict([fw.Send(2, "T1.set_translation", "SFVec3f", (0.0, 5.0, 0.0))])
    assert outs_at(p, 0, "S.isActive") == [((True,), "active", fw.MUST)]
    # The box at the origin, entered and left; points and normals in the sensor's (halved) frame.
    assert outs_at(p, 0, "S.pickedPoint") == [(([(-0.25, 0.0, 0.0), (0.25, 0.0, 0.0)],), "point", fw.MUST)]
    assert outs_at(p, 0, "S.pickedNormal") == [(([(-1.0, 0.0, 0.0), (1.0, 0.0, 0.0)],), "normal", fw.MUST)]
    # The box moved off the segment at tick 2 is reported at tick 3: nothing picked.
    assert outs_at(p, 3, "S.isActive") == [((False,), "active", fw.MUST)]
    assert outs_at(p, 3, "S.pickedPoint") == [(([],), "clear", fw.MUST)]


def test_binding_stack_7_2_2() -> None:
    bind = binding.apply_bind
    start = (("viewpoint", ("A", "B")),)              # B on top
    # TRUE to a node below the top moves it up and pushes the top down.
    state, changes, rule = bind(start, "A", "viewpoint", True)
    assert (state, rule) == ((("viewpoint", ("B", "A")),), "bind")
    assert [(n, b) for n, b, _, _ in changes] == [("B", False), ("A", True)]
    assert bind(start, "B", "viewpoint", True)[1:] == ([], "bind-top")
    # FALSE to the top pops it; the next node becomes bound.
    state, changes, rule = bind(start, "B", "viewpoint", False)
    assert (state, rule) == ((("viewpoint", ("A",)),), "unbind")
    assert [(n, b) for n, b, _, _ in changes] == [("B", False), ("A", True)]
    # FALSE below the top removes silently; FALSE to a node not in it is ignored.
    assert bind(start, "A", "viewpoint", False) == ((("viewpoint", ("B",)),), [], "remove")
    assert bind(start, "C", "viewpoint", False)[1:] == ([], "ignore")
    # Popping the last node leaves the stack empty and binds nothing.
    assert bind((("fog", ("F",)),), "F", "fog", False)[0] == (("fog", ()),)


def test_viewpoint_navigation_info_follows_its_viewpoint_23_3_1() -> None:
    m = instance(binding.ViewpointBinding)
    m.order = ["N0", "N1", "B0", "B1", "B2", "B3", "X0"]
    m.links = {"B1": "N1"}
    # Read: B0 and N0 are first; B0 names no NavigationInfo.
    sends = [fw.Send(2, "B1.set_bind", "SFBool", True),     # N1 follows B1 up
             fw.Send(5, "B0.set_bind", "SFBool", True),     # B1 pushed down: N1 leaves
             fw.Send(8, "N0.set_bind", "SFBool", False)]    # N0 popped: stack empty
    p = m.predict(sends)
    assert p.initial["B0.isBound"][0] == fw.exact(True)
    assert p.initial["N0.isBound"][0] == fw.exact(True)
    got = {(k, o.field): (o.want.values, o.rule) for k, outs in p.events.items() for o in outs
           if o.presence == fw.MUST and o.field.endswith("isBound")}
    assert got[(2, "N0.isBound")] == ((False,), "push-down")
    assert got[(2, "N1.isBound")] == ((True,), "bind")
    assert got[(5, "N1.isBound")] == ((False,), "unbind")
    assert got[(5, "N0.isBound")] == ((True,), "pop")
    assert got[(8, "N0.isBound")] == ((False,), "unbind")
    assert (8, "N1.isBound") not in got


def _cascade(routes: list[tuple[str, str, str, str]]) -> cascade.EventCascade:
    m = instance(cascade.EventCascade)
    m.init = {"T0": False, "T1": False, "I0": 3, "I1": 0}
    m.routes = [cascade.Route(s, o, d, i, o, i) for s, o, d, i in routes]
    m.leaving = m._from()
    return m


def _outs(p: fw.Prediction, tick: int) -> dict[str, list[tuple]]:
    got: dict[str, list[tuple]] = {}
    for o in p.events.get(tick, []):
        got.setdefault(o.field, []).append((o.presence, o.want.values, o.rule))
    return got


def test_cascade_loop_sends_each_event_once_4_4_8_4() -> None:
    m = _cascade([("F0", "inputNegate", "F1", "set_boolean"),
                  ("F1", "inputNegate", "F0", "set_boolean")])
    got = _outs(m.predict([fw.Send(1, "F0.set_boolean", "SFBool", True)]), 1)
    assert got["F0.inputTrue"] == [(fw.MUST, (True,), "filter"), (fw.NEVER, (), "loop")]
    assert got["F0.inputNegate"] == [(fw.MUST, (False,), "filter"), (fw.NEVER, (), "loop")]
    assert got["F1.inputFalse"] == [(fw.MUST, (False,), "route")]
    assert got["F1.inputNegate"] == [(fw.MUST, (True,), "route")]
    assert got["F1.inputTrue"] == [(fw.NEVER, (), "filter")]


def test_cascade_fan_in_processes_both_events_4_4_8_5() -> None:
    m = _cascade([("F0", "inputTrue", "F1", "set_boolean"),
                  ("F0", "inputNegate", "F1", "set_boolean")])
    p = m.predict([fw.Send(2, "F0.set_boolean", "SFBool", True)])
    got = _outs(p, 2)
    assert got["F1.inputTrue"][0][:2] == (fw.MUST, (True,))
    assert got["F1.inputFalse"][0][:2] == (fw.MUST, (False,))
    # One inputNegate, with the value of whichever event came first or last.
    assert got["F1.inputNegate"] == [(fw.MUST, (False, True), "once"), (fw.NEVER, (), "once")]
    assert any("fan-in" in o.also for o in p.events[2] if o.field == "F1.inputFalse")


def test_cascade_redundant_route_is_ignored_4_4_8_2() -> None:
    m = _cascade([("F0", "inputTrue", "T0", "set_boolean"),
                  ("F0", "inputTrue", "T0", "set_boolean")])
    p = m.predict([fw.Send(0, "F0.set_boolean", "SFBool", True)])
    assert _outs(p, 0)["T0.toggle"] == [(fw.MUST, (True,), "route")]
    assert p.stored[0]["T0.toggle"] == (fw.exact(True), "redundant")


def test_geodetic_conversions_25_2_4() -> None:
    a, inv_f = geospatial.ELLIPSOIDS["WE"]
    assert geospatial.gd_to_gc(0.0, 0.0, 0.0) == pytest.approx((a, 0.0, 0.0))
    assert geospatial.gd_to_gc(90.0, 0.0, 10.0) == pytest.approx(
        (0.0, 0.0, a * (1 - 1 / inv_f) + 10.0), abs=1e-6)
    # On the central meridian at the equator a UTM coordinate is the false easting.
    assert geospatial.gd_to_utm(0.0, 3.0, 31, False) == pytest.approx((0.0, 500000.0), abs=1e-6)
    for lat, lon, zone in [(37.5, -122.2, 10), (-33.9, 151.2, 56), (64.1, -21.9, 27)]:
        north, east = geospatial.gd_to_utm(lat, lon, zone, lat < 0)
        assert geospatial.utm_to_gd(north, east, zone, lat < 0) == pytest.approx((lat, lon), abs=1e-8)
        assert geospatial.wm_to_gd(*geospatial.gd_to_wm(lat, lon)) == pytest.approx((lat, lon))


def test_geo_value_is_local_to_the_geo_origin_25_2_5() -> None:
    m = instance(geospatial.GeoPositionInterpolator)
    m.system = geospatial.GeoSystem("GD", ("GD", "longitude_first"), longitude_first=True)
    origin = geospatial.gd_to_gc(45.0, 7.0, 0.0)
    m.origin, m.rotate_y_up = (geospatial.GeoSystem("GC", ("GC",)), origin), False
    m.key, m.key_value = [0.0, 1.0], [(7.0, 45.0, 0.0), (7.2, 45.2, 100.0)]
    p = m.predict([fw.Send(0, "set_fraction", "SFFloat", 0.5)])
    geo, local = (o for o in p.events[0])
    assert (geo.rule, local.rule) == ("between", "local-gd")
    assert geo.want.values == ((7.1, 45.1, 50.0),)
    gc = geospatial.gd_to_gc(45.1, 7.1, 50.0)
    assert local.want.values == (tuple(xm.f32(g - o) for g, o in zip(gc, origin)),)
    assert local.want.accepts("SFVec3f", tuple(c + 1e-4 for c in local.want.values[0]))
    assert not local.want.accepts("SFVec3f", tuple(c + 0.5 for c in local.want.values[0]))


def test_a_navigation_model_installs_navigation() -> None:
    clock = fw.Clock(8, 0.0, 4)
    m = instance(navigation.FlyNavigation)
    assert "navigation" in fw.scenario_text(clock, [("N", m, m.sends)]).splitlines()
    plain = instance(navigation.LodLevels)
    assert "navigation" not in fw.scenario_text(clock, [("N", plain, plain.sends)]).splitlines()


def test_fly_travel_and_type_list_23_4_4() -> None:
    assert navigation.first_type(["fly", "HOVER_x", "NONE", "FLY"]) == "NONE"
    assert navigation.first_type(["any"]) == "ANY"
    m = instance(navigation.FlyNavigation)
    m.types, m.speed, m.scale = ["FLY"], 2.0, 2.0
    m.translation, m.rotation = (0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0)
    m.position, m.orientation = (0.0, 0.0, 5.0), (0.0, 0.0, 1.0, 0.0)
    p = m.predict([fw.act(2, "nav-move 1 0 0"), fw.act(4, "nav-move 0 0 0")])
    moves = {k: o.want.values[0] for k, outs in p.events.items() for o in outs
             if k and o.field == "P.position_changed" and o.presence == fw.MUST}
    # 2 m/s, scaled by 2, for 1/16 s a tick: a quarter metre at ticks 2 and 3.
    assert moves == {2: pytest.approx((0.0, 0.0, 9.75)), 3: pytest.approx((0.0, 0.0, 9.5))}


def test_collision_contact_tick_and_scaled_radius_23_4_2() -> None:
    m = instance(navigation.CollisionEvents)
    m.variant, m.speed, m.radius, m.scale = "hit", 2.0, 0.5, 2.0
    m.release = 12
    # 2 m/s scaled by 2 is a quarter metre a tick at 16 fps; the radius is 1 m.
    m.face = 1.0 + 2.5 * 0.25
    p = m.predict(m.sends)
    times = {k: o.want.values[0] for k, outs in p.events.items() for o in outs
             if o.field == "C.collideTime" and o.presence == fw.MUST}
    # Held from tick 2, the face is 1.625 ahead: 1.375 after one step, 1.125
    # after two, 0.875 after three, so the third step (tick 4) comes within 1.
    assert times == {4: CLOCK.time(4)}
    m.variant, m.face = "load", 0.5      # inside the 1 m radius at load
    p = m.predict(m.sends)
    assert [k for k, outs in p.events.items() for o in outs
            if o.field == "C.collideTime" and o.presence == fw.MUST] == [0]


def test_switch_traverses_only_its_choice_10_4_3() -> None:
    m = instance(grouping.SwitchChoice)
    m.choice, m.offset = 1, (0.0, 0.0, 0.0)
    at = {j: m.ray((grouping.SPACING * j, 0.0, 10.0)) for j in range(3)}
    empty = m.ray(grouping.EMPTY)
    sends = [fw.act(2, at[1]), fw.act(3, empty), fw.Send(3, "S.whichChoice", "SFInt32", "3"),
             fw.act(4, at[1]), fw.act(5, empty), fw.Send(5, "B.set_boolean", "SFBool", "true")]
    p = m.predict(sends)
    over = {(k, o.field): o.want.values for k, outs in p.events.items() for o in outs
            if o.field.endswith("isOver") and o.presence == fw.MUST}
    # Over the chosen box, then off it; whichChoice 3 is past the last child.
    assert over == {(2, "T1.isOver"): (True,), (3, "T1.isOver"): (False,)}
    assert [o.want.values for o in p.events[3] if o.field == "S.whichChoice"] == [(3,)]
    assert [o.want.values for o in p.events[5] if o.field == "B.toggle"] == [(True,)]


def test_linear_transition_from_the_bind_23_4_4() -> None:
    assert navigation.transition_of(["SLIDE_x", "teleport", "TELEPORT"]) == "TELEPORT"
    assert navigation.transition_of([]) == "LINEAR"
    m = instance(navigation.ViewpointTransition)
    m.types, m.duration, m.jump = ["LINEAR"], 0.25, True
    m.a_pos, m.a_yaw, m.t_pos, m.t_yaw = (0.0, 0.0, 10.0), 0.0, (0.0, 0.0, 0.0), 0.0
    m.b_pos, m.b_yaw = (8.0, 0.0, 10.0), 0.0
    p = m.predict([fw.Send(2, "B.set_bind", "SFBool", "true")])
    moves = {k: o.want.values[0] for k, outs in p.events.items() for o in outs
             if k and o.field == "P.position_changed" and o.presence == fw.MUST}
    # A quarter second at 16 fps is four ticks: 2 m a tick from the bind at tick 2.
    assert moves == {k: pytest.approx((2.0 * (k - 2), 0.0, 10.0)) for k in (3, 4, 5, 6)}
    done = [k for k, outs in p.events.items() for o in outs
            if o.field == "N.transitionComplete" and o.presence == fw.MUST]
    assert done == [6]


def test_billboard_turns_local_x_with_its_z_23_4_1() -> None:
    # About +Y, a viewer on +X turns local Z to +X, so local X goes to -Z.
    assert grouping.billboard_x((0.0, 1.0, 0.0), (5.0, 2.0, 0.0), (0.0, 1.0, 0.0)) == \
        pytest.approx((0.0, 0.0, -1.0))
    # About +X, local X stays put whatever the viewer.
    assert grouping.billboard_x((1.0, 0.0, 0.0), (1.0, 5.0, 0.0), (0.0, 1.0, 0.0)) == \
        pytest.approx((1.0, 0.0, 0.0))
    # 0 0 0: Z at the viewer, Y the viewer's up; a viewer on +X gives X = -Z.
    assert grouping.billboard_x((0.0, 0.0, 0.0), (5.0, 0.0, 0.0), (0.0, 1.0, 0.0)) == \
        pytest.approx((0.0, 0.0, -1.0))


def test_a_model_skips_a_runner_built_without_its_backend() -> None:
    class NeedsPhysics(Probe):
        requires = ("physics",)

    fw.check_backends(NeedsPhysics, {"physics": True})
    fw.check_backends(Probe, {})
    with pytest.raises(fw.Skipped, match="without physics"):
        fw.check_backends(NeedsPhysics, {"physics": False})
    with pytest.raises(fw.Skipped, match="without physics"):
        fw.check_backends(NeedsPhysics, {})


def test_a_model_s_files_are_written_beside_its_scene(tmp_path) -> None:
    # A newline in the path exercises the single-launch fallback on POSIX.
    if os.name == "posix":
        tmp_path = tmp_path / "single\nlaunch"
        tmp_path.mkdir()
    runner = tmp_path / "runner.sh"
    # A runner that reports the files it finds beside the scene as its initial values.
    runner.write_text('#!/bin/sh\nd=$(dirname "$1")\nprintf \'{"initial": {"files": "%s"}, '
                      '"ticks": []}\' "$(cd "$d" && ls | tr \'\\n\' \' \')"\n')
    runner.chmod(0o755)
    out = fw.run_runner(str(runner), "<X3D/>", "", tmp_path, "S-1", {"N0-child.x3d": "<X3D/>"})
    assert out["initial"]["files"].split() == ["N0-child.x3d", "S-1.scenario", "S-1.x3d"]
    assert (tmp_path / "S-1" / "N0-child.x3d").read_text() == "<X3D/>"


@pytest.fixture
def batch_runner(tmp_path):
    if os.name != "posix":
        pytest.skip("batch runner uses POSIX pipes")
    runner = tmp_path / "runner"
    runner.write_text('''#!/usr/bin/env python3
import json
import os
from pathlib import Path
import shlex
import sys
import time

assert sys.argv[1:] == ["--batch"]
for line in sys.stdin:
    scene, scenario = map(Path, shlex.split(line))
    mode = scenario.read_text()
    if mode == "error":
        reply = {"status": 7, "error": "invalid scenario"}
    elif mode == "crash":
        sys.exit("runner crashed")
    elif mode == "timeout":
        print('{"result":', end="", flush=True)
        time.sleep(60)
    else:
        reply = {"result": {"pid": os.getpid(), "scene": scene.read_text()}}
    print(json.dumps(reply), flush=True)
''')
    runner.chmod(0o755)

    def run(scenario: str = "", scene: str = "<X3D/>") -> dict:
        return fw.run_runner(str(runner), scene, scenario, tmp_path, 'space " and \\')

    yield run
    fw._worker_runner(str(runner)).close()


def test_batch_runner_reuses_process_after_a_case_error(batch_runner) -> None:
    first = batch_runner()
    with pytest.raises(fw.RunnerError, match="exited 7: invalid scenario"):
        batch_runner("error")
    scene = "<X3D>" + " " * 150_000 + "</X3D>"
    assert batch_runner(scene=scene) == {"pid": first["pid"], "scene": scene}


def test_batch_runner_restarts_after_a_crash(batch_runner) -> None:
    first = batch_runner()
    with pytest.raises(fw.RunnerError, match="exited 1: runner crashed"):
        batch_runner("crash")
    assert batch_runner()["pid"] != first["pid"]


def test_batch_runner_reaps_timed_out_process_before_next_case(batch_runner, monkeypatch) -> None:
    first = batch_runner()
    with monkeypatch.context() as patch:
        patch.setattr(fw, "_RUNNER_TIMEOUT", 0.1)
        with pytest.raises(fw.RunnerError, match="within 0.1 s and will restart"):
            batch_runner("timeout")
    with pytest.raises(ChildProcessError):
        os.waitpid(first["pid"], os.WNOHANG)
    assert batch_runner()["pid"] != first["pid"]


def test_files_must_be_plain_names_of_their_instance() -> None:
    class Leaky(fw.Model):
        def files(self, name):
            return {f"../{name}-x.x3d": ""}

    class Clashing(fw.Model):
        def files(self, name):
            return {"shared.x3d": ""}

    for cls in (Leaky, Clashing):
        with pytest.raises(ValueError):
            fw.case_files("N3", object.__new__(cls))
    m = instance(networking.InlineLoad)
    assert sorted(fw.case_files("N3", m)) == ["N3-a.x3d", "N3-b.x3d"]


def test_inline_routes_through_its_import_until_unloaded_9_4_2() -> None:
    m = instance(networking.InlineLoad)
    m.keys, m.alias, m.load, m.url = {"a": 3, "b": 5}, False, True, "a"
    sends = [fw.Send(1, "F.set_boolean", "SFBool", True),
             fw.Send(2, "K.set_integerKey", "SFInt32", 60),
             fw.Send(3, "F.set_boolean", "SFBool", True),
             fw.act(4, 'send {name}_I.url "{name}-b.x3d"'),
             fw.Send(5, "F.set_boolean", "SFBool", True),
             fw.Send(6, "I.load", "SFBool", False),
             fw.Send(7, "F.set_boolean", "SFBool", True)]
    p = m.predict(sends)
    got = {k: (o.want.values[0], o.rule, o.presence) for k, outs in p.events.items()
           for o in outs if o.field == "R.integerKey"}
    # The file's key, the key set on the imported node (30.4.6 sends it), the
    # kept key, the new file's key after the url change, then nothing.
    assert got == {1: (3, "pass", fw.MUST), 2: (60, "pass", fw.MUST), 3: (60, "keep", fw.MUST),
                   5: (5, "pass", fw.MUST), 7: (0, "unloaded", fw.NEVER)}
    assert "fresh" in [o for o in p.events[5] if o.field == "R.integerKey"][0].also


def test_loadsensor_reports_all_loaded_or_one_failed_9_4_3() -> None:
    assert networking.LoadSensorWatch.outcome(["ok", "ok"]) == "ok"
    assert networking.LoadSensorWatch.outcome(["ok", "fail"]) == "fail"
    assert networking.LoadSensorWatch.outcome(["idle", "fail"]) == "fail"
    assert networking.LoadSensorWatch.outcome(["ok", "idle"]) is None
    m = instance(networking.LoadSensorWatch)
    m.url, m.load = ["ok0", "none"], [True, False]
    p = m.predict([fw.Send(6, "I1.load", "SFBool", True)])
    first = {o.field: o.want.values[0] for o in p.events[0] if o.presence == fw.MUST}
    # Only the sensor on the loaded Inline has its outcome at the first tick.
    assert first == {"S0.isLoaded": True, "S0.progress": 1.0, "S0.loadTime": CLOCK.time(0)}
    # I1 fails: its sensor and the sensor on both report the failure.
    late = p.stored[6 + networking.WINDOW]
    assert late["S1.isLoaded"][0].values == (False,)
    assert late["S2.isLoaded"][0].values == (False,)
    assert late["S0.isLoaded"][0].values == (True,)


def test_orientation_coordinate_and_texcoord_followers_39() -> None:
    from tests.spec_models import followers

    # OrientationDamper (§39.4.6): order=1 slerp from 0 to pi/2 about +Y, tau=0.25, dt=0.125.
    od = instance(followers.OrientationDamper)
    od.order, od.tau, od.tolerance = 1, 0.25, 0.01
    od.initial_value = (0.0, 1.0, 0.0, 0.0)
    od.initial_destination = (0.0, 1.0, 0.0, math.pi / 2)
    p = od.predict([])
    alpha = math.exp(-(1.0 / od.clock.fps) / od.tau)
    got1 = [o.want.values[0] for o in p.events[1] if o.field == "value_changed"][0]
    assert got1[3] == pytest.approx((math.pi / 2) * (1.0 - alpha), abs=1e-6)

    # OrientationChaser (§39.4.5): two overlapping taps of +pi/2 about +Y at t=0 and t=0.5 with dur=1.
    oc = instance(followers.OrientationChaser)
    oc.duration = 1.0
    oc.initial_value = (0.0, 1.0, 0.0, 0.0)
    oc.initial_destination = (0.0, 1.0, 0.0, math.pi / 2)
    t_mid = oc.clock.fps // 2
    p_oc = oc.predict([fw.Send(t_mid, "set_destination", "SFRotation", (0.0, 1.0, 0.0, math.pi))])
    got_oc = [o.want.values[0] for o in p_oc.events[t_mid] if o.field == "value_changed"][0]
    assert got_oc[3] == pytest.approx(math.pi / 4, abs=1e-6)

    # CoordinateDamper & TexCoordChaser2D: MFVec3f / MFVec2f end test uses max Euclidean over elements.
    cd = instance(followers.CoordinateDamper)
    cd.length, cd.order, cd.tau, cd.tolerance = 2, 1, 0.25, 0.5
    cd.initial_value = [(0.0, 0.0, 0.0), (0.0, 0.0, 0.0)]
    cd.initial_destination = [(0.1, 0.0, 0.0), (1.0, 0.0, 0.0)]
    assert cd.dist(cd.initial_value, cd.initial_destination)[1] == pytest.approx(1.0)

    td = instance(followers.TexCoordChaser2D)
    td.length, td.duration = 2, 1.0
    td.initial_value = [(0.0, 0.0), (1.0, 1.0)]
    td.initial_destination = [(2.0, 0.0), (1.0, 3.0)]
    p_td = td.predict([])
    got_td = [o.want.values[0] for o in p_td.events[t_mid] if o.field == "value_changed"][0]
    for g, e in zip(got_td, [(1.0, 0.0), (1.0, 2.0)]):
        assert g == pytest.approx(e, abs=1e-6)


def test_pick_object_type_and_geometry_38() -> None:
    from tests.spec_models import picking

    assert not picking.match_object_type(("ALL", "NONE"), ("TERRAIN",), "MATCH_ANY")
    assert picking.match_object_type(("TERRAIN", "WATER"), ("ALL",), "MATCH_ONLY_ONE")
    assert picking.match_object_type(("TERRAIN", "WATER"), ("TERRAIN",), "MATCH_ANY")
    assert not picking.match_object_type(("TERRAIN", "WATER"), ("TERRAIN",), "MATCH_EVERY")
    assert picking.match_object_type(("TERRAIN", "WATER"), ("TERRAIN", "WATER", "WALL"), "MATCH_EVERY")
    assert not picking.match_object_type(("TERRAIN", "WATER"), ("TERRAIN", "WATER"), "MATCH_ONLY_ONE")
    assert picking.match_object_type(("TERRAIN", "WATER"), ("WATER",), "MATCH_ONLY_ONE")

    assert picking.box_sdf((0.0, 0.0, 0.0), (1.0, 2.0, 3.0)) == pytest.approx(-1.0)
    assert picking.box_sdf((4.0, 0.0, 0.0), (1.0, 2.0, 3.0)) == pytest.approx(3.0)
    assert picking.cylinder_sdf((0.0, 0.0, 0.0), 2.0, 2.0) == pytest.approx(-1.0)
    assert picking.cone_sdf((0.0, 0.0, 0.0), 3.0, 4.0) < 0.0
    assert picking.cone_sdf((0.0, 3.0, 0.0), 3.0, 4.0) == pytest.approx(1.0)

    # PointPickSensor: point at (0, 0, 0) in sensor at (1, 0, 0) hits Box at (1, 0, 0),
    # and reports (0, 0, 0) in sensor-local space.
    pt = instance(picking.PointPickSensor)
    pt.frame_t, pt.frame_r, pt.frame_s = (1.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0)
    pt.pos = [(1.0, 0.0, 0.0), (10.0, 0.0, 0.0), (20.0, 0.0, 0.0)]
    pt.half = [(1.0, 1.0, 1.0)] * 3
    pt.points = [(0.0, 0.0, 0.0)]
    pt.enabled, pt.pg_pickable = True, True
    pt.sensor_obj, pt.pg_obj, pt.criterion = ("ALL",), ("ALL",), "MATCH_ANY"
    assert pt.hits(pt.points, pt.pos, True) == [[(0.0, 0.0, 0.0)]]
    # PickableGroup.pickable FALSE blocks T3.
    pt.pos = [(10.0, 0.0, 0.0), (10.0, 0.0, 0.0), (1.0, 0.0, 0.0)]
    assert pt.hits(pt.points, pt.pos, False) == []

    # PrimitivePickSensor: Cone with apex at (0, 1, 0) and base at (0, -1, 0), r=1.
    prim = instance(picking.PrimitivePickSensor)
    prim.prim, prim.prim_r, prim.prim_h = "Cone", 1.0, 2.0
    prim.frame_t, prim.frame_r, prim.frame_s = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0)
    prim.target_r = [0.5, 0.5]
    prim.sensor_obj, prim.pg_obj, prim.criterion = ("ALL",), ("ALL",), "MATCH_ANY"
    assert prim.hits([(0.0, 1.2, 0.0), (10.0, 0.0, 0.0)], True) is True
    assert prim.hits([(0.0, 2.0, 0.0), (10.0, 0.0, 0.0)], True) is False

    # VolumePickSensor: octahedron |x|+|y|+|z| <= 1, target box half=0.25.
    vol = instance(picking.VolumePickSensor)
    vol.shape, vol.vol_half = "octahedron", (1.0, 1.0, 1.0)
    vol.frame_t, vol.frame_r, vol.frame_s = (0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0)
    vol.target_half = [(0.25, 0.25, 0.25), (0.25, 0.25, 0.25)]
    vol.sensor_obj, vol.pg_obj, vol.criterion = ("ALL",), ("ALL",), "MATCH_ANY"
    assert vol.hits([(0.0, 0.0, 0.0), (10.0, 0.0, 0.0)], True) is True
    assert vol.hits([(3.0, 0.0, 0.0), (10.0, 0.0, 0.0)], True) is False


def test_external_prototype_selects_and_initializes_its_implementation() -> None:
    from tests.spec_models.statements import ExternalPrototype

    model = instance(ExternalPrototype)
    model.keys = [19, 37, 41]
    model.named, model.missing_first, model.initial = True, True, None
    event, = model.predict(model.sends).events[3]
    assert event.want.values == (37,)
    assert event.rule == "named-definition"
    assert "url-fallback" in event.also
    model.named = False
    event, = model.predict(model.sends).events[3]
    assert event.want.values == (19,)
    model.initial = 100
    event, = model.predict(model.sends).events[3]
    assert event.want.values == (100,)


def test_inline_length_unit_shows_enter_and_leave() -> None:
    from tests.spec_models.statements import InlineLengthUnit

    model = instance(InlineLengthUnit)
    events = model.predict(model.sends).events
    assert events[2][0].want.values == (False,)
    assert events[3][0].want.values == (True,)


def test_anchor_fragment_stays_unbound_without_activation() -> None:
    from tests.spec_models.statements import AnchorFragment

    model = instance(AnchorFragment)
    model.empty, model.shadow = False, True
    want, rule = model.predict(model.sends).stored[5]["V.isBound"]
    assert want.values == (True,)
    assert rule == "proto-hidden"
    want, _ = model.predict([]).stored[5]["V.isBound"]
    assert want.values == (False,)

def test_physics_contact_trace_retains_node_names() -> None:
    from tests.spec_models.physics import CollisionActivity

    model = instance(CollisionActivity)
    model.sends = [fw.Send(4, "B.set_position", "SFVec3f", (0.75, 0.0, 0.0))]
    want, rule = model.predict(model.sends).stored[5]["C.contacts"]
    assert rule == "contact-record"
    assert want.accepts("MFNode", fw.decode("MFNode", "Contact"))
    assert not want.accepts("MFNode", fw.decode("MFNode", "Sphere"))
    assert not want.accepts("MFNode", fw.decode("MFNode", ""))


def test_physics_auto_disable_waits_for_the_quiet_interval() -> None:
    from tests.spec_models.physics import AutoDisableMotion

    model = instance(AutoDisableMotion)
    model.body_auto_disable = model.collection_auto_disable = True
    model.speed = 0.015625
    prediction = model.predict([])
    assert prediction.stored[2]["B.linearVelocity"][0].values == ((0.015625, 0, 0),)
    assert prediction.stored[model.clock.ticks - 1]["B.linearVelocity"][0].values == ((0, 0, 0),)
    model.collection_auto_disable = False
    assert model.predict([]).stored[model.clock.ticks - 1]["B.linearVelocity"][1] == "no-auto-disable"


def test_hanim_nested_pose_applies_child_then_joint_then_humanoid():
    child = hanim.Pose(translation=(1, 0, 0))
    parent = hanim.Pose(translation=(2, 0, 0), angle=math.pi / 2)
    humanoid = hanim.Pose(translation=(1, 0, 0), angle=math.pi / 2, scale=(2, 0.5, 1))
    assert humanoid.point(parent.point(child.point((0, 0, 0)))) == pytest.approx((0.5, 4, 0))
    pivoted = hanim.Pose(center=(2, 0, 0), angle=math.pi / 2)
    assert pivoted.point((3, 0, 0)) == pytest.approx((2, 1, 0))


def test_hanim_displacers_sum_on_the_base_coordinate():
    points = [(0, 0, 0), (2, 0, 0), (0, 1, 0)]
    offsets = [([0, 2], [(1, -2, 0), (0, 0, 2)]), ([0], [(2, 0, 1)])]
    assert hanim.displaced(points, offsets, (0.5, -0.5)) == [(-0.5, -1, -0.5), (2, 0, 0), (0, 1, 1)]
    assert points == [(0, 0, 0), (2, 0, 0), (0, 1, 0)]


def test_hanim_motion_wraps_and_applies_named_channels():
    model = hanim.HAnimMotion(random.Random(0), fw.Clock(8, 0, 10))
    model.enabled = model.in_humanoid = True
    model.values = [(4, 10), (5, 20), (6, 30)]
    model.duration = 0.25
    model.increment, model.loop, model.child_channel = 1, True, False
    predicted = model.predict([])
    assert predicted.stored[4]["Motion.frameIndex"][0].values == (2,)
    assert predicted.stored[4]["Motion.elapsedTime"][0].values == (0.5,)
    assert predicted.stored[4]["Root.translation"][0].values == ((30, 0, 0),)
    assert predicted.stored[4]["Child.translation"][0].values == ((0, 0, 0),)
    assert predicted.stored[6]["Motion.frameIndex"][0].values == (0,)

    model.increment = 0
    predicted = model.predict([
        fw.Send(1, "Motion.previous", "SFBool", True),
        fw.Send(2, "Motion.next", "SFBool", False),
        fw.Send(4, "Motion.next", "SFBool", True),
    ])
    assert predicted.stored[1]["Motion.frameIndex"][0].values == (2,)
    assert predicted.stored[2]["Motion.frameIndex"][0].values == (2,)
    assert predicted.stored[4]["Motion.frameIndex"][0].values == (0,)


def test_hanim_placement_check_reads_its_own_shape():
    result = {"initial": {}, "ticks": [{"tick": 0, "events": [], "changes": []}],
              "feeds": [{"tick": 0, "feed": {"items": {
                  "N0_Face": {"origin": [1, 2, 3]},
                  "N1_Face": {"origin": [4, 5, 6]},
              }}}]}
    actual = fw.observe(result, "N0", set())
    check = hanim.feed_vector("Face", "origin", (1, 2, 3), "joint-hierarchy")
    assert check.check(actual.frames["feed", 0]["Face"])
    assert not check.check({})


# --------------------------------------------------------------- sound


def test_clip_cycle_uses_pitch_and_ignores_changes_while_active() -> None:
    clock = fw.Clock(8, 0.0, 36)
    model = sound.AudioClipTimeline(random.Random(0), clock)
    model.start_tick = 4
    model.kind, model.duration, model.initial_pitch = "finite", 1.0, 1.0
    model.stop_tick = model.pause_tick = None
    p = model.predict([fw.Send(1, "Clip.pitch", "SFFloat", 2.0),
                       fw.Send(5, "Clip.pitch", "SFFloat", 4.0)])
    assert outs_at(p, 0, "Clip.duration_changed") == [((1.0,), "duration", fw.MUST)]
    assert outs_at(p, 4, "Clip.isActive") == [((True,), "activate", fw.MUST)]
    assert outs_at(p, 5, "Clip.pitch") == []
    assert p.stored[5]["Clip.pitch"][0].values == (2.0,)
    assert outs_at(p, 8, "Clip.isActive") == [((False,), "cycle", fw.MUST)]


def test_sound_ray_from_focus_and_decibel_attenuation() -> None:
    assert sound.ellipsoid_radius(10, 5, 1) == pytest.approx(10)
    assert sound.ellipsoid_radius(10, 5, -1) == pytest.approx(5)
    assert sound.ellipsoid_radius(10, 5, 0) == pytest.approx(20 / 3)
    inner, outer = (2, 1), (10, 5)
    assert sound.sound_attenuation(6, 1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(3, -1, inner, outer) == pytest.approx(1 / math.sqrt(10))
    assert sound.sound_attenuation(1.5, 0, inner, outer) == pytest.approx(10 ** (-1 / 32))
    assert sound.sound_attenuation(11, 1, inner, outer) == 0


def test_spatial_sound_distance_curves_at_three_reference_distances() -> None:
    assert sound.spatial_attenuation("LINEAR", 6, 2, 10, 1) == pytest.approx(0.5)
    assert sound.spatial_attenuation("INVERSE", 6, 2, 10, 1) == pytest.approx(1 / 3)
    assert sound.spatial_attenuation("EXPONENTIAL", 6, 2, 10, 2) == pytest.approx(1 / 9)


def test_dis_mode_transition_flips_only_the_old_and_new_roles() -> None:
    from tests.spec_models.dis import EspduMode

    model = instance(EspduMode)
    model.mode = "standAlone"
    prediction = model.predict([fw.Send(2, "set_networkMode", "SFString", "networkReader")])
    events = {event.field: event for event in prediction.events[2]}
    assert events["isStandAlone"].want.values == (False,)
    assert events["isNetworkReader"].want.values == (True,)
    assert events["isNetworkWriter"].presence == fw.MAY
    assert prediction.stored[3]["isActive"][0].values == (False,)


def test_volume_placement_models_scaled_and_translated_bounds() -> None:
    from tests.spec_models.volume import VolumePlacement

    model = instance(VolumePlacement)
    model.centre, model.scale, model.initial = (3, 2, -1), (2, 0.5, 1), (2, 4, 6)
    local, world = model.predict([]).frames[0]
    sample = {"boundsMin": [-1, -2, -3], "boundsMax": [1, 2, 3],
              "worldMin": [1, 1, -4], "worldMax": [5, 3, 2]}
    assert local.check(sample) and world.check(sample)
    assert model.predict(model.sends).frames[3][0].check({})

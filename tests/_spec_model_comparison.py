from __future__ import annotations

import math
import random
from pathlib import Path

import pytest

from tests._spec_test_detail import CLOCK, MODELS, Probe, probe_prediction
from tests.spec_models import framework as fw
from tests.spec_models import x3dmath as xm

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

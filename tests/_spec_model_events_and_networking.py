from __future__ import annotations

from tests._spec_test_detail import CLOCK, instance
from tests.spec_models import (
    cascade,
    networking,
    prototypes,
    scripting,
)
from tests.spec_models import framework as fw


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


def test_script_values_colour_and_vector_results_19777_1() -> None:
    assert scripting.hue_colour(120, 1, 0.5) == (0, 0.5, 0)
    assert scripting.hue_colour(30, 1, 1) == (1, 0.5, 0)
    m = instance(scripting.ScriptValues)
    m.rule, m.type, m.width = "arithmetic", "SFVec3f", 3
    got = _outs(m.predict([fw.Send(1, "S.put", "MFFloat", [3, 0, 1])]), 1)
    assert got["S.report"][0][1][0][:2] == [1, 3]
    # The cross product of (3, 0, 1) and (1, 2, -2).
    assert got["S.echo"][0][1][0][-3:] == [-2, 7, 6]


def test_script_scene_services_follow_the_edits_19777_1() -> None:
    m = instance(scripting.ScriptSceneServices)
    move = [fw.Send(k, "A.set_translation", "SFVec3f", (k, 0, 0)) for k in (2, 4)]
    p = m.predict([fw.Send(1, "S.op", "MFInt32", [m.ADD, 1]), fw.Send(3, "S.op", "MFInt32", [m.DROP, 1]),
                   *move, fw.Send(5, "S.op", "MFInt32", [m.LOOK, 1])])
    assert _outs(p, 1)["S.seen"] == [(fw.MUST, ([m.ADD, 1],), "routes")]
    assert _outs(p, 2)["B.translation"] == [(fw.MUST, ((2, 0, 0),), "routed")]
    assert _outs(p, 4)["B.translation"] == [(fw.NEVER, (), "unrouted")]
    assert _outs(p, 5)["S.seen"] == [(fw.MUST, ([m.LOOK, 0],), "unnamed")]


def test_nested_prototype_instances_take_values_and_events_4_4_4() -> None:
    m = instance(prototypes.PrototypeTree)
    default, own, is_ = (prototypes.DEFAULT, None), (prototypes.OWN, 3), (prototypes.IS, None)
    m.decls = (
        prototypes.Declaration(2, 5, "inputOutput"),
        prototypes.Declaration(4, 7, "inputOutput", (
            prototypes.Inner(is_, default, False), prototypes.Inner(own, is_, True)), 1),
    )
    m.own = ((None, None), (3, -1))
    # A: (4v + 5) into 3x + 7. B: (3v + 5) into 3x - 1. The offset set on A is the second's.
    p = m.predict([fw.Send(3, "V.set_integerKey", "SFInt32", 1),
                   fw.Send(4, "OA.set_integerKey", "SFInt32", 0),
                   fw.Send(5, "V.set_integerKey", "SFInt32", 1)])
    assert _outs(p, 3)["RA.integerKey"] == [(fw.MUST, (34,), "definition")]
    assert _outs(p, 3)["RB.integerKey"] == [(fw.MUST, (23,), "definition")]
    assert _outs(p, 4)["EA.integerKey"] == [(fw.MUST, (0,), "changed")]
    assert _outs(p, 5)["RA.integerKey"] == [(fw.MUST, (27,), "definition")]
    assert _outs(p, 5)["RB.integerKey"] == [(fw.MUST, (23,), "definition")]

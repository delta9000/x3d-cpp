from __future__ import annotations

import math

import pytest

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


def test_prototype_default_nodes_are_private_and_given_ones_shared_4_4_4_2() -> None:
    m = instance(prototypes.PrototypeNodes)
    m.outer, m.place = False, "scene"
    m.mats, m.default_mat = [0.25, 0.5], {"inner": 0.125, "outer": 0.0}
    m.xs = [2.0, 3.0, 4.0, 5.0, 6.0, 7.0]
    m.given = {"A": ("default", "default"), "B": ("shared", "empty")}
    p = m.predict([fw.Send(1, "S.pokeA", "SFFloat", 0.75), fw.Send(2, "S.pokeB", "SFFloat", 1.0),
                   fw.Send(5, "S.op", "MFInt32", [0, 1, 3]),
                   fw.Send(6, "S.op", "MFInt32", [0, 0, 1])])

    def drawn(tick):
        return [(c.item, c.expected) for c in p.frames[tick]]

    first = drawn(0)
    assert ("IA", "at 100 0, transparency 0.125") in first
    assert ("IA@3", "at 104 0, transparency 0") in first
    assert ("IB", "at 200 0, transparency 0.25") in first
    assert ("IB@3", "nothing more drawn") in first
    # A's own default took 0.75; B's was the scene's M1, whose own box follows.
    later = drawn(4)
    assert ("IA@2", "at 100 4, transparency 0.75") in later
    assert ("IB@2", "at 200 4, transparency 1") in later
    assert ("R1", "at 0 0, transparency 1") in later
    # A then holds T2 and T1, and the scene's M1.
    last = drawn(7)
    assert ("T2@2", "at 103 0, transparency 0") in last
    assert ("T1@2", "at 102 0, transparency 0") in last
    assert ("IA", "at 100 0, transparency 1") in last
    assert p.events[5][0].want.values == ([0, 3.0, 2.0],)
    assert p.events[6][0].want.values == ([0, 1.0],)


def test_script_scene_requests_19777_1() -> None:
    m = instance(scripting.ScriptScenes)
    m.keys = [11, 12, 13]
    p = m.predict([fw.Send(1, "S.op", "MFInt32", [m.ROOTS, 2, 0]),
                   fw.Send(4, "S.op", "MFInt32", [m.NAMES, 1, 7]),
                   fw.Send(7, "S.op", "MFInt32", [m.SAME, 1, 5]),
                   fw.Send(10, "S.op", "MFInt32", [m.WORLD, 2]),
                   fw.Send(13, "S.op", "MFInt32", [m.FETCH, 1]),
                   fw.Send(15, "S.op", "MFInt32", [m.SHELF])])
    seen = {k: o.want.values[0] for k, outs in p.events.items() for o in outs
            if o.field == "S.seen"}
    # K renamed to L's node, key 50; first and its DEF name are one node; the
    # second file holds two Transforms at x = 12.
    assert seen == {1: [m.ROOTS, 2, 0], 4: [m.NAMES, 50, 50, -1], 7: [m.SAME, 1],
                    10: [m.WORLD], 13: [m.FETCH], 15: [m.SHELF, 2, 12]}
    assert p.events[10][0].want.values == (["Root0", "Root1"],)


def test_rendered_texture_captures_on_schedule_18_4_7() -> None:
    from tests.spec_models.rendered_texture import RenderedCapture

    m = instance(RenderedCapture)

    def captured(p):
        return [k for k, checks in p.frames.items()
                if any(c.expected == "captured" for c in checks)]

    m.running, m.first, m.interval, m.enabled = True, "ALWAYS", 3, True
    p = m.predict([fw.Send(7, "T.set_enabled", "SFBool", False),
                   fw.Send(11, "T.set_enabled", "SFBool", True)])
    assert [k for k in captured(p) if k < 16] == [0, 3, 6, 11, 14]
    m.running, m.first = False, "NONE"
    p = m.predict([fw.Send(5, "T.set_update", "SFString", "NEXT_FRAME_ONLY")])
    assert captured(p) == [0, 5]
    assert [(k, o.want.values[0]) for k, outs in p.events.items() for o in outs] == [
        (5, "NEXT_FRAME_ONLY"), (6, "NONE")]


def test_dis_geometry_by_hand_28_3_3() -> None:
    from tests.spec_models import dis_network as dis

    # X3D up (y) is DIS z, and X3D south (z) is DIS -y.
    assert dis.dis_axes((1, 2, 3)) == (1, -3, 2)
    assert dis.x3d_axes((1, -3, 2)) == (1, 2, 3)
    # A yaw of 90 degrees in DIS turns x to y: about the up axis in X3D.
    turned = dis.x3d_rotation(dis.euler_matrix(math.pi / 2, 0, 0))
    assert turned == pytest.approx((0, 1, 0, math.pi / 2))
    assert dis.x3d_rotation(dis.euler_matrix(0, 0, math.pi)) == pytest.approx((1, 0, 0, math.pi))

    state = {"location": (1.0, 0.0, 0.0), "orientation": (math.pi / 2, 0.0, 0.0),
             "linearVelocity": (2.0, 0.0, 0.0), "linearAcceleration": (0.0, 0.0, 4.0),
             "angularVelocity": (0.0, 0.0, math.pi / 2)}
    # After 2 s: static; world axes; and body axes, where forward is DIS y.
    place = lambda algorithm: dis.dead_reckoned({**state, "deadReckoning": algorithm}, 2.0)[0]
    assert place(1) == pytest.approx((1, 0, 0))
    assert place(2) == pytest.approx((5, 0, 0))
    assert place(5) == pytest.approx((5, 0, 8))
    assert place(6) == pytest.approx((1, 4, 0))
    # A half turn at speed 2 in 2 s ends at the far side of a circle of radius 4 / pi.
    assert place(7) == pytest.approx((1 - 8 / math.pi, 0, 0), abs=1e-6)


def test_dis_on_the_globe_by_hand_28_2_3() -> None:
    from tests.spec_models.dis_geocentric import on_globe
    from tests.spec_models.dis_network import FLAT
    from tests.spec_models.geospatial import GeoSystem

    # On the equator at longitude 90, 100 m up: the Earth's centre is 6,378,237 m
    # below, east is DIS -x, up is DIS y and south is DIS -z.
    place = on_globe(GeoSystem("GD", ("GD",)), (0.0, 90.0, 100.0))
    assert place.origin == pytest.approx((0.0, 6378237.0, 0.0), abs=1e-6)
    assert place.point((1, 2, 3)) == pytest.approx((-1.0, 6378239.0, -3.0), abs=1e-6)
    assert place.heading((1, 0, 0)) == pytest.approx((-1, 0, 0), abs=1e-12)
    assert place.local_point((-1.0, 6378239.0, -3.0)) == pytest.approx((1, 2, 3), abs=1e-6)
    # An unturned body: its nose (body x) points east, its top (body z) up.
    body = place.body((0, 0, 1, 0))
    assert [row[0] for row in body] == pytest.approx([-1, 0, 0], abs=1e-12)
    assert [row[2] for row in body] == pytest.approx([0, 1, 0], abs=1e-12)
    for frame in (place, FLAT):
        assert frame.local_rotation(frame.body((0, 1, 0, 0.5))) == pytest.approx((0, 1, 0, 0.5))


def test_dis_entities_arrive_and_leave_28_3_1() -> None:
    from tests.spec_models.dis_network import EntityArrivals

    m = instance(EntityArrivals)
    m.site, m.application = 0, 0
    m.mappings = [(1, 0, 0, 0, 0, 0, 0), (1, 2, 0, 0, 0, 0, 0)]
    assert [m.model_of(k) for k in ([1, 2, 3, 0, 0, 0, 0], [1, 1, 0, 0, 0, 0, 0], [2] * 7)] == [1, 0, None]
    state = {"entity": (1, 1, 1), "type": [1, 2, 0, 0, 0, 0, 0], "location": (0.0, 0.0, 0.0)}
    m.pdus = [(2, "EntityState", state), (4, "RemoveEntity", {"receiving": (1, 1, 1)})]
    p = m.predict([fw.Send(tick, "pdu", fw.ACT, "") for tick in (2, 4)])
    sent = {k: [o.field for o in outs] for k, outs in p.events.items()}
    assert sent == {2: ["Manager.addedEntities"], 4: ["Manager.removedEntities"]}
    assert [len(p.stored[k]["children"][0].values[0]) for k in range(6)] == [0, 0, 1, 1, 0, 0]


def test_a_dis_reader_follows_its_port_and_the_newest_header_28_2_3() -> None:
    from tests.spec_models.dis_channels import ReceiverChannelReader

    m = instance(ReceiverChannelReader)
    m.start |= {"address": "localhost", "port": 7000, "enabled": True}
    m.pdus = {1: ("localhost", 7000, 5, True), 3: ("localhost", 7000, 6, False), 7: ("localhost", 7000, 8, True)}
    sends = [fw.act(tick, "pdu") for tick in m.pdus] + [fw.Send(5, "set_port", "SFInt32", 7001)]
    stored = m.predict(sends).stored
    assert [stored[k]["receiverState"][0].values[0] for k in (0, 1, 3, 7)] == [0, 5, 6, 6]
    assert [stored[k]["isRtpHeaderHeard"][0].values[0] for k in (1, 3, 7)] == [True, False, False]
    assert stored[7]["receiverState"][1] == "deaf"


def test_a_string_list_reads_back_from_the_runner_s_text() -> None:
    values = ["a b", 'say "x"', "back\\slash", ""]
    assert fw.decode("MFString", fw.encode("MFString", values)) == values

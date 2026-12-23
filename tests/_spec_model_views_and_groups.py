# Hand-worked values for the grouping, view, refresh and sensor models.
from __future__ import annotations

import math

import pytest

from tests._spec_test_detail import instance
from tests.spec_models import framework as fw
from tests.spec_models import grouping_tree, networking, viewing


def test_transform_matrix_10_4_4() -> None:
    quarter = math.pi / 2
    fields = {"translation": (5.0, -2.0, 0.0), "center": (1.0, 1.0, 0.0),
              "scale": (2.0, 1.0, 1.0), "rotation": (0.0, 0.0, 1.0, quarter),
              "scaleOrientation": (0.0, 0.0, 1.0, quarter)}
    m = grouping_tree.transform_matrix(fields)
    # (3 2 0) is (2 1 0) from the centre. The scale axis is turned to Y: (2 2 0).
    # Turned a quarter: (-2 2 0). Back to the centre and moved: (4 1 0).
    assert grouping_tree.point(m, (3.0, 2.0, 0.0)) == pytest.approx((4.0, 1.0, 0.0))
    assert grouping_tree.solve(m, (4.0, 1.0, 0.0)) == pytest.approx((3.0, 2.0, 0.0))


def test_child_edits_10_2_1() -> None:
    # The clause's own example: Q L S and addChildren A L Z give Q L S A Z.
    state = grouping_tree.State({}, {"G": ["Q", "L", "S"]})

    def send(text):
        grouping_tree.GroupingTree.apply(state, fw.act(1, f"send {{name}}_G.{text}"))

    send("addChildren {name}_A {name}_L {name}_Z")
    assert state.kids["G"] == ["Q", "L", "S", "A", "Z"]
    assert (state.last["L"], state.last["Z"]) == ("once", "add")
    send("removeChildren {name}_L {name}_X")
    assert state.kids["G"] == ["Q", "S", "A", "Z"]
    send("children {name}_X {name}_Q")
    assert state.kids["G"] == ["X", "Q"]


def test_retained_offset_23_3_1() -> None:
    m = instance(viewing.ViewpointCamera)
    still = {"position": (0.0, 0.0, 0.0), "orientation": (0.0, 1.0, 0.0, 0.0)}
    for view in viewing.VIEWS:
        m.start[view] |= still | {"retainUserOffsets": view == "V"}
    m.place, m.speed, m.group_retain = ((0.0,) * 3, (0.0, 1.0, 0.0, 0.0)), 2.0, False
    step = m.speed / m.clock.fps

    def bind(k, view, on=True):
        return fw.Send(k, f"{view}.set_bind", "SFBool", on)

    p = m.predict([bind(1, "V"), fw.act(2, "nav-move 1 0 0"), fw.act(3, "nav-move 0 0 0"),
                   bind(4, "O"), bind(5, "V"), bind(6, "O"), bind(7, "O", False)])
    place = [(p.frames[k][0].rule, p.frames[k][0].expected) for k in range(8)]
    ahead = f"at {(0.0, 0.0, -step)}"
    assert place[2] == ("travel", ahead)
    assert place[4][0] == "reset" and place[4][1] != ahead
    assert place[5] == ("retain", ahead)
    assert place[7] == ("resume", ahead)


def test_inline_refresh_interval_and_limit_9_3_2() -> None:
    m = instance(networking.InlineRefresh)
    m.key, m.interval, m.limit = 7, 4, 9
    fire = [fw.Send(k, "F.set_boolean", "SFBool", True) for k in (2, 5, 7, 9, 13)]
    p = m.predict([fw.Send(1, "K.set_integerKey", "SFInt32", 50), *fire,
                   fw.Send(10, "K.set_integerKey", "SFInt32", 60)])
    got = {k: (p.events[k][0].want.values[0], p.events[k][0].rule) for k in (2, 5, 7, 9, 13)}
    # Reloads at ticks 4 and 8. The one due at 12 is past the limit of 9.5 ticks.
    assert got == {2: (50, "before"), 5: (7, "refresh"), 7: (7, "refresh"), 9: (7, "refresh"),
                   13: (60, "limit")}


def test_disabled_load_sensor_is_silent_7_3_7() -> None:
    m = instance(networking.LoadSensorEnabled)
    m.enabled, m.load = False, True
    p = m.predict([fw.Send(6, "S.enabled", "SFBool", True)])
    assert {o.rule for o in p.events[5] if o.presence == fw.NEVER} == {"disabled"}
    assert p.stored[6 + networking.WINDOW - 1]["S.isLoaded"][0].values == (True,)

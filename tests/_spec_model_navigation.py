from __future__ import annotations

import math

import pytest

from tests._spec_test_detail import CLOCK, instance, value
from tests.spec_models import (
    binding,
    geospatial,
    geospatial_lod,
    grouping,
    navigation,
)
from tests.spec_models import framework as fw
from tests.spec_models import x3dmath as xm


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


def test_a_hit_point_converts_back_to_its_geo_system_25_3_9() -> None:
    for ell in ("WE", "IN"):
        for at in ((0.0, 3.0, 10.0), (64.1, -21.9, 2500.0), (-33.9, 151.2, -40.0)):
            back = geospatial.gc_to_gd(geospatial.gd_to_gc(*at, ell), ell)
            assert back == pytest.approx(at, abs=1e-8)
    a = geospatial.ELLIPSOIDS["WE"][0]
    lon = math.radians(3.0)
    up = ((a + 10.0) * math.cos(lon), (a + 10.0) * math.sin(lon), 0.0)
    utm = geospatial.GeoSystem("UTM", ("UTM", "Z31", "easting_first"), zone=31, easting_first=True)
    assert utm.from_gc(up) == pytest.approx((500000.0, 0.0, 10.0), abs=1e-6)
    assert geospatial.GeoSystem("GC", ("GC",)).from_gc(up) == up


def test_lookat_ends_facing_the_picked_box_23_4_4() -> None:
    m = instance(navigation.LookatNavigation)
    m.shift = m.eye = (2.0, 0.0, 0.0)
    m.place, m.face = (0.0, 0.0, 0.0), 0.0
    m.turn, m.transition, m.steps, m.press, m.picked = math.pi / 2, "LINEAR", 4, 6, 0
    m.boxes = [((12.0, 0.0, 0.0), (2.0, 2.0, 1.0)), ((-9.0, 0.0, 0.0), (1.0, 1.0, 1.0))]
    p = m.predict([fw.act(6, "button down")])
    # The Viewpoint's frame is turned a quarter about +Y: world +X, 10 away, is its +Z.
    assert value(p.stored[10]["V.centerOfRotation"][0]) == pytest.approx((0.0, 0.0, 10.0))
    assert value(p.stored[5]["V.centerOfRotation"][0]) == (1.0, 2.0, 3.0)
    done = [k for k, outs in p.events.items() for o in outs
            if o.field == "N.transitionComplete" and o.presence == fw.MUST]
    assert done == [10]
    place = next(o.want for o in p.events[10] if o.field == "P.position_changed")
    aim = next(o.want for o in p.events[10] if o.field == "P.orientation_changed")
    # From (6, 0, 0) the box, of radius 1.5, is 6 ahead along +X: a quarter turn about -Y.
    assert value(place.calculate((6.0, 0.0, 0.0))) == (6.0, 0.0, 0.0)
    assert value(place.calculate((11.0, 0.0, 0.0))) != (11.0, 0.0, 0.0)
    right = (0.0, -1.0, 0.0, math.pi / 2)
    assert value(aim.calculate((6.0, 0.0, 0.0), right)) == right
    left = (0.0, 1.0, 0.0, math.pi / 2)
    assert fw.same("SFRotation", value(aim.calculate((6.0, 0.0, 0.0), left)), right, 2e-5, 1.0)


def test_a_linear_motion_carried_on_from_half_way() -> None:
    quarter = (0.0, 1.0, 0.0, math.pi / 4)
    end, turn = navigation.carried_on((0.0, 0.0, 0.0), (1.0, 0.0, 0.0, 0.0), 0.5,
                                      (1.0, 0.0, 2.0), quarter)
    assert end == (2.0, 0.0, 4.0)
    assert xm.rotate(turn, (0.0, 0.0, -1.0)) == pytest.approx((-1.0, 0.0, 0.0))


def test_geo_lod_shows_children_closer_than_range_25_3_4() -> None:
    model = instance(geospatial_lod.GeoLodTiles)
    model.place, model.range, model.children, model.missing = (100.0, 0.0, 0.0), 25.0, [1, 3], None
    far, near = ((70.0, 0.0, 0.0), (80.0, 0.0, 0.0))
    turn = (0.0, 1.0, 0.0, 0.0)
    sends = [fw.act(0, geospatial_lod.pose_text(far, turn)),
             fw.act(2, geospatial_lod.pose_text(near, turn))]

    def drawn(p, tick):
        return [c.item for c in p.frames[tick] if c.check({"origin": [0, 0, 0]})]

    p = model.predict(sends)
    assert drawn(p, 1) == ["Root"] and drawn(p, 2) == ["C1", "C3"]
    assert [(k, out.want.values, out.presence) for k in sorted(p.events) for out in p.events[k]] == [
        (0, (0,), fw.MAY), (2, (1,), fw.MUST)]
    # A child that never loads keeps the root.
    model.missing = 3
    assert drawn(model.predict(sends), 2) == ["Root"]

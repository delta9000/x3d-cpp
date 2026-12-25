from __future__ import annotations

import math

import pytest

from tests._spec_test_detail import CLOCK, instance, outs_at, value
from tests.spec_models import _pointing_detail as pointing
from tests.spec_models import (
    envsensors,
    keys,
    picking,
    picking_targets,
    pointing_touch,
)
from tests.spec_models import framework as fw
from tests.spec_models import x3dmath as xm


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
    # A rectangle and a point are seen like any other box.
    for flat in ((1.0, 0.0, 1.0), (0.0, 0.0, 0.0)):
        assert model.seen((0.0, 0.0, 0.0), ahead, (0.0, 0.0, -5.0), flat) is True
        assert model.seen((0.0, 0.0, 0.0), behind, (0.0, 0.0, -5.0), flat) is False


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


def test_pick_targets_are_ordered_and_filtered_38_3_2() -> None:
    m = instance(picking_targets.LinePickTargets)
    m.placing, m.scale = ((0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0)), 1.0
    m.probes = [((-5.0, 0.9, 0.0), (5.0, 0.9, 0.0))] * 2
    m.half = {t: (1.0, 1.0, 1.0) for t in picking_targets.TARGETS}
    m.pos = {"1": (3.0, 0.0, 0.0), "2": (0.0, 0.0, 0.0), "3": (-3.0, 0.5, 0.0), "4": (0.0, 9.0, 0.0)}
    m.round = {"1": False, "2": False, "3": True, "4": False}
    m.enabled, m.pickable, m.inline, m.members = True, True, False, ["3"]
    m.wanted, m.label, m.criterion = ("ALL",), ("ALL",), "MATCH_ANY"
    m.sort, m.bounds = "ALL_SORTED", False
    sends = [fw.act(1, "send {name}_PG.removeChildren {name}_T3"),
             fw.Send(3, "S.objectType", "MFString", ("NONE",))]
    p = m.predict(sends)

    def picked(tick):
        want, rule = p.stored[tick]["S.pickedGeometry"]
        return want.values, rule

    # Nearest the segment's first vertex first; a tick reports what the tick before it set up.
    assert picked(1)[0] == (["N0_G3", "N0_G2", "N0_G1"],)
    assert picked(2) == ((["N0_G2", "N0_G1"],), "members")
    assert picked(4) == (([],), "labels")
    assert p.stored[4]["S.isActive"][0].values == (False,)
    m.round["2"] = True
    # A line 0.95 from the centre of a ball of radius 1 is too near its edge to decide.
    assert m.reach(m.probes[0], (0.0, -0.05, 0.0), (1.0, 1.0, 1.0), True) is None
    m.sort = "CLOSEST"
    m.pos["2"] = (0.0, -0.5, 0.0)       # the ball is missed, 1.4 from its centre
    assert m.predict([]).stored[0]["S.pickedGeometry"][0].values == (["N0_G3"],)
    m.members, m.pos["1"] = [], (0.0, 9.0, 0.0)
    assert m.predict([]).stored[0]["S.pickedGeometry"] == (fw.exact([]), "none")
    m.bounds, m.pos["2"] = True, (0.0, 0.0, 0.0)
    assert m.predict([]).stored[0]["S.pickedGeometry"][0].values == (["N0_G2"],)


def test_hits_on_round_primitives_have_their_surface_values_20_4_4() -> None:
    place = pointing.IDENTITY
    toward = (0.0, 0.0, -1.0)
    # At y = 0.5 a cone of radius 1 and height 2 has radius 1/4, and its side rises 2 for 1 in.
    cone = pointing_touch.Round("Cone", 1.0, 2.0, ("side", "bottom"), place)
    _, face, p = cone.hit((0.0, 0.5, 5.0), toward)
    assert (face, p) == ("side", pytest.approx((0.0, 0.5, 0.25)))
    assert cone.normal(p, face) == pytest.approx((0.0, 1 / math.sqrt(5), 2 / math.sqrt(5)))
    assert cone.texcoord(p, face)[0] == pytest.approx((0.5, 0.75))
    _, face, p = cone.hit((0.5, -5.0, 0.25), (0.0, 1.0, 0.0))
    assert face == "bottom" and cone.texcoord(p, face)[0] == pytest.approx((0.75, 0.625))
    cylinder = pointing_touch.Round("Cylinder", 1.0, 2.0, ("side", "top", "bottom"), place)
    _, face, p = cylinder.hit((0.5, 5.0, 0.5), (0.0, -1.0, 0.0))
    assert face == "top" and cylinder.texcoord(p, face)[0] == pytest.approx((0.75, 0.25))
    _, face, p = cylinder.hit((5.0, -0.5, 0.0), (-1.0, 0.0, 0.0))
    assert face == "side" and cylinder.texcoord(p, face)[0] == pytest.approx((0.75, 0.25))
    # Without its top cap the ray first meets the bottom cap, from behind.
    tube = pointing_touch.Round("Cylinder", 1.0, 2.0, ("side", "bottom"), place)
    assert tube.hit((0.5, 5.0, 0.5), (0.0, -1.0, 0.0))[1] == pointing_touch.BACK
    sphere = pointing_touch.Round("Sphere", 2.0, 4.0, ("side",), place)
    _, face, p = sphere.hit((5.0, 1.0, 0.0), (-1.0, 0.0, 0.0))
    assert p == pytest.approx((math.sqrt(3), 1.0, 0.0))
    assert sphere.texcoord(p, face)[0] == pytest.approx((0.75, 0.5 + 1 / 6))


def test_a_primitive_s_transform_turns_and_scales_about_its_centre_10_4_4() -> None:
    model = instance(pointing_touch.TouchPrimitive)
    model.child = ((1.0, 0.0, 0.0), (0.0, 0.0, 1.0, math.pi / 2), (2.0, 1.0, 1.0))
    model.centre, model.scale_orientation = (1.0, 0.0, 0.0), (0.0, 0.0, 1.0, math.pi / 2)
    # (3, 1, 0) is (2, 1, 0) from the centre; the turned scale doubles Y: (2, 2, 0); a
    # quarter turn gives (-2, 2, 0); centre and translation add (2, 0, 0).
    assert pointing.point(model.child_map(), (3.0, 1.0, 0.0)) == pytest.approx((0.0, 2.0, 0.0))


def test_a_geo_proximity_sensor_reports_world_positions_25_3_8() -> None:
    from tests.spec_models import geospatial_proximity

    # At latitude 0, longitude 0 east is +Y, up is +X and south is -Z.
    turn = geospatial_proximity.axes_rotation((0, 1, 0), (1, 0, 0), (0, 0, -1))
    frame = geospatial_proximity.transform((10, 0, 0), turn, (1, 1, 1))
    assert geospatial_proximity.point(frame, (1, 2, 3)) == pytest.approx((12, 1, -3), abs=1e-6)


def test_a_patch_mixes_texture_coordinates_across_its_triangle_20_4_4() -> None:
    from tests.spec_models._pointing_detail import IDENTITY
    from tests.spec_models.pointing_mesh import Patch

    patch = Patch([(0, 0, 0), (2, 0, 0), (0, 2, 0)], [(0, 1, 2)], [(0, 0), (1, 0), (0, 4)], "authored-texcoord",
                  IDENTITY)
    t, face, p = patch.hit((0.5, 1.0, 5.0), (0.0, 0.0, -1.0))
    assert (t, face, p) == (5.0, 0, (0.5, 1.0, 0.0))
    assert patch.normal(p, face) == (0.0, 0.0, 1.0)
    assert patch.texcoord(p, face)[0] == pytest.approx((0.25, 2.0))
    assert patch.hit((1.5, 1.0, 5.0), (0.0, 0.0, -1.0)) is None


def test_a_line_crosses_a_tetrahedron_twice_38_4_1() -> None:
    from tests.spec_models.picking_mesh import LinePickMesh

    model = instance(LinePickMesh)
    model.bounds, model.turns = False, [(0.0, 0.0, 1.0, 0.0)] * 3
    corners = [(0.0, 0.0, 0.0), (4.0, 0.0, 0.0), (0.0, 0.0, -4.0), (0.0, 4.0, 0.0)]
    model.meshes = [(corners, [(0, 0), (1, 0), (0, 1), (1, 1)])] * 3
    # x = y = 2t and z = 4 - 8t: in at the front face z = 0, out where x + y - z = 4.
    first, last = model.crossings(0, (0.0, 0.0, 0.0), (0.0, 0.0, 4.0), (2.0, 2.0, -4.0))
    assert first == (0.5, (1.0, 1.0, 0.0), (0.0, 0.0, 1.0), pytest.approx((0.5, 0.25, 0.0)))
    assert last[0] == pytest.approx(2 / 3)
    assert last[1] == pytest.approx((4 / 3, 4 / 3, -4 / 3))
    assert last[2] == pytest.approx((3 ** -0.5, 3 ** -0.5, -(3 ** -0.5)))

from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import CLOCK, instance, outs_at, value
from tests.spec_models import (
    event_utilities,
    followers,
    hanim,
    hanim_skin,
    interpolation,
    timepause,
)
from tests.spec_models import framework as fw
from tests.spec_models import time as time_models
from tests.spec_models import x3dmath as xm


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


def test_hsv_round_trip_and_slerp_endpoints() -> None:
    for rgb in ((1.0, 0.0, 0.0), (0.25, 0.5, 0.75), (0.2, 0.2, 0.2), (0.0, 0.0, 0.0)):
        assert xm.hsv_to_rgb(xm.rgb_to_hsv(rgb)) == pytest.approx(rgb)
    a, b = xm.quat((0.0, 0.0, 1.0, 0.3)), xm.quat((1.0, 0.0, 0.0, 1.1))
    assert xm.quat_slerp(a, b, 0.0) == pytest.approx(a)
    assert xm.quat_slerp(a, b, 1.0) == pytest.approx(b)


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


def test_hanim_skin_normal_stays_perpendicular_under_an_uneven_scale():
    # Stretching x by 2 takes the direction (-0.8, 0.6) to (-1.6, 0.6) and the
    # normal (0.6, 0.8) to (0.3, 0.8), which are still perpendicular.
    matrix, offset = hanim_skin.placed((1, 0, 0), (0, 0, 1, 0), (2, 1, 1), center=(1, 0, 0))
    assert hanim_skin.linear(matrix, (-0.8, 0.6, 0)) == pytest.approx((-1.6, 0.6, 0))
    assert hanim_skin.linear(hanim_skin.normal_matrix(matrix), (0.6, 0.8, 0)) == pytest.approx((0.3, 0.8, 0))
    # The centre is moved by the translation alone.
    assert hanim_skin.apply((matrix, offset), (1, 0, 0)) == pytest.approx((2, 0, 0))
    back = hanim_skin.compose(hanim_skin.inverse((matrix, offset)), (matrix, offset))
    assert hanim_skin.apply(back, (3, 4, 5)) == pytest.approx((3, 4, 5))


def test_hanim_skin_scale_orientation_turns_the_stretch():
    # A stretch of x by 2 along axes turned a quarter about z stretches y.
    matrix, _ = hanim_skin.placed((0, 0, 0), (0, 0, 1, 0), (2, 1, 1),
                                  orientation=(0, 0, 1, math.pi / 2))
    assert hanim_skin.linear(matrix, (1, 1, 1)) == pytest.approx((1, 2, 1))
    assert not hanim_skin.keeps_angles(matrix)


def test_hanim_pose_blends_named_joints_and_leaves_the_rest():
    model = hanim.HAnimPose(random.Random(0), fw.Clock(8, 0, 26))
    model.initial = {"Root": ((0, 0, 1, 0), (1, 1, 1)), "Knee": ((1, 0, 0, 0.5), (1, 1, 1)),
                     "Free": ((0, 1, 0, 0.25), (2, 1, 1))}
    model.pose = {"Root": ((0, 0, 1, 1.0), (2, 1, 1)), "Knee": ((1, 0, 0, 1.5), (1, 1, 1))}
    model.steps = 4
    p = model.predict([fw.Send(2, "Pose.commencePose", "SFBool", True),
                       fw.Send(9, "Pose.resetAllJoints", "SFBool", True)])
    at = {tick: {name: want.values for name, (want, _) in fields.items()}
          for tick, fields in p.stored.items()}
    assert at[1]["Root.rotation"][0][3] == pytest.approx(0)
    # One of four steps: a quarter of the way; the fourth reaches the pose.
    assert at[3]["Root.rotation"] == (pytest.approx((0, 0, 1, 0.25)),)
    assert at[3]["Root.scale"] == (pytest.approx((1.25, 1, 1)),)
    assert at[4]["Knee.rotation"] == (pytest.approx((1, 0, 0, 1.0)),)
    assert at[6]["Knee.rotation"] == (pytest.approx((1, 0, 0, 1.5)),)
    assert [at[k]["Pose.isActive"] for k in (1, 2, 5, 6)] == [(False,), (True,), (True,), (False,)]
    assert at[8]["Free.rotation"] == ((0, 1, 0, 0.25),)
    assert at[9]["Free.scale"] == ((1.0, 1.0, 1.0),)

    model.steps = 8
    stopped = model.predict([fw.Send(2, "Pose.commencePose", "SFBool", True),
                             fw.Send(6, "Pose.enabled", "SFBool", False)])
    # Three or four of eight steps were taken when the pose was disabled.
    assert [r[3] for r in stopped.stored[20]["Root.rotation"][0].values] == pytest.approx([0.375, 0.5])


def test_hanim_rotation_channels_compose_in_listed_order():
    # A quarter turn about X, then one about the turned Y: local Z ends on world X.
    turn = xm.quat(hanim.compose([("Xrotation", 90.0), ("Yrotation", 90.0)]))
    assert xm.rotate(turn, (0, 0, 1)) == pytest.approx((1, 0, 0), abs=1e-12)
    assert xm.rotate(turn, (1, 0, 0)) == pytest.approx((0, 1, 0), abs=1e-12)
    other = xm.quat(hanim.compose([("Yrotation", 90.0), ("Xrotation", 90.0)]))
    assert xm.rotate(other, (0, 0, 1)) == pytest.approx((0, -1, 0), abs=1e-12)


def test_hanim_channels_skip_ignored_and_disabled_values():
    model = hanim.HAnimMotionChannels(random.Random(0), fw.Clock(8, 0, 18))
    model.hip, model.skip = ["Zposition", "Xrotation"], ["Yrotation"]
    model.top = ["Xposition", "Yposition"]
    model.values = [1.0, 90.0, 45.0, 2.0, 3.0, 4.0, 0.0, 45.0, 5.0, 6.0]
    model.enabled = [True, True, True, False]       # the list ends before the last channel
    assert model.frame(0)["Hip"][0] == (0.0, 0.0, 1.0)
    assert model.frame(0)["Hip"][1] == pytest.approx((1, 0, 0, math.pi / 2))
    assert model.frame(0)["Root"] == ((0.0, 3.0, 0.0), (0.0, 0.0, 1.0, 0.0))
    assert model.frame(1)["Root"][0] == (0.0, 6.0, 0.0)


def test_time_sensor_reports_each_completed_cycle_8_4_1():
    model = time_models.TimeSensor(random.Random(0), fw.Clock(8, 0.0, 12))
    model.start, model.stop, model.interval = 0.125, 0.0, 0.375
    model.loop = model.enabled = True
    p = model.predict([fw.Send(9, "set_enabled", "SFBool", False)])
    # Cycles end at 0.5, 0.875 and 1.25 s; the sensor is disabled at 1.125.
    counts = {k: value(o.want) for k, outs in p.events.items() for o in outs
              if o.field == "cycleCount"}
    ends = {k: value(o.want) for k, outs in p.events.items() for o in outs
            if o.field == "cycleCompleteTime"}
    assert counts == {1: 0, 4: 1, 7: 2}
    assert ends == {4: 0.5, 7: 0.875}


def test_squad_eases_through_turns_about_one_axis_19_4_13() -> None:
    m = instance(interpolation.SquadOrientationInterpolator)
    m.key = [0.0, 0.25, 0.5, 0.75]
    # About one axis the angles add. The inner angles of the middle keys are
    # 0 - (0 + 1) / 4 and 1 - (-1 + 0) / 4.
    m.value = [(0.0, 1.0, 0.0, angle) for angle in (0.0, 0.0, 1.0, 1.0)]
    assert m.evaluate(0.25) == ((0.0, 1.0, 0.0, 0.0), "at-key")
    assert m.evaluate(2.0) == ((0.0, 1.0, 0.0, 1.0), "clamp")
    middle, rule = m.evaluate(0.375)
    assert rule == "between"
    assert middle == pytest.approx((0, 1, 0, 0.5))
    # A quarter on: 0.25 from the keys, 0.125 from the inner angles, weighed 5 to 3.
    assert m.evaluate(0.3125)[0] == pytest.approx((0, 1, 0, 0.203125))
    assert m.evaluate(0.625)[1] == "ends"


def test_an_hanim_site_scales_along_its_scale_orientation() -> None:
    quarter = math.pi / 2
    fields = {"translation": (10, 0, 0), "rotation": (0, 0, 1, quarter), "center": (1, 0, 0),
              "scale": (2, 1, 1), "scaleOrientation": (0, 0, 1, quarter)}
    # From the centre (2, 3, 0). The stretch is along y: (2, 6, 0). Turned: (-6, 2, 0).
    assert hanim.placed((3, 3, 0), fields) == pytest.approx((5, 2, 0))


def test_a_reversed_time_sensor_counts_its_fraction_down_8_4_1() -> None:
    model = time_models.TimeSensor(random.Random(0), fw.Clock(8, 0.0, 12))
    model.start, model.stop, model.interval = 0.125, 0.0, 1.0
    model.loop, model.enabled, model.reverse = False, True, True
    p = model.predict([fw.Send(5, "set_reverse", "SFBool", False)])
    sent = {k: value(o.want) for k, outs in p.events.items() for o in outs if o.field == "fraction_changed"}
    assert [sent[k] for k in (1, 3, 5, 9)] == pytest.approx([1.0, 0.75, 0.5, 1.0])

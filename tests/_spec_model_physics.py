from __future__ import annotations

import math
import random

import pytest

from tests._spec_test_detail import instance
from tests.spec_models import framework as fw


def test_physics_contact_trace_retains_node_names() -> None:
    from tests.spec_models.physics_collisions import CollisionActivity

    model = instance(CollisionActivity)
    model.sends = [fw.Send(4, "B.set_position", "SFVec3f", (0.75, 0.0, 0.0))]
    want, rule = model.predict(model.sends).stored[5]["C.contacts"]
    assert rule == "contact-record"
    assert want.accepts("MFNode", fw.decode("MFNode", "Contact"))
    assert not want.accepts("MFNode", fw.decode("MFNode", "Sphere"))
    assert not want.accepts("MFNode", fw.decode("MFNode", ""))


def test_physics_auto_disable_waits_for_the_quiet_interval() -> None:
    from tests.spec_models.physics_sleep import AutoDisableMotion

    model = instance(AutoDisableMotion)
    model.body_auto_disable = model.collection_auto_disable = True
    model.speed = 0.015625
    prediction = model.predict([])
    assert prediction.stored[2]["B.linearVelocity"][0].values == ((0.015625, 0, 0),)
    assert prediction.stored[model.clock.ticks - 1]["B.linearVelocity"][0].values == ((0, 0, 0),)
    model.collection_auto_disable = False
    assert model.predict([]).stored[model.clock.ticks - 1]["B.linearVelocity"][1] == "no-auto-disable"


def test_physics_contact_impulse_off_the_centre_of_mass() -> None:
    from tests.spec_models.physics_collisions import ContactResponse

    model = instance(ContactResponse)
    model.rule, model.fixed, model.applied = "spin", True, ["BOUNCE"]
    model.normal, model.along, model.across = (0, 1, 0), (1, 0, 0), (0, 0, 1)
    model.mass, model.inertia, model.lever = (1.0, 2.0), 2.0, 1.0
    model.approach, model.slide, model.bounce, model.slowest = 3.0, (0, 0), 0.5, 0.0
    model.friction, model.surface, model.depth = (0, 0), 0.0, 0.0
    # 1/m + r^2/I = 1, so the impulse is 1.5 * 3 = 4.5: dv = 4.5 / 2, dw = 4.5 / 2.
    kept = model.predict(model.sends).stored[6]
    assert kept["Two.linearVelocity"][0].values == (pytest.approx((0, -0.75, 0)),)
    assert kept["Two.angularVelocity"][0].values == (pytest.approx((0, 0, 2.25)),)


def test_physics_contact_friction_stays_in_its_cone() -> None:
    from tests.spec_models.physics_collisions import ContactResponse

    model = instance(ContactResponse)
    model.rule, model.fixed, model.applied = "user-friction", False, ["BOUNCE"]
    model.normal, model.along, model.across = (0, 1, 0), (1, 0, 0), (0, 0, 1)
    model.mass, model.inertia, model.lever = (1.0, 1.0), 1e6, 0.0
    model.approach, model.slide, model.bounce, model.slowest = 2.0, (3.0, 0.1), 1.0, 0.0
    model.friction, model.surface = (0.25, 0.5), 0.0
    # The relative change is 4 along the normal, 0.25 * 4 along the slide, and all of 0.1 across it.
    kept = model.predict(model.sends).stored[6]
    assert kept["Two.linearVelocity"][0].values == (pytest.approx((2.5, 0, 0.05)),)
    assert kept["One.linearVelocity"][0].values == (pytest.approx((0.5, -2, 0.05)),)


def test_physics_motor_axes_ride_the_world_and_each_body_37_4_9() -> None:
    from tests.spec_models.physics_drives import MotorTorques

    model = instance(MotorTorques)
    model.axes, model.enabled = [(0, 0, 1)] * 3, 3
    # A quarter turn a second about x carries a body's z axis from +z to -y.
    model.spins = ((math.pi / 2, 0, 0), (math.pi / 2, 0, 0))
    slight = 1e-3       # too weak to bend the turns
    mean = 2 / math.pi * slight / 0.5
    for motor, want in ((0, (0, slight / 0.5)), (1, (-mean, mean)), (2, (-mean, mean))):
        model.torques = [slight * (motor == i) for i in range(3)]
        one, two = model.spins_after(1.0, 1)
        assert one[1:] == pytest.approx(want, abs=2e-5)
        assert two[1:] == pytest.approx([-w for w in want], abs=2e-5)


def test_physics_inertia_of_solids_37_4_10() -> None:
    from tests.spec_models.physics_drives import MassDensity

    model = instance(MassDensity)
    model.mass, model.size = 12.0, [1.0, 2.0, 3.0]
    for model.rule, inertia in (("box", [13, 10, 5]), ("sphere", [4.8] * 3), ("cone", [3.6] * 3)):
        assert model.solid()[1] == pytest.approx(inertia)


def test_a_motor_torque_speeds_the_body_up_37_4_9() -> None:
    from tests.spec_models.physics_motors import MotorJointTorque

    model = instance(MotorJointTorque)
    model.accel, model.off_tick = 0.5, model.clock.fps      # 0.5 rad/s^2 for one second
    assert model.turned(1.0) == pytest.approx((0.25, 0.5))
    assert model.turned(3.0) == pytest.approx((1.25, 0.5))


def test_a_hinge_motor_reaches_its_rate_and_keeps_it_37_4_8() -> None:
    from tests.spec_models.physics_motors import approach

    assert approach(0.0, 1.0, 0.5, 1.0) == pytest.approx((0.25, 0.5))
    assert approach(0.0, 1.0, 0.5, 4.0) == pytest.approx((3.0, 1.0))    # 1 rad in 2 s, then 2 s
    assert approach(1.0, -1.0, 0.0, 4.0) == pytest.approx((4.0, 1.0))   # no torque, no change


def test_a_hinge_turns_back_from_its_stop_37_4_12() -> None:
    from tests.spec_models.physics_motors import SingleAxisHingeStops

    model = instance(SingleAxisHingeStops)
    model.rate, model.stop_bounce = 0.5, 0.5
    assert model.swing((0.5, -0.25), 0.5)[:2] == pytest.approx((0.25, 0.5))
    assert model.swing((0.5, -0.25), 2.0)[:2] == pytest.approx((0.25, -0.25))
    model.stop_bounce = 0.0
    assert model.swing((0.5, -0.25), 9.0)[:2] == (0.5, 0.0)


def test_a_body_turns_about_its_centre_of_mass_37_2_3() -> None:
    from tests.spec_models.physics_bodies import BodyEdits

    model = BodyEdits(random.Random(0), fw.Clock(64, 0.0, 65))
    model.rule, model.sends = "centre-spin", []
    model.start, model.centre, model.axis = (1.0, 0.0, 0.0), (1.0, 0.0, 0.0), 2
    model.spin = math.pi / 2        # a quarter turn a second about z, for one second, about (2, 0, 0)
    want = model.predict([]).stored[64]["B.position"][0]
    assert want.accepts("SFVec3f", (2.0, -1.0, 0.0))
    assert not want.accepts("SFVec3f", (1.0, 0.0, 0.0))


def test_a_nested_collidable_is_placed_from_the_inside_out_37_3_1() -> None:
    from tests.spec_models.physics_bodies import ColliderPlacement

    model = instance(ColliderPlacement)
    quarter = (0.0, 0.0, 1.0, math.pi / 2)
    model.inner, model.outer = ((1.0, 0.0, 0.0), quarter), ((0.0, 2.0, 0.0), quarter)
    model.body = (0.0, 0.0, 3.0), (0.0, 0.0, 1.0, 0.0)
    # (1 0 0) turns to (0 1 0), moves to (1 1 0), turns to (-1 1 0) and moves to (-1 3 3).
    assert model.world((1.0, 0.0, 0.0)) == pytest.approx((-1.0, 3.0, 3.0))


def test_a_slider_bounces_back_from_its_stop_37_4_13() -> None:
    from tests.spec_models.physics_fields import SliderStops

    model = SliderStops(random.Random(0), fw.Clock(64, 0.0, 40))
    model.speed, model.limit, model.bounce = 2.0, 0.5, 0.5
    fields = model.predict([]).stored[28]
    # It reaches 0.5 after 0.25 s and comes back at 1 m/s for 0.1875 s.
    assert fields["J.separation"][0].accepts("SFFloat", 0.5 - 0.1875)
    assert not fields["J.separation"][0].accepts("SFFloat", 0.5)
    assert fields["J.separationRate"][0].accepts("SFFloat", -1.0)
    assert not fields["J.separationRate"][0].accepts("SFFloat", -2.0)


def test_an_overlap_opens_no_faster_than_the_correction_speed_37_4_11() -> None:
    from tests.spec_models.physics_fields import OverlapCorrection

    model = OverlapCorrection(random.Random(0), fw.Clock(64, 0.0, 40))
    model.rule, model.axis, model.depth, model.cap = "capped", (1.0, 0.0, 0.0), 0.5, 0.25
    want = model.predict([]).stored[20]["B.position"][0]
    # From 1.5 apart, a third of a second at 0.25 m/s.
    assert want.accepts("SFVec3f", (1.5 + 0.25 * 20 / 64, 0.0, 0.0))
    assert not want.accepts("SFVec3f", (2.0, 0.0, 0.0))
    assert not want.accepts("SFVec3f", (1.5, 0.0, 0.0))

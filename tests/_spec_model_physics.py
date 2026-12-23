from __future__ import annotations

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

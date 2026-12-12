from __future__ import annotations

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

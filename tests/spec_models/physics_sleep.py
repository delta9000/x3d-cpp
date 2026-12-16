"""Automatic sleeping (ISO/IEC 19775-1 §37.4.10 and §37.4.11), read from the clause.

AutoDisableMotion checks speed before and after the quiet interval, and cases
above the linear speed threshold.
"""

from __future__ import annotations

from ._physics_detail import (
    ZERO,
)
from .framework import (
    Model,
    Prediction,
    Rule,
    exact,
)


class AutoDisableMotion(Model):
    node = "RigidBody"
    root = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    stored = {"B.linearVelocity": "SFVec3f"}
    covers = ("autoDisable", "B.autoDisable", "B.disableLinearSpeed", "B.disableTime")
    requires = ("physics",)
    solo = True
    ticks = 48
    clocks = [(64, 0.0)]
    rules = {
        "no-auto-disable": Rule("37.4.10", "A freely moving body keeps its initial velocity if "
                                "either the collection or the body disables autoDisable.", "reading"),
        "disable-after-quiet": Rule("37.4.10", "A body enabled for autoDisable in an enabled collection "
                                   "comes to rest after remaining below its speed thresholds for "
                                   "disableTime.", "reading"),
        "quiet-duration": Rule("37.4.10", "A slow body moves until it has spent disableTime below "
                               "its speed thresholds.", "reading"),
        "over-threshold": Rule("37.4.10", "A body moving faster than disableLinearSpeed stays "
                               "awake.", "reading"),
    }

    def configure(self, rng):
        self.body_auto_disable = rng.choice((True, False))
        self.collection_auto_disable = rng.choice((True, True, False))
        self.speed = rng.choice((-0.0625, -0.015625, 0.015625, 0.0625))

    def xml(self, name):
        return (
            f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" '
            f'autoDisable="{str(self.collection_auto_disable).lower()}">'
            f'<RigidBody DEF="{name}_B" containerField="bodies" linearVelocity="{self.speed} 0 0" '
            f'autoDisable="{str(self.body_auto_disable).lower()}" disableLinearSpeed="0.03125" '
            'disableAngularSpeed="0.03125" disableTime="0.125"/></RigidBodyCollection>'
        )

    def predict(self, sends):
        prediction = Prediction()
        velocity = (self.speed, 0.0, 0.0)
        enabled = self.body_auto_disable and self.collection_auto_disable
        want, rule = velocity, "no-auto-disable"
        if enabled and abs(self.speed) <= 0.03125:
            prediction.store(2, "B.linearVelocity", exact(velocity), "quiet-duration")
            want, rule = ZERO, "disable-after-quiet"
        elif enabled:
            rule = "over-threshold"
        prediction.store(self.clock.ticks - 1, "B.linearVelocity", exact(want), rule)
        return prediction

MODELS = [AutoDisableMotion]

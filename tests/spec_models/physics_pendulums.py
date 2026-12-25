"""Bodies swinging under gravity on a joint (clause 37), at the collection's default settings.

Pendulum hangs a small body on a lever from each joint type that turns. Nothing
but the weight does work on it, so it moves as the compound pendulum of its
mass, moment and lever. The collection keeps its default constantForceMix, or
one near it, which softens the joint by far less than the model's tolerance.
"""

from __future__ import annotations

import math

from . import x3dmath as xm
from ._physics_detail import within_all
from .framework import Prediction, Rule
from .physics_bodies import moments, vec
from .physics_drives import AXES, body, joint, times
from .physics_fields import PhysicsModel
from .physics_joints import cross

GRAVITY = 9.8       # the default gravity is 0 -9.8 0
UP = (0.0, 1.0, 0.0)


def swing(angle, pull, time, steps=400):
    """Angle from straight down and its rate, `time` after a release at rest; angle'' = -pull sin(angle)."""
    h, rate = time / steps, 0.0
    for _ in range(steps):
        k1, l1 = rate, -pull * math.sin(angle)
        k2, l2 = rate + h / 2 * l1, -pull * math.sin(angle + h / 2 * k1)
        k3, l3 = rate + h / 2 * l2, -pull * math.sin(angle + h / 2 * k2)
        k4, l4 = rate + h * l3, -pull * math.sin(angle + h * k3)
        angle += h / 6 * (k1 + 2 * k2 + 2 * k3 + k4)
        rate += h / 6 * (l1 + 2 * l2 + 2 * l3 + l4)
    return angle, rate


class Pendulum(PhysicsModel):
    """A body released at rest on a lever, held by the world or by a fixed body."""

    parts = {"B": "RigidBody"}
    stored = {"B.position": "SFVec3f", "B.linearVelocity": "SFVec3f"}
    rules = {
        "swing": Rule("37.4.11", "Gravity alone moves the body, and the joint holds its distance from the "
                      "anchor: it swings as a pendulum."),
        "speed": Rule("37.4.11", "The joint does no work, so the body is as fast as its fall makes it."),
    }
    ticks = 120
    attributes = ""

    def configure(self, rng):
        self.axis = rng.choice((AXES[0], AXES[2]))
        self.lever = rng.choice((1.0, 2.0, 4.0, 6.0))
        self.angle = rng.choice((-1.0, 1.0)) * rng.uniform(0.5, 1.6)
        self.mass = rng.choice((0.1, 1.0, 5.0))
        self.gyration = rng.choice((0.05, 0.13, 0.4))       # the radius of gyration
        self.anchor = tuple(rng.choice((-2.0, 0.0, 3.0)) for _ in range(3))
        self.world = rng.random() < 0.5
        self.mix = rng.choice(("", "", ' constantForceMix="0.001"', ' constantForceMix="0"'))

    def at(self, angle):
        """The direction from the anchor to the body."""
        out = cross(self.axis, xm.scale(UP, -1.0))
        return xm.add(xm.scale(UP, -math.cos(angle)), xm.scale(out, math.sin(angle)))

    def xml(self, name):
        moment = self.mass * self.gyration ** 2
        start = xm.add(self.anchor, xm.scale(self.at(self.angle), self.lever))
        attributes = self.attributes.format(axis=vec(self.axis), other=vec(UP))
        bob = body(f"{name}_B", f'mass="{self.mass}" position="{vec(start)}" '
                   f'inertia="{moments(moment, moment, moment)}"')
        content = (("" if self.world else body(f"{name}_G", 'fixed="true"')) + bob
                   + joint(self.node, f"{name}_J", f'anchorPoint="{vec(self.anchor)}" {attributes}',
                           None if self.world else f"{name}_G", f"{name}_B"))
        return f'<RigidBodyCollection DEF="{name}"{self.mix}>{content}</RigidBodyCollection>'

    def predict(self, sends):
        p = Prediction()
        pull = GRAVITY * self.lever / (self.lever ** 2 + self.gyration ** 2)
        fastest = self.lever * math.sqrt(2 * pull * (1 - math.cos(self.angle)))
        for tick in range(10, self.clock.ticks, 10):
            states = [swing(self.angle, pull, t) for t in times(self.clock, tick)]
            # The integrator may be first order in the step.
            late = 2.5 / self.clock.fps
            p.store(tick, "B.position", within_all(
                [xm.add(self.anchor, xm.scale(self.at(a), self.lever)) for a, _ in states],
                fastest * late + 5e-3), "swing")
            along = [self.at(a + math.pi / 2) for a, _ in states]
            p.store(tick, "B.linearVelocity", within_all(
                [xm.scale(d, self.lever * rate) for d, (_, rate) in zip(along, states)],
                (GRAVITY + fastest ** 2 / self.lever) * late + 5e-3), "speed")
        return p


def pendulum(node, attributes):
    return type(node.removesuffix("Joint") + "Pendulum", (Pendulum,), {
        "node": node, "parts": Pendulum.parts | {"J": node}, "attributes": attributes,
        "__module__": __name__, "__doc__": Pendulum.__doc__})


BallPendulum = pendulum("BallJoint", "")
SingleAxisHingePendulum = pendulum("SingleAxisHingeJoint", 'axis="{axis}"')
UniversalPendulum = pendulum("UniversalJoint", 'axis1="{axis}" axis2="{other}"')
DoubleAxisHingePendulum = pendulum("DoubleAxisHingeJoint", 'axis1="{axis}" axis2="{other}"')

MODELS = [BallPendulum, SingleAxisHingePendulum, UniversalPendulum, DoubleAxisHingePendulum]

"""Collision reporting (ISO/IEC 19775-1 §37.4.5 to §37.4.7), read from the clause.

CollisionActivity moves a sphere into a fixed sphere in a CollisionSpace and
observes the CollisionSensor's isActive and its one anonymous Contact after a
presentation frame; a separated pair is the control. ContactResponse sends one
Contact to a RigidBodyCollection whose two bodies have no geometry and feel no
force, so that contact alone changes their velocities.
"""

from __future__ import annotations

import math

from . import x3dmath as xm
from ._physics_detail import (
    PHYSICS_CLOCKS,
    ZERO,
)
from .framework import (
    Model,
    Prediction,
    Rule,
    Send,
    act,
    encode,
    exact,
    one_of,
)
from .geometry import cross


class CollisionActivity(Model):
    """Collision with a sphere carried in a nested collision space."""

    node = "CollisionSensor"
    root = "Group"
    parts = {"C": "CollisionSensor", "S": "CollisionSpace", "B": "RigidBody"}
    stored = {"C.isActive": "SFBool", "C.contacts": "MFNode"}
    covers = ("C.collider", "C.isActive", "C.contacts", "S.collidables")
    requires = ("physics",)
    ticks = 8
    clocks = PHYSICS_CLOCKS
    rules = {
        "separated": Rule("37.4.5", "The sensor is inactive for separated collidables."),
        "space-contact": Rule("37.4.6", "A contact inside a collision space counts as "
                              "a contact of the collidable objects.", "reading"),
        "contact-record": Rule("37.4.5", "The sensor reports a Contact node for the "
                               "colliding spheres.", "reading"),
    }

    def configure(self, rng):
        self.radius = rng.choice((0.5, 0.625, 0.75))
        self.direction = rng.choice((-1, 1))
        self.overlapping = rng.choice((True, False))
        if self.overlapping:
            near = self.direction * 1.5 * self.radius
            self.sends.append(Send(4, "B.set_position", "SFVec3f", (near, 0.0, 0.0)))

    def xml(self, name):
        def collidable(part):
            return (f'<CollidableShape DEF="{name}_{part}" containerField="geometry"><Shape>'
                    f'<Sphere radius="{self.radius}"/></Shape></CollidableShape>')

        return (
            f'<Group DEF="{name}"><RigidBodyCollection gravity="0 0 0">'
            f'<RigidBody fixed="true" containerField="bodies">{collidable("Floor")}</RigidBody>'
            f'<RigidBody DEF="{name}_B" position="{4 * self.direction} 0 0" containerField="bodies">'
            f'{collidable("Ball")}</RigidBody>'
            f'<CollisionCollection DEF="{name}_CC" containerField="collider">'
            f'<CollisionSpace DEF="{name}_S" useGeometry="true" containerField="collidables">'
            f'<CollidableShape USE="{name}_Floor" containerField="collidables"/></CollisionSpace>'
            f'<CollidableShape USE="{name}_Ball" containerField="collidables"/></CollisionCollection>'
            f'</RigidBodyCollection><CollisionSensor DEF="{name}_C">'
            f'<CollisionCollection USE="{name}_CC" containerField="collider"/>'
            '</CollisionSensor></Group>'
        )

    def predict(self, sends):
        prediction = Prediction()
        prediction.store(3, "C.isActive", exact(False), "separated")
        prediction.store(5, "C.isActive", exact(bool(sends)),
                         "space-contact" if sends else "separated")
        prediction.store(5, "C.contacts", exact(["Contact"] if sends else []),
                         "contact-record" if sends else "separated")
        return prediction


class ContactResponse(Model):
    """A Contact between two bodies, applied for one frame.

    The bodies are too heavy to turn except under the rule spin.

    The normal impulse brings the approach speed to the rebound speed, and
    friction acts within its cone. Both follow from the change of momentum.
    """

    node = "RigidBodyCollection"
    parts = {"One": "RigidBody", "Two": "RigidBody", "Hit": "Contact"}
    stored = {"One.linearVelocity": "SFVec3f", "Two.linearVelocity": "SFVec3f",
              "Two.angularVelocity": "SFVec3f"}
    covers = ("set_contacts", "Hit.body1", "Hit.body2",
              "Hit.position", "Hit.contactNormal", "Hit.bounce", "Hit.minBounceSpeed", "Hit.depth",
              "Hit.frictionCoefficients", "Hit.frictionDirection", "Hit.surfaceSpeed",
              "Hit.softnessErrorCorrection", "Hit.appliedParameters")
    requires = ("physics",)
    ticks = 8
    clocks = PHYSICS_CLOCKS
    HIT = 3
    rules = {
        "before": Rule("37.4.11", "Bodies with no force on them keep their velocity until a contact is sent."),
        "rebound": Rule("37.4.7", "The bodies part along the normal at bounce times their approach speed."),
        "slow": Rule("37.4.7", "Below minBounceSpeed the approach stops without a bounce."),
        "not-applied": Rule("37.4.7", "bounce has no effect unless appliedParameters lists BOUNCE."),
        "parting": Rule("37.2.4", "A contact does not hold together bodies that move apart.", "reading"),
        "friction": Rule("37.4.7", "Friction slows sliding by at most its coefficient times the normal "
                                   "impulse, and does not reverse it.", "reading"),
        "user-friction": Rule("37.4.7", "USER_FRICTION applies the first coefficient along frictionDirection "
                                        "and FRICTION_COEFFICIENT-2 the second across it."),
        "surface": Rule("37.4.7", "SPEED-1 moves the surface at surfaceSpeed along the first friction "
                                  "direction; which body it carries forward is left open.", "reading"),
        "correction": Rule("37.4.7", "softnessErrorCorrection is the part of depth corrected in one "
                                     "evaluation."),
        "spin": Rule("37.4.7", "The impulse acts at position, so off the centre of mass it also turns "
                               "the body."),
        "momentum": Rule("37.2.3", "The impulses on the two bodies are opposite."),
    }

    def configure(self, rng):
        self.rule = rng.choice([r for r in self.rules if r not in ("before", "momentum")])
        # Normal, first and second friction direction.
        self.normal, self.along, self.across = rng.choice((
            ((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0)),
            ((0.6, 0.8, 0.0), (0.8, -0.6, 0.0), (0.0, 0.0, 1.0)),
            ((0.0, 0.0, -1.0), (0.0, 1.0, 0.0), (1.0, 0.0, 0.0))))
        self.mass = rng.choice((1.0, 2.0)), rng.choice((1.0, 4.0))
        self.fixed = rng.random() < 0.4
        self.approach = rng.choice((1.0, 2.5, 4.0)) * (-1 if self.rule == "parting" else 1)
        self.slide = (rng.choice((-3.0, 0.5, 2.0)), 0.0)
        self.bounce = rng.choice((0.25, 0.5, 1.0))
        self.slowest = 8.0 if self.rule == "slow" else rng.choice((0.0, 0.5))
        self.applied = ["CONSTANT_FORCE", "ERROR_REDUCTION"]
        if self.rule != "not-applied":
            self.applied.append("BOUNCE")
        self.friction = (0.0, 0.0)
        self.surface = 0.0
        if self.rule in ("friction", "user-friction", "surface"):
            self.applied.append("FRICTION_COEFFICIENT-2")
            self.friction = rng.choice((0.25, 0.5)), rng.choice((0.0, 0.125))
        if self.rule in ("user-friction", "surface"):
            self.applied.append("USER_FRICTION")
        if self.rule == "user-friction":
            self.slide = rng.choice((-3.0, 0.5)), rng.choice((2.0, -1.0))
        if self.rule == "surface":
            self.applied.append("SPEED-1")
            self.slide, self.friction = (0.0, 0.0), (4.0, 0.0)
            self.surface = rng.choice((0.5, 0.75))
        # An offset along the first direction, across the normal and so the motion.
        self.lever, self.inertia = 0.0, 1e6
        if self.rule == "spin":
            self.lever, self.inertia = rng.choice((-1.0, 0.5, 1.5)), rng.choice((0.5, 2.0))
            self.fixed, self.slide = True, (0.0, 0.0)
        self.depth = self.error = 0.0
        if self.rule == "correction":
            self.bounce, self.approach = 0.0, 0.0
            self.depth, self.error = rng.choice((0.0625, 0.125)), rng.choice((0.25, 0.5, 1.0))
        self.sends.append(act(self.HIT, "send {name}.set_contacts {name}_Hit"))

    def velocity(self) -> tuple[float, float, float]:
        """The velocity of body 2 before the contact; the normal points to body 2."""
        v = xm.scale(self.normal, -self.approach)
        return xm.add(xm.add(v, xm.scale(self.along, self.slide[0])), xm.scale(self.across, self.slide[1]))

    def xml(self, name):
        applied = encode("MFString", self.applied)
        contact = (f"<Contact DEF=\"{name}_Hit\" appliedParameters='{applied}' "
                   f'contactNormal="{encode("SFVec3f", self.normal)}" bounce="{self.bounce}" '
                   f'minBounceSpeed="{self.slowest}" depth="{self.depth}" softnessConstantForceMix="0" '
                   f'softnessErrorCorrection="{self.error}" frictionDirection="{encode("SFVec3f", self.along)}" '
                   f'frictionCoefficients="{self.friction[0]} {self.friction[1]}" '
                   f'surfaceSpeed="{self.surface} 0" position="{encode("SFVec3f", xm.scale(self.along, self.lever))}">'
                   f'<RigidBody USE="{name}_One" containerField="body1"/>'
                   f'<RigidBody USE="{name}_Two" containerField="body2"/></Contact>')
        still = 'inertia="{0} 0 0 0 {0} 0 0 0 {0}"'.format(self.inertia)
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0">'
                f'<RigidBody DEF="{name}_One" containerField="bodies" mass="{self.mass[0]}" {still} '
                f'fixed="{str(self.fixed).lower()}"/>'
                f'<RigidBody DEF="{name}_Two" containerField="bodies" mass="{self.mass[1]}" {still} '
                f'linearVelocity="{encode("SFVec3f", self.velocity())}"/></RigidBodyCollection>'
                f'<Script><field name="hit" type="SFNode" accessType="initializeOnly">{contact}</field></Script>')

    def outcomes(self) -> list[tuple[float, float, float]]:
        """The change of the velocity of body 2 relative to body 1, one per allowed reading."""
        bounces = "BOUNCE" in self.applied and self.approach > self.slowest
        away = self.bounce * self.approach if bounces else 0.0
        push = max(0.0, self.approach + away)
        if self.rule == "correction":
            push = self.depth * self.error * self.clock.fps
        # The mass the impulse meets at the point: 1/m_point = 1/m + lever^2 / I.
        push /= 1 + self.mass[1] * self.lever ** 2 / self.inertia if self.rule == "spin" else 1
        limits = [mu * push for mu in self.friction]
        if self.rule == "surface":
            return [xm.add(xm.scale(self.normal, push), xm.scale(self.along, sign * min(self.surface, limits[0])))
                    for sign in (1, -1)]
        if self.rule == "friction":     # both coefficients act along the sliding direction and across it
            limits[1] = 0.0
        change = xm.scale(self.normal, push)
        for axis, slide, limit in zip((self.along, self.across), self.slide, limits):
            change = xm.add(change, xm.scale(axis, -math.copysign(min(abs(slide), limit), slide)))
        return [change]

    def predict(self, sends):
        p = Prediction()
        before = self.velocity()
        # The clause leaves the length of the physics step to the browser, and the
        # speed that corrects a depth in one evaluation depends on it.
        atol = 0.08 * self.depth * self.error * self.clock.fps + 1e-3
        for tick in range(self.clock.ticks):
            if not sends or tick < self.HIT:
                p.store(tick, "Two.linearVelocity", exact(before, atol=1e-5), "before")
            elif tick > self.HIT + 1:
                share = 1.0 if self.fixed else self.mass[0] / sum(self.mass)
                two = [xm.add(before, xm.scale(c, share)) for c in self.outcomes()]
                one = [ZERO if self.fixed else xm.scale(c, share - 1) for c in self.outcomes()]
                p.store(tick, "Two.linearVelocity", one_of(*two, atol=atol), self.rule)
                if self.rule == "spin":
                    turn = self.lever * self.mass[1] * xm.norm(xm.sub(two[0], before)) / self.inertia
                    p.store(tick, "Two.angularVelocity", exact(
                        xm.scale(cross(self.along, self.normal), turn), atol=1e-3), "spin")
                p.store(tick, "One.linearVelocity", one_of(*one, atol=atol), "momentum")
        return p


MODELS = [CollisionActivity, ContactResponse]

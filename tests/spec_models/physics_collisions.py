"""Collision reporting (ISO/IEC 19775-1 §37.4.5 to §37.4.7), read from the clause.

CollisionActivity moves a sphere into a fixed sphere in a CollisionSpace and
observes the CollisionSensor's isActive and its one anonymous Contact after a
presentation frame; a separated pair is the control.
"""

from __future__ import annotations

from ._physics_detail import (
    PHYSICS_CLOCKS,
)
from .framework import (
    Model,
    Prediction,
    Rule,
    Send,
    exact,
)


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

MODELS = [CollisionActivity]

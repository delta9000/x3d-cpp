"""What drives a rigid body (ISO/IEC 19775-1 clause 37), read from the clause.

HingeMotors and MotorTorques turn bodies with the motors of DoubleAxisHingeJoint
and MotorJoint, MassDensity with a torque on a body whose inertia comes from a
massDensityModel. HingeLimitChange and SliderLimitChange move a joint's limit while the model
runs, ahead of the body or past it. ContactValues reads the Contact nodes of a
CollisionSensor from a Script.
"""

from __future__ import annotations

from dataclasses import dataclass

from . import x3dmath as xm
from ._physics_detail import ZERO, plans, turn, within, within_all
from .framework import Model, Prediction, Relative, Rule, Send, Want, encode, exact, one_of

FAST = [(64, 0.0)]
AXES = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
INERTIA = 0.5
ROUND = 'inertia="{0} 0 0 0 {0} 0 0 0 {0}"'.format(INERTIA)


def times(clock, tick):
    """How long the model may have run by a tick, under each clock plan of 37.2.2.1."""
    return [sum(h for k in range(tick + 1) for h in plan.steps(k, True)) for plan in plans(1.0 / clock.fps)]


def near(values, atol) -> Want:
    return one_of(*dict.fromkeys(values), atol=atol)


def body(name, extra="", content="", field="bodies"):
    return f'<RigidBody DEF="{name}" containerField="{field}" {extra}>{content}</RigidBody>'


def joint(node, name, attributes, one, two):
    """A joint that sends all its outputs; `one` may be None for the world."""
    first = f'<RigidBody USE="{one}" containerField="body1"/>' if one else ""
    return (f'<{node} DEF="{name}" containerField="joints" forceOutput=\'"ALL"\' {attributes}>{first}'
            f'<RigidBody USE="{two}" containerField="body2"/></{node}>')


class HingeMotors(Model):
    """The two motors of a DoubleAxisHingeJoint on a body whose centre is the anchor."""

    node = "DoubleAxisHingeJoint"
    root = "RigidBodyCollection"
    parts = {"J": "DoubleAxisHingeJoint", "B": "RigidBody"}
    stored = {"J.hinge1AngleRate": "SFFloat", "J.hinge2AngleRate": "SFFloat"}
    covers = ("J.desiredAngularVelocity1", "J.desiredAngularVelocity2", "J.maxTorque1", "J.maxTorque2",
              "J.hinge1AngleRate", "J.hinge2AngleRate")
    requires = ("physics",)
    solo = True
    ticks = 40
    clocks = FAST
    rules = {
        "speed-1": Rule("37.4.8", "Motor 1 brings hinge1AngleRate to desiredAngularVelocity1, in the same sense."),
        "speed-2": Rule("37.4.8", "Motor 2 brings hinge2AngleRate to desiredAngularVelocity2, in the same sense."),
    }

    def configure(self, rng):
        first = rng.randrange(3)
        self.axes = AXES[first], AXES[(first + rng.choice((1, 2))) % 3]
        self.grounded = rng.random() < 0.7       # body 1 is a fixed body, or the world
        self.speeds = tuple(rng.choice((-2.0, -0.75, 0.5, 1.5)) for _ in range(2))

    def xml(self, name):
        attributes = " ".join(
            f'axis{n}="{encode("SFVec3f", axis)}" desiredAngularVelocity{n}="{speed}" maxTorque{n}="40"'
            for n, axis, speed in zip((1, 2), self.axes, self.speeds))
        ground = body(f"{name}_G", 'fixed="true"') if self.grounded else ""
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" constantForceMix="0">{ground}'
                f'{body(f"{name}_B", ROUND)}'
                + joint(self.node, f"{name}_J", attributes, f"{name}_G" if self.grounded else None, f"{name}_B")
                + '</RigidBodyCollection>')

    def predict(self, sends):
        p = Prediction()
        for tick in (16, self.clock.ticks - 1):
            for n, speed in zip((1, 2), self.speeds):
                p.store(tick, f"J.hinge{n}AngleRate", exact(speed, atol=0.01), f"speed-{n}")
        return p


class MotorTorques(Model):
    """The torques of a MotorJoint on two free bodies that spin already.

    The clause does not say which body turns in the positive sense, so each may.
    """

    node = "MotorJoint"
    root = "RigidBodyCollection"
    parts = {"J": "MotorJoint", "One": "RigidBody", "Two": "RigidBody"}
    stored = {"One.angularVelocity": "SFVec3f", "Two.angularVelocity": "SFVec3f"}
    covers = ("J.enabledAxes", *(f"J.{field}" for n in (1, 2, 3) for field in (f"motor{n}Axis", f"axis{n}Torque")))
    requires = ("physics",)
    solo = True
    ticks = 48
    clocks = FAST
    rules = {
        "axis-1": Rule("37.4.9", "motor1Axis is anchored to the global frame of reference, and "
                       "axis1Torque is the torque about it."),
        "axis-2": Rule("37.4.9", "motor2Axis is anchored to the frame of reference of body 1."),
        "axis-3": Rule("37.4.9", "motor3Axis is anchored to the frame of reference of body 2."),
        "enabled-axes": Rule("37.4.9", "Only the first enabledAxes motors apply torque."),
        "no-axis": Rule("37.4.9", "A motor axis of 0 0 0 applies no torque."),
    }

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        first = rng.randrange(3)
        axes = AXES[first], AXES[(first + 1) % 3], AXES[(first + 2) % 3]
        self.enabled, self.torques, self.axes = 3, [0.0, 0.0, 0.0], list(axes)
        torque = rng.choice((-1.0, 0.5, 1.5))
        if self.rule.startswith("axis"):
            motor = int(self.rule[-1]) - 1
            self.torques[motor] = torque
            self.enabled = rng.randrange(motor + 1, 4)
        elif self.rule == "enabled-axes":
            self.enabled = rng.randrange(3)
            self.torques[self.enabled:] = [torque] * (3 - self.enabled)
        else:
            motor = rng.randrange(3)
            self.torques[motor], self.axes[motor] = torque, ZERO
        # The bodies turn across the axes, in different ways, so the frames part.
        self.spins = (xm.add(xm.scale(axes[0], 1.0), xm.scale(axes[1], 2.0)),
                      xm.add(xm.scale(axes[1], -1.5), xm.scale(axes[0], 1.5)))

    def xml(self, name):
        attributes = f'enabledAxes="{self.enabled}" ' + " ".join(
            f'motor{n}Axis="{encode("SFVec3f", axis)}" axis{n}Torque="{torque}"'
            for n, axis, torque in zip((1, 2, 3), self.axes, self.torques))
        bodies = "".join(
            body(f"{name}_{part}", f'{ROUND} position="{x} 0 0" angularVelocity="{encode("SFVec3f", spin)}"')
            for part, x, spin in zip(("One", "Two"), (-5, 5), self.spins))
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0">{bodies}'
                + joint(self.node, f"{name}_J", attributes, f"{name}_One", f"{name}_Two")
                + '</RigidBodyCollection>')

    def spins_after(self, seconds, sign):
        """Both angular velocities; `sign` is the sense in which body 1 turns."""
        spins, turns = list(self.spins), [(1.0, 0.0, 0.0, 0.0)] * 2
        steps = 256
        h = seconds / steps
        for _ in range(steps):
            torque = ZERO
            for motor in range(self.enabled):
                axis = self.axes[motor]
                if motor:
                    axis = xm.rotate(turns[motor - 1], axis)
                torque = xm.add(torque, xm.scale(axis, self.torques[motor]))
            for i, sense in enumerate((sign, -sign)):
                spins[i] = xm.add(spins[i], xm.scale(torque, sense * h / INERTIA))
                turns[i] = turn(turns[i], spins[i], h)
        return spins

    def predict(self, sends):
        p = Prediction()
        for tick in (24, self.clock.ticks - 1):
            for i, part in enumerate(("One", "Two")):
                values = [self.spins_after(t, sign)[i]
                          for t in dict.fromkeys(times(self.clock, tick)) for sign in (1, -1)]
                p.store(tick, f"{part}.angularVelocity", within_all(values, 0.05), self.rule)
        return p


class MassDensity(Model):
    """A torque about one axis of a body whose mass a massDensityModel spreads."""

    node = "RigidBody"
    root = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    stored = {"B.angularVelocity": "SFVec3f"}
    covers = ("B.massDensityModel", "B.mass", "B.torques")
    requires = ("physics",)
    solo = True
    ticks = 32
    clocks = FAST
    WHY = "The mass spread evenly through a solid {} about its centre gives its inertia."
    rules = {
        "box": Rule("37.4.10", WHY.format("Box"), "reading"),
        "sphere": Rule("37.4.10", WHY.format("Sphere"), "reading"),
        "cone": Rule("37.4.10", WHY.format("Cone"), "reading"),
    }

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        self.axis = rng.randrange(3)
        self.mass = rng.choice((1.0, 2.5))
        self.size = rng.sample((0.5, 1.0, 1.5, 2.0, 3.0), 3)
        self.torque = rng.choice((-1.0, 0.5))

    def solid(self):
        """The model, and the inertia about each axis."""
        a, b, c = self.size
        if self.rule == "box":
            return (f'<Box containerField="massDensityModel" size="{a} {b} {c}"/>',
                    [self.mass * s / 12 for s in (b * b + c * c, a * a + c * c, a * a + b * b)])
        if self.rule == "sphere":
            return f'<Sphere containerField="massDensityModel" radius="{a}"/>', [0.4 * self.mass * a * a] * 3
        across = self.mass * 3 * (a * a / 20 + b * b / 80)
        return (f'<Cone containerField="massDensityModel" bottomRadius="{a}" height="{b}"/>',
                [across, 0.3 * self.mass * a * a, across])

    def xml(self, name):
        model, _ = self.solid()
        torque = encode("SFVec3f", xm.scale(AXES[self.axis], self.torque))
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0">'
                + body(f"{name}_B", f'mass="{self.mass}" torques="{torque}"', model) + '</RigidBodyCollection>')

    def predict(self, sends):
        p = Prediction()
        rate = self.torque / self.solid()[1][self.axis]
        tick = self.clock.ticks - 1
        # Values between the shortest and the longest time the model may have run.
        spun = [rate * t for t in times(self.clock, tick)]
        p.store(tick, "B.angularVelocity", within_all([xm.scale(AXES[self.axis], w) for w in spun],
                                                      0.01 * max(map(abs, spun)) + 1e-4), self.rule)
        return p


class LimitChange(Model):
    """A body moves along the free axis of a joint, and a limit moves."""

    root = "RigidBodyCollection"
    requires = ("physics",)
    solo = True
    ticks = 48
    clocks = FAST
    CHANGE = 16
    limit_rules = {
        "moved": Rule("37.4.12", "A body stops at the limit that holds when it gets there, not at an "
                      "earlier one."),
        "kept": Rule("37.4.12", "With stopErrorCorrection 0 a body past its limit is not brought back; "
                     "it moves no further."),
        "corrected": Rule("37.4.12", "With stopErrorCorrection 1 a body past its limit is brought back "
                          "in one step."),
    }

    def attributes(self):
        return (f'axis="{encode("SFVec3f", self.axis)}" stopBounce="0" '
                f'stopErrorCorrection="{0 if self.rule == "kept" else 1}"')

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        self.axis = rng.choice(AXES)
        self.grounded = rng.random() < 0.7
        self.speed = rng.choice((1.0, 2.0)) * (rng.choice((-1, 1)) if self.two_sided else 1)
        gone = abs(self.speed) * self.CHANGE / self.clock.fps      # by the change
        self.limit = gone + 0.125 if self.rule == "moved" else 0.5 * gone
        self.wide = 1.5 if self.rule != "moved" or rng.random() < 0.5 else gone + 0.0625
        for field, value in self.limits(self.limit).items():
            self.sends.append(Send(self.CHANGE, f"J.set_{field}", "SFFloat", value))

    def xml(self, name):
        wide = " ".join(f'{field}="{value}"' for field, value in self.limits(self.wide).items())
        attributes = f"{self.attributes()} {wide}"
        motion = encode("SFVec3f", xm.scale(self.axis, self.speed))
        ground = body(f"{name}_G", 'fixed="true"') if self.grounded else ""
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" constantForceMix="0">{ground}'
                f'{body(f"{name}_B", ROUND + f""" {self.velocity}="{motion}" """)}'
                + joint(self.node, f"{name}_J", attributes, f"{name}_G" if self.grounded else None, f"{name}_B")
                + '</RigidBodyCollection>')

    def predict(self, sends):
        p = Prediction()
        senses = (-1, 1) if self.two_sided else (1,)     # which sense of a turn is positive is not stated
        slack = 2.5 * abs(self.speed) / self.clock.fps
        before = [abs(self.speed) * t for t in times(self.clock, self.CHANGE - 1)]
        if len(sends) < len(self.sends):
            return p
        for tick in (self.CHANGE + 4, self.CHANGE + 16, self.clock.ticks - 1):
            if self.rule == "kept":
                want = near([s * g for s in senses for g in before], slack)
            elif self.rule == "corrected":       # the push back may carry it on to the other limit
                lowest = -self.limit if self.two_sided else 0.0
                want = exact((lowest + self.limit) / 2, atol=(self.limit - lowest) / 2 + 2e-3)
            elif tick < self.CHANGE + 16:
                continue
            else:
                want = near([s * self.limit for s in senses], 5e-3)
            p.store(tick, f"J.{self.measure}", want, self.rule)
        return p


class HingeLimitChange(LimitChange):
    """The limits of a SingleAxisHingeJoint."""

    node = "SingleAxisHingeJoint"
    parts = {"J": "SingleAxisHingeJoint", "B": "RigidBody"}
    stored = {"J.angle": "SFFloat"}
    covers = ("J.minAngle", "J.maxAngle", "J.stopErrorCorrection", "J.angle")
    rules = LimitChange.limit_rules
    two_sided, measure, velocity = True, "angle", "angularVelocity"

    @staticmethod
    def limits(limit):
        return {"minAngle": -limit, "maxAngle": limit}


class SliderLimitChange(LimitChange):
    """The limits of a SliderJoint, whose separation starts at 0."""

    node = "SliderJoint"
    parts = {"J": "SliderJoint", "B": "RigidBody"}
    stored = {"J.separation": "SFFloat"}
    covers = ("J.minSeparation", "J.maxSeparation", "J.stopErrorCorrection", "J.separation")
    rules = {r: Rule("37.4.13", rule.text) for r, rule in LimitChange.limit_rules.items()}
    two_sided, measure, velocity = False, "separation", "linearVelocity"

    @staticmethod
    def limits(limit):
        return {"maxSeparation": limit}


SEEN = {"normal": ("SFVec3f", "contactNormal"), "place": ("SFVec3f", "position"), "deep": ("SFFloat", "depth"),
        "bounce": ("SFFloat", "bounce"), "slowest": ("SFFloat", "minBounceSpeed"),
        "friction": ("SFVec2f", "frictionCoefficients"), "surface": ("SFVec2f", "surfaceSpeed"),
        "slip": ("SFVec2f", "slipCoefficients"), "mix": ("SFFloat", "softnessConstantForceMix"),
        "correction": ("SFFloat", "softnessErrorCorrection"),
        "mass1": ("SFFloat", "body1.mass"), "mass2": ("SFFloat", "body2.mass"),
        "radius1": ("SFFloat", "geometry1.shape.geometry.radius"),
        "radius2": ("SFFloat", "geometry2.shape.geometry.radius")}
MASSES = 3.0, 5.0


@dataclass(frozen=True)
class Follows:
    """The value that goes with each of MASSES."""

    values: tuple

    def __call__(self, mass):
        return exact(self.values[MASSES.index(mass)])


class ContactValues(Model):
    """The Contact that a CollisionSensor sends when one sphere is put into another."""

    node = "CollisionSensor"
    root = "Group"
    parts = {"C": "CollisionSensor", "Read": "Script", "B": "RigidBody", "Hit": "Contact",
             "All": "CollisionCollection"}
    script_fields = {"Read": {f: (t, "outputOnly") for f, (t, _) in SEEN.items()}}
    stored = {f"Read.{f}": t for f, (t, _) in SEEN.items()}
    covers = ("C.contacts", *(f"Hit.{field.partition('.')[0]}" for _, field in SEEN.values()),
              *(f"All.{field}" for field in ("bounce", "minBounceSpeed", "frictionCoefficients", "surfaceSpeed",
                                             "slipFactors", "softnessConstantForceMix", "softnessErrorCorrection")))
    requires = ("physics",)
    solo = True
    ticks = 8
    clocks = FAST
    HIT = 3
    rules = {
        "normal": Rule("37.4.7", "contactNormal is the unit normal between the two bodies; which way it "
                       "points is not stated."),
        "place": Rule("37.4.7", "position is where the bodies touch: within their overlap.", "reading"),
        "depth": Rule("37.4.7", "depth is how deep the bodies intersect along the normal."),
        "pair": Rule("37.4.7", "body1 and body2 are the two bodies, in an order that is not stated, and "
                     "geometry1 and geometry2 the collidable of each."),
        "defaults": Rule("37.4.4", "A contact takes its response parameters from the CollisionCollection."),
    }

    def configure(self, rng):
        self.radii = rng.choice((0.5, 1.0)), rng.choice((0.75, 1.25))
        self.overlap = rng.choice((0.0625, 0.125))
        self.direction = rng.choice((*AXES, (0.0, 0.6, -0.8), (-0.6, 0.0, 0.8), (-0.8, 0.6, 0.0)))
        self.centre = rng.choice((ZERO, (2.0, -1.0, 0.5)))
        self.common = {
            "bounce": rng.choice((0.25, 0.5)), "minBounceSpeed": rng.choice((0.25, 2.0)),
            "frictionCoefficients": rng.choice(((0.25, 0.5), (0.125, 0.0))),
            "surfaceSpeed": rng.choice(((0.5, 0.25), (0.0, 1.0))),
            "slipFactors": rng.choice(((0.25, 0.75), (0.5, 0.125))),
            "softnessConstantForceMix": rng.choice((0.0, 0.25)), "softnessErrorCorrection": rng.choice((0.5, 0.25))}
        apart = sum(self.radii) - self.overlap
        self.sends.append(Send(self.HIT, "B.set_position", "SFVec3f",
                               tuple(xm.f32(c) for c in xm.add(self.centre, xm.scale(self.direction, apart)))))

    def xml(self, name):
        def ball(part, radius):
            return (f'<CollidableShape DEF="{name}_{part}" containerField="geometry"><Shape>'
                    f'<Sphere radius="{radius}"/></Shape></CollidableShape>')
        types = {"frictionCoefficients": "SFVec2f", "surfaceSpeed": "SFVec2f", "slipFactors": "SFVec2f"}
        common = " ".join(f"{f}='{encode(types.get(f, 'SFFloat'), v)}'" for f, v in self.common.items())
        fields = "".join(f'<field name="{f}" type="{t}" accessType="outputOnly"/>' for f, (t, _) in SEEN.items())
        code = " ".join(f"{f} = c.{field};" for f, (_, field) in SEEN.items())
        away = encode("SFVec3f", xm.add(self.centre, (9.0, 9.0, 9.0)))
        return (f'<Group DEF="{name}"><RigidBodyCollection gravity="0 0 0">'
                + body(f"{name}_G", f'fixed="true" mass="{MASSES[0]}" position="{encode("SFVec3f", self.centre)}"',
                       ball("Still", self.radii[0]))
                + body(f"{name}_B", f'mass="{MASSES[1]}" position="{away}"', ball("Ball", self.radii[1]))
                + f'<CollisionCollection DEF="{name}_All" containerField="collider" {common}>'
                f'<CollidableShape USE="{name}_Still" containerField="collidables"/>'
                f'<CollidableShape USE="{name}_Ball" containerField="collidables"/></CollisionCollection>'
                f'</RigidBodyCollection><CollisionSensor DEF="{name}_C">'
                f'<CollisionCollection USE="{name}_All" containerField="collider"/></CollisionSensor>'
                f'<Script DEF="{name}_Read"><field name="hit" type="MFNode" accessType="inputOnly"/>{fields}'
                # Holds the place of the Contact the sensor makes.
                f'<field name="like" type="SFNode" accessType="initializeOnly"><Contact DEF="{name}_Hit"/></field>'
                f"<![CDATA[ecmascript: var done = false; function hit(all) {{ if (done || !all.length) return; "
                f"done = true; var c = all[0]; {code} }}]]></Script>"
                f'<ROUTE fromNode="{name}_C" fromField="contacts" toNode="{name}_Read" toField="hit"/></Group>')

    def predict(self, sends):
        p = Prediction()
        if not sends:
            return p
        tick = self.HIT + 2     # a contact may be sent in the frame that makes it or the next one
        middle = xm.add(self.centre, xm.scale(self.direction, self.radii[0] - self.overlap / 2))
        for f, (_, field) in SEEN.items():
            if f == "normal":
                p.store(tick, "Read.normal", within_all((self.direction, xm.scale(self.direction, -1.0)), 1e-3), "normal")
            elif f == "place":
                p.store(tick, "Read.place", within(middle, self.overlap / 2 + 1e-3), "place")
            elif f == "mass1":
                p.store(tick, "Read.mass1", one_of(*MASSES), "pair")
            elif f in ("mass2", "radius1", "radius2"):
                # What body 1 is decides the others.
                one = MASSES if f == "mass2" else self.radii[::-1]
                p.store(tick, f"Read.{f}", Relative((("Read.mass1", "SFFloat"),),
                                                    Follows(one if f == "radius2" else one[::-1])), "pair")
            elif f == "deep":
                p.store(tick, "Read.deep", exact(self.overlap, atol=1e-3), "depth")
            else:
                value = self.common["slipFactors" if field == "slipCoefficients" else field]
                p.store(tick, f"Read.{f}", exact(value), "defaults")
        return p


MODELS = [HingeMotors, MotorTorques, MassDensity, HingeLimitChange, SliderLimitChange, ContactValues]

"""Rigid body fields that act on a pair of bodies or on how the model is solved (clause 37).

JointBodies puts a joint of each type on another body while the model runs.
SliderStops and HingeStopChange run bodies into the stops of a
SliderJoint and a DoubleAxisHingeJoint. SuspensionCorrection compares two loaded
suspensions. OverlapCorrection starts two balls inside each other. FastSpin
turns a body quickly under both rotation models. Sleep takes the thresholds of
automatic disabling from the body and from its collection. LateCollidable gives
a body or a collider its collidable during the run, and ColliderLink throws a
ball at another with and without a collider on the collection.
"""

from __future__ import annotations

from dataclasses import dataclass

from . import x3dmath as xm
from ._physics_detail import ZERO, quat_exp, rot_want, within, within_all
from .framework import Model, Prediction, Relative, Rule, Send, Want, act, exact
from .physics_bodies import split_times, vec
from .physics_drives import AXES, FAST, ROUND, LimitChange, body, joint, near, times


class PhysicsModel(Model):
    root = "RigidBodyCollection"
    further = True
    requires = ("physics",)
    solo = True
    ticks = 40
    clocks = FAST


def collection(name, content, extra='constantForceMix="0"'):
    return f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" {extra}>{content}</RigidBodyCollection>'


# ------------------------------------------------------------------- joints

class JointBodies(PhysicsModel):
    """Free bodies at the joint's anchor are pushed across what the joint allows."""

    parts = {"One": "RigidBody", "Two": "RigidBody"}
    stored = {"One.position": "SFVec3f", "Two.position": "SFVec3f"}
    CHANGE = 12
    rules = {
        "held": Rule("37.3.3", "The joint holds body2 to body1, against a force."),
        "body2-in": Rule("37.3.3", "A body that becomes body2 is held from then on."),
        "body2-out": Rule("37.3.3", "A body that is body2 no longer moves under its force again."),
        "body1-in": Rule("37.3.3", "body2 is carried along by a new body1."),
    }
    attributes = ""

    def configure(self, rng):
        self.axis, self.other = rng.sample(AXES, 2)
        self.force = rng.choice((-3.0, 2.0))
        self.drift = rng.choice((-1.0, 0.5, 2.0))
        self.swap = rng.random() < 0.6          # give the joint another body2, or else another body1
        self.sends.append(act(self.CHANGE, "send {name}_J." + ("body2 {name}_Two" if self.swap else "body1 {name}_M")))

    def across(self, size):
        """Across the axis of a slider; no other joint lets its anchor move at all."""
        return xm.scale(self.other, size)

    def xml(self, name):
        push = f'forces="{vec(self.across(self.force))}"' if self.swap else ""
        attributes = self.attributes.format(axis=vec(self.axis), other=vec(self.other))
        return collection(name, (
            body(f"{name}_G", 'fixed="true"')
            # Heavy enough that the body it picks up does not slow it.
            + body(f"{name}_M", f'mass="1000000" linearVelocity="{vec(self.across(self.drift))}"')
            + body(f"{name}_One", f"{ROUND} {push}") + body(f"{name}_Two", f"{ROUND} {push}")
            + joint(self.node, f"{name}_J", attributes, f"{name}_G", f"{name}_One")))

    def predict(self, sends):
        p = Prediction()
        p.store(self.CHANGE - 1, "One.position", within(ZERO, 2e-3), "held")
        if not sends:
            return p
        for tick in (self.CHANGE + 12, self.clock.ticks - 1):
            spans = split_times(self.clock, self.CHANGE, tick)
            if not self.swap:
                p.store(tick, "One.position", within_all(
                    [self.across(self.drift * after) for _, after in spans], abs(self.drift) / 40), "body1-in")
                continue
            # From rest; the integrator may be first order in the step.
            slack = abs(self.force) * spans[-1][1] / self.clock.fps + 2e-3
            p.store(tick, "One.position", within_all(
                [self.across(0.5 * self.force * after ** 2) for _, after in spans], slack), "body2-out")
            fell = [self.force * before for before, _ in spans]     # the speed Two is caught at
            p.store(tick, "Two.position", within_all(
                [self.across(0.5 * v * before) for v, (before, _) in zip(fell, spans)],
                abs(self.force) * spans[-1][0] / 30 + 5e-3), "body2-in")
        return p


def joint_bodies(node, attributes):
    return type(node.removesuffix("Joint") + "Bodies", (JointBodies,), {
        "node": node, "parts": JointBodies.parts | {"J": node}, "covers": ("J.body1", "J.body2"),
        "attributes": attributes, "__module__": __name__, "__doc__": JointBodies.__doc__})


BallBodies = joint_bodies("BallJoint", "")
SingleAxisHingeBodies = joint_bodies("SingleAxisHingeJoint", 'axis="{axis}"')
DoubleAxisHingeBodies = joint_bodies("DoubleAxisHingeJoint", 'axis1="{axis}" axis2="{other}"')
UniversalBodies = joint_bodies("UniversalJoint", 'axis1="{axis}" axis2="{other}"')
SliderBodies = joint_bodies("SliderJoint", 'axis="{axis}" minSeparation="-90" maxSeparation="90"')


class SliderStops(PhysicsModel):
    """A body slides into maxSeparation."""

    node = "SliderJoint"
    parts = {"J": "SliderJoint", "B": "RigidBody"}
    stored = {"J.separation": "SFFloat", "J.separationRate": "SFFloat"}
    covers = ("J.stopBounce", "J.maxSeparation", "J.separation", "J.separationRate")
    rules = {
        "free": Rule("37.4.13", "Before the stop the body slides freely."),
        "bounce": Rule("37.4.13", "At the stop it bounces with stopBounce times the speed it came with.", "reading"),
    }

    def configure(self, rng):
        self.axis = rng.choice(AXES)
        self.speed = rng.choice((1.0, 2.0))
        self.limit = self.speed * 0.25
        self.bounce = rng.choice((0.0, 0.25, 0.5, 1.0))

    def xml(self, name):
        attributes = (f'axis="{vec(self.axis)}" minSeparation="0" maxSeparation="{self.limit}" '
                      f'stopBounce="{self.bounce}"')
        return collection(name, body(f"{name}_G", 'fixed="true"')
                          + body(f"{name}_B", f'{ROUND} linearVelocity="{vec(xm.scale(self.axis, self.speed))}"')
                          + joint(self.node, f"{name}_J", attributes, f"{name}_G", f"{name}_B"))

    def predict(self, sends):
        p = Prediction()
        slack = 2.5 * self.speed / self.clock.fps
        p.store(12, "J.separation", near([self.speed * t for t in times(self.clock, 12)], slack), "free")
        p.store(12, "J.separationRate", exact(self.speed, atol=5e-3), "free")
        for tick in (22, 28):       # the stop is hit at tick 16 and the other one after 32 at the earliest
            p.store(tick, "J.separationRate", exact(-self.bounce * self.speed, atol=5e-3), "bounce")
            back = [self.limit - self.bounce * self.speed * (t - 0.25) for t in times(self.clock, tick)]
            p.store(tick, "J.separation", near(back, slack), "bounce")
        return p


class HingeStopChange(LimitChange):
    """The limits of axis 1 of a DoubleAxisHingeJoint."""

    node = "DoubleAxisHingeJoint"
    further = True
    parts = {"J": "DoubleAxisHingeJoint", "B": "RigidBody"}
    stored = {"J.hinge1Angle": "SFFloat"}
    covers = ("J.minAngle1", "J.maxAngle1", "J.stop1ErrorCorrection", "J.hinge1Angle")
    rules = {r: Rule("37.4.8", rule.text.replace("stopError", "stop1Error"))
             for r, rule in LimitChange.limit_rules.items()}
    two_sided, measure, velocity = True, "hinge1Angle", "angularVelocity"

    @staticmethod
    def limits(limit):
        return {"minAngle1": -limit, "maxAngle1": limit}

    def attributes(self):
        across = AXES[(AXES.index(self.axis) + 1) % 3]
        return (f'axis1="{vec(self.axis)}" axis2="{vec(across)}" stop1Bounce="0" stop1ConstantForceMix="0" '
                f'stop1ErrorCorrection="{0 if self.rule == "kept" else 1}"')


@dataclass(frozen=True)
class Less:
    """Under a load along an axis, less far than another body that gave way."""

    axis: int
    load: float

    def __call__(self, weak):
        gives = weak[self.axis]
        if gives * self.load <= 0:
            return Want(((float("inf"),) * 3,))         # it must give way under the load
        slack = [1e-3] * 3
        slack[self.axis] = 0.49 * abs(gives)
        return exact(tuple(0.49 * gives if i == self.axis else 0.0 for i in range(3)), atol=tuple(slack))


class SuspensionCorrection(PhysicsModel):
    """Two loaded suspensions that differ in suspensionErrorCorrection alone."""

    node = "DoubleAxisHingeJoint"
    parts = {"J": "DoubleAxisHingeJoint", "Weak": "RigidBody", "Strong": "RigidBody"}
    stored = {"Weak.position": "SFVec3f", "Strong.position": "SFVec3f"}
    covers = ("J.suspensionErrorCorrection", "J.suspensionForce")
    ticks = 64
    rules = {"correction": Rule("37.4.8", "Under the same load the suspension that corrects more of its error "
                                "in a step gives way less.", "reading")}

    def configure(self, rng):
        self.axis, self.other = rng.sample(range(3), 2)
        self.load = rng.choice((-8.0, 6.0))
        self.force = rng.choice((0.05, 0.2))
        self.corrections = rng.choice(((0.1, 0.4), (0.2, 0.8), (0.1, 0.8)))

    def xml(self, name):
        axis, other = AXES[self.axis], AXES[self.other]
        content = body(f"{name}_G", 'fixed="true"')
        for part, correction in zip(("Weak", "Strong"), self.corrections):
            content += body(f"{name}_{part}", f'{ROUND} forces="{vec(xm.scale(axis, self.load))}"')
            content += joint(self.node, f"{name}_J" if part == "Weak" else f"{name}_K",
                             f'axis1="{vec(axis)}" axis2="{vec(other)}" suspensionForce="{self.force}" '
                             f'suspensionErrorCorrection="{correction}"', f"{name}_G", f"{name}_{part}")
        return collection(name, content)

    def predict(self, sends):
        p = Prediction()
        p.store(self.clock.ticks - 1, "Strong.position",
                Relative((("Weak.position", "SFVec3f"),), Less(self.axis, self.load)), "correction")
        return p


class NoStops(PhysicsModel):
    """Joints that have no angle limit, with every value of their stop fields."""

    parts = {"B": "RigidBody"}
    stored = {"B.orientation": "SFRotation", "B.angularVelocity": "SFVec3f"}
    rules = {"no-stop": Rule("37.4.9", "No field gives this joint an angle limit, so its stop fields change "
                             "nothing: the body turns freely all the way round.", "reading")}
    count = 3

    def configure(self, rng):
        self.axis, self.other = rng.sample(AXES, 2)
        self.rate = rng.choice((-12.0, 9.0))
        self.stops = {f"stop{n}{f}": rng.choice((0.0, 0.5, 1.0)) for n in range(1, self.count + 1)
                      for f in ("Bounce", "ErrorCorrection")}
        for _ in range(3):
            self.sends.append(Send(rng.randrange(1, 30), "J.set_" + rng.choice(list(self.stops)), "SFFloat",
                                   rng.choice((0.25, 0.75))))

    def xml(self, name):
        stops = " ".join(f'{k}="{v}"' for k, v in self.stops.items())
        axes = ('enabledAxes="3"' if self.count == 3
                else f'axis1="{vec(self.axis)}" axis2="{vec(self.other)}"')
        return collection(name, body(f"{name}_G", 'fixed="true"')
                          + body(f"{name}_B", f'{ROUND} angularVelocity="{vec(xm.scale(self.axis, self.rate))}"')
                          + joint(self.node, f"{name}_J", f"{axes} {stops}", f"{name}_G", f"{name}_B"))

    def predict(self, sends):
        p = Prediction()
        for tick in (12, 24, self.clock.ticks - 1):
            p.store(tick, "B.orientation", rot_want(
                [quat_exp(xm.scale(self.axis, self.rate), t) for t in times(self.clock, tick)], 0.02), "no-stop")
            p.store(tick, "B.angularVelocity", within(xm.scale(self.axis, self.rate), 1e-2 * abs(self.rate)),
                    "no-stop")
        return p


def no_stops(node, count):
    fields = tuple(f"J.stop{n}{f}" for n in range(1, count + 1) for f in ("Bounce", "ErrorCorrection"))
    rule = NoStops.rules["no-stop"]
    return type(node.removesuffix("Joint") + "Stops", (NoStops,), {
        "node": node, "parts": {**NoStops.parts, "J": node}, "count": count, "covers": fields,
        "rules": {"no-stop": Rule("37.4.9" if count == 3 else "37.4.14", rule.text, rule.kind)},
        "__module__": __name__, "__doc__": NoStops.__doc__})


MotorStops = no_stops("MotorJoint", 3)
UniversalStops = no_stops("UniversalJoint", 2)


# --------------------------------------------------------------- the bodies

class FastSpin(PhysicsModel):
    """A round body turns fast about one axis with no torque on it."""

    node = "RigidBody"
    parts = {"B": "RigidBody"}
    stored = {"B.orientation": "SFRotation", "B.angularVelocity": "SFVec3f"}
    covers = ("B.useFiniteRotation", "B.finiteRotationAxis", "B.orientation", "B.angularVelocity")
    rules = {
        "finite": Rule("37.4.10", "With useFiniteRotation TRUE a fast body keeps turning at its angularVelocity "
                       "about finiteRotationAxis."),
        "infinitesimal": Rule("37.4.10", "With useFiniteRotation FALSE it does so too, less accurately at a "
                              "high speed.", "reading"),
    }

    def configure(self, rng):
        self.finite = rng.random() < 0.6
        self.axis = rng.choice((*AXES, (0.6, 0.0, 0.8), (0.0, 0.8, -0.6)))
        self.rate = rng.choice((-40.0, -10.0, 25.0, 60.0))

    def xml(self, name):
        return collection(name, body(f"{name}_B", (
            f'{ROUND} angularVelocity="{vec(xm.scale(self.axis, self.rate))}" finiteRotationAxis="{vec(self.axis)}" '
            f'useFiniteRotation="{str(self.finite).lower()}"')))

    def predict(self, sends):
        p = Prediction()
        rule = "finite" if self.finite else "infinitesimal"
        for tick in (4, 12, self.clock.ticks - 1):
            turns = times(self.clock, tick)
            # An infinitesimal step of angle a turns by 2 atan(a / 2).
            short = 0.0 if self.finite else max(turns) * abs(self.rate) * (self.rate / 60) ** 2 / 12
            p.store(tick, "B.orientation", rot_want(
                [quat_exp(xm.scale(self.axis, self.rate), t) for t in turns], 0.01 + short), rule)
            p.store(tick, "B.angularVelocity", within(xm.scale(self.axis, self.rate), 1e-2 * abs(self.rate)), rule)
        return p


class Sleep(PhysicsModel):
    """A slow body under automatic disabling, its thresholds on the body or on the collection."""

    node = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    stored = {"B.linearVelocity": "SFVec3f", "B.angularVelocity": "SFVec3f"}
    covers = ("autoDisable", "disableLinearSpeed", "disableAngularSpeed", "disableTime",
              "B.disableLinearSpeed", "B.disableAngularSpeed", "B.disableTime", "B.autoDisable")
    ticks = 48
    rules = {
        "still-moving": Rule("37.4.11", "A body slower than both thresholds moves until disableTime has passed."),
        "disabled": Rule("37.4.11", "Then it is disabled, and stops."),
        "too-fast": Rule("37.4.11", "A body faster than the linear or the angular threshold goes on."),
    }

    def configure(self, rng):
        self.on_body = rng.random() < 0.5
        self.linear, self.angular = rng.choice((0.0625, 0.5)), rng.choice((0.0625, 0.5))
        self.time = rng.choice((0.125, 0.25))
        self.speeds = tuple(rng.choice((0.5, 0.5, 2.0)) * limit for limit in (self.linear, self.angular))
        self.axis = rng.choice(AXES)

    def xml(self, name):
        limits = (f'disableLinearSpeed="{self.linear}" disableAngularSpeed="{self.angular}" '
                  f'disableTime="{self.time}"')
        motion = " ".join(f'{f}="{vec(xm.scale(self.axis, v))}"'
                          for f, v in zip(("linearVelocity", "angularVelocity"), self.speeds))
        return collection(name, body(f"{name}_B", f'{ROUND} autoDisable="true" {motion} '
                                                  f'{limits if self.on_body else ""}'),
                          f'autoDisable="true" {"" if self.on_body else limits}')

    def predict(self, sends):
        p = Prediction()
        slow = self.speeds[0] < self.linear and self.speeds[1] < self.angular
        for tick, late in ((round(self.time * 64) - 4, False), (self.clock.ticks - 1, True)):
            for field, speed in zip(("linearVelocity", "angularVelocity"), self.speeds):
                stopped = slow and late
                p.store(tick, "B." + field, within(ZERO if stopped else xm.scale(self.axis, speed), 1e-4),
                        "disabled" if stopped else "still-moving" if slow else "too-fast")
        return p


# ------------------------------------------------------------- the colliders

def ball(name, part, radius):
    return (f'<CollidableShape DEF="{name}_{part}" containerField="geometry"><Shape><Sphere radius="{radius}"/>'
            '</Shape></CollidableShape>')


def collider(name, *parts):
    return (f'<CollisionCollection DEF="{name}_All" containerField="collider">'
            + "".join(f'<CollidableShape USE="{name}_{part}" containerField="collidables"/>' for part in parts)
            + "</CollisionCollection>")


class OverlapCorrection(PhysicsModel):
    """A fixed ball and a free one at rest inside it."""

    node = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    stored = {"B.position": "SFVec3f"}
    covers = ("errorCorrection", "maxCorrectionSpeed")
    rules = {
        "none": Rule("37.4.11", "With errorCorrection 0 or maxCorrectionSpeed 0 the overlap is not corrected."),
        "corrected": Rule("37.4.11", "Otherwise the bodies are moved apart, until at most a little of the overlap "
                          "is left.", "reading"),
        "capped": Rule("37.4.11", "maxCorrectionSpeed is the most speed the bodies are moved apart with."),
    }
    RADIUS = 1.0

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        self.axis = rng.choice((*AXES, (0.6, 0.0, 0.8)))
        self.depth = rng.choice((0.25, 0.5))
        self.correction, self.cap = rng.choice((0.4, 0.8, 1.0)), -1.0
        if self.rule == "none":
            self.correction, self.cap = rng.choice(((0.0, -1.0), (0.8, 0.0), (0.0, 1.0)))
        if self.rule == "capped":
            self.cap = rng.choice((0.125, 0.25, 0.5))

    def xml(self, name):
        start = xm.scale(self.axis, 2 * self.RADIUS - self.depth)
        return collection(name, body(f"{name}_G", 'fixed="true"', ball(name, "Still", self.RADIUS))
                          + body(f"{name}_B", f'{ROUND} position="{vec(start)}"', ball(name, "Ball", self.RADIUS))
                          + collider(name, "Still", "Ball"),
                          f'errorCorrection="{self.correction}" maxCorrectionSpeed="{self.cap}"')

    def predict(self, sends):
        p = Prediction()
        start = 2 * self.RADIUS - self.depth
        for tick in (8, 20, self.clock.ticks - 1):
            if self.rule == "none":
                want = within(xm.scale(self.axis, start), 1e-3)
            else:
                # Somewhere from `low` to `high` along the axis.
                low, high = start, 2 * self.RADIUS + 0.05
                if self.rule == "corrected":
                    if tick == 8:
                        continue
                    low, high = 2 * self.RADIUS - 0.05, 4 * self.RADIUS
                else:
                    longest = max(times(self.clock, tick)) + 1 / 60
                    high = min(high, start + self.cap * longest + 1e-3)
                    low = start + 0.25 * min(self.depth - 0.05, self.cap * min(times(self.clock, tick)))
                middle, half = (low + high) / 2, (high - low) / 2
                want = exact(xm.scale(self.axis, middle),
                             atol=tuple(abs(a) * half + 1e-3 for a in self.axis))
            p.store(tick, "B.position", want, self.rule)
        return p


class LateCollidable(PhysicsModel):
    """Two overlapping balls, one of which gets its collidable, or its place in the collider, late."""

    node = "CollisionCollection"
    root = "Group"
    parts = {"C": "CollisionSensor", "All": "CollisionCollection", "B": "RigidBody"}
    stored = {"C.isActive": "SFBool"}
    covers = ("All.collidables", "B.geometry")
    ticks = 14
    CHANGE = 5
    rules = {
        "absent": Rule("37.4.10", "A body without a collidable, or whose collidable is in no collider, does not "
                       "collide."),
        "geometry": Rule("37.4.10", "A collidable put into geometry lies at the body and collides from then on."),
        "collidables": Rule("37.4.4", "A collidable put into collidables collides from then on."),
        "taken-out": Rule("37.4.4", "One taken out of collidables collides no longer."),
    }

    def configure(self, rng):
        self.rule = rng.choice(("geometry", "collidables", "taken-out"))
        self.at = tuple(rng.choice((-3.0, 0.0, 2.0)) for _ in range(3))
        self.apart = xm.scale(rng.choice(AXES), rng.choice((-1.0, 1.0)))
        self.radii = rng.choice(((0.75, 0.5), (0.5, 1.0)))
        self.sends.append(act(self.CHANGE, {
            "geometry": "send {name}_B.geometry {name}_Ball",
            "collidables": "send {name}_All.collidables {name}_Still {name}_Ball",
            "taken-out": "send {name}_All.collidables {name}_Still"}[self.rule]))

    def xml(self, name):
        moving = ball(name, "Ball", self.radii[1])
        spare = ""
        if self.rule == "geometry":
            spare = (f'<Script><field name="spare" type="SFNode" accessType="initializeOnly">{moving}</field></Script>')
            moving = ""
        parts = ("Still",) if self.rule == "collidables" else ("Still", "Ball")
        # Too heavy for the push of a contact to part the balls within the run.
        return (f'<Group DEF="{name}">{spare}<RigidBodyCollection gravity="0 0 0">'
                + body(f"{name}_G", f'fixed="true" position="{vec(self.at)}"', ball(name, "Still", self.radii[0]))
                + body(f"{name}_B", f'mass="100000" position="{vec(xm.add(self.at, self.apart))}"', moving)
                + collider(name, *parts) + f'</RigidBodyCollection><CollisionSensor DEF="{name}_C">'
                f'<CollisionCollection USE="{name}_All" containerField="collider"/></CollisionSensor></Group>')

    def predict(self, sends):
        p = Prediction()
        out = self.rule == "taken-out"
        p.store(self.CHANGE - 1, "C.isActive", exact(out), "collidables" if out else "absent")
        if sends:       # a contact may be reported in the frame that makes it or a later one
            p.store(self.CHANGE + 3, "C.isActive", exact(not out), self.rule)
        return p


class ColliderLink(PhysicsModel):
    """A ball flies at a fixed one, beside a CollisionCollection that says how they bounce."""

    node = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    stored = {"B.position": "SFVec3f", "B.linearVelocity": "SFVec3f"}
    covers = ("collider",)
    rules = {
        "linked": Rule("37.4.11", "The collection's collider gives the contacts of its bodies their bounce."),
        "unlinked": Rule("37.4.11", "Without a collider the bodies collide all the same, and no "
                         "CollisionCollection's bounce applies to them.", "reading"),
    }

    def configure(self, rng):
        self.linked = rng.random() < 0.5
        self.axis = rng.choice((*AXES, (0.0, -0.6, 0.8)))
        self.speed = rng.choice((4.0, 8.0))
        self.bounce = rng.choice((0.5, 1.0))

    def xml(self, name):
        parts = collider(name, "Still", "Ball").replace(" containerField", f' bounce="{self.bounce}" containerField', 1)
        content = body(f"{name}_G", 'fixed="true"', ball(name, "Still", 0.5)) + body(
            f"{name}_B", f'{ROUND} position="{vec(xm.scale(self.axis, -1.5))}" '
                         f'linearVelocity="{vec(xm.scale(self.axis, self.speed))}"', ball(name, "Ball", 0.5))
        if self.linked:
            return collection(name, content + parts)
        return collection(name, content) + parts.replace(' containerField="collider"', "")

    def predict(self, sends):
        p = Prediction()
        tick = self.clock.ticks - 1
        rate = -self.bounce * self.speed if self.linked else 0.0
        rule = "linked" if self.linked else "unlinked"
        p.store(tick, "B.linearVelocity", within(xm.scale(self.axis, rate), 0.05), rule)
        # The balls meet after they have closed 0.5.
        far = [rate * (t - 0.5 / self.speed) - 1.0 for t in times(self.clock, tick)]
        p.store(tick, "B.position", within_all([xm.scale(self.axis, x) for x in far],
                                               0.05 + 2 * abs(rate) / self.clock.fps), rule)
        return p


MODELS = [BallBodies, SingleAxisHingeBodies, DoubleAxisHingeBodies, UniversalBodies, SliderBodies, SliderStops,
          HingeStopChange, SuspensionCorrection, MotorStops, UniversalStops, FastSpin, Sleep, OverlapCorrection,
          LateCollidable, ColliderLink]

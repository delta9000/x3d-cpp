"""Rigid bodies whose make-up changes, and where their collidables lie (clause 37).

BodyEdits changes what turns or holds one body while the model runs, and turns a
body about a centre of mass away from its position. Membership takes bodies and
joints out of a RigidBodyCollection and puts them in. Suspension loads the
suspension of a DoubleAxisHingeJoint. ColliderPlacement puts a
small fixed ball beside a solid that a CollisionSensor watches: the solid lies in
a CollidableShape inside a CollidableOffset, each with its own translation and
rotation, on a turned body. ColliderSwitches turns the same pair off and on at each level, and
compares a CollisionSpace's bounds test with its geometry test.
"""

from __future__ import annotations


from . import x3dmath as xm
from ._physics_detail import ZERO, plans, rot_want, unit_axis, within, within_all
from .framework import Model, Prediction, Rule, Send, act, encode, exact
from .physics_drives import AXES, FAST, ROUND, body, joint


def split_times(clock, change, tick):
    """How long the model ran before tick `change` and from it to `tick`, per clock plan of 37.2.2.1."""
    out = []
    for plan in plans(1.0 / clock.fps):
        steps = [sum(plan.steps(k, True)) for k in range(tick + 1)]
        out.append((sum(steps[:change]), sum(steps[change:])))
    return out


def vec(value):
    return encode("SFVec3f", value)


def moments(*diagonal):
    a, b, c = diagonal
    return f"{a} 0 0 0 {b} 0 0 0 {c}"


class BodyEdits(Model):
    """One body without gravity; one of its fields changes at tick CHANGE."""

    node = "RigidBody"
    root = "RigidBodyCollection"
    further = True
    parts = {"B": "RigidBody"}
    stored = {"B.position": "SFVec3f", "B.linearVelocity": "SFVec3f",
              "B.orientation": "SFRotation", "B.angularVelocity": "SFVec3f"}
    covers = ("B.inertia", "B.massDensityModel", "B.centerOfMass", "B.fixed", "B.forces", "B.torques")
    requires = ("physics",)
    solo = True
    ticks = 40
    clocks = FAST
    CHANGE = 12
    rules = {
        "inertia": Rule("37.4.10", "A new inertia decides how fast a torque turns the body from then on."),
        "density": Rule("37.4.10", "A new massDensityModel gives the body its inertia from then on.", "reading"),
        "freed": Rule("37.4.10", "A body that is no longer fixed moves under its forces."),
        "centre-spin": Rule("37.2.3", "A free body turns about its centerOfMass, which stays where it is."),
        "centre-force": Rule("37.4.10", "forces act at the centre of mass: they move the body and do not "
                             "turn it.", "reading"),
        "centre-moved": Rule("37.4.10", "A new centerOfMass is the point the body turns about from then on."),
    }

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        self.axis = rng.randrange(3)
        self.start = tuple(rng.choice((-1.0, 0.0, 0.5)) for _ in range(3))
        self.mass = rng.choice((1.0, 2.0))
        self.push = tuple(rng.choice((-2.0, 0.0, 1.0)) for _ in range(3))
        self.torque = rng.choice((-1.0, 0.5))
        self.before = rng.sample((0.5, 1.5, 2.0, 3.0), 3)
        self.after = rng.sample((0.25, 0.75, 1.25, 4.0), 3)
        # A centre of mass off the position, across the axis of the turn.
        side = AXES[(self.axis + rng.choice((1, 2))) % 3]
        self.centre = xm.scale(side, rng.choice((-0.75, 0.5, 1.0)))
        self.spin = rng.choice((-3.0, 2.0))
        if self.rule == "inertia":
            self.change(f"inertia {moments(*self.after)}")
        elif self.rule == "density":
            self.change("massDensityModel {name}_Second")
        elif self.rule == "freed":
            self.change("fixed false")
        elif self.rule == "centre-moved":
            self.change(f"centerOfMass {vec(self.centre)}")
            self.sends.append(Send(self.CHANGE, "B.set_angularVelocity", "SFVec3f", self.turning()))

    def change(self, text):
        self.sends.append(act(self.CHANGE, "send {name}_B." + text))

    def turning(self):
        return xm.scale(AXES[self.axis], self.spin)

    def box_moment(self, size):
        """The inertia of a solid Box about the axis of the torque."""
        a, b = (s for i, s in enumerate(size) if i != self.axis)
        return self.mass * (a * a + b * b) / 12

    def xml(self, name):
        fields, model, spare = {"position": vec(self.start), "mass": self.mass}, "", ""
        torque = vec(xm.scale(AXES[self.axis], self.torque))
        if self.rule == "inertia":
            fields |= {"torques": torque, "inertia": moments(*self.before)}
        elif self.rule == "density":
            fields["torques"] = torque
            model = f'<Box containerField="massDensityModel" size="{vec(self.before)}"/>'
            spare = (f'<Script><field name="spare" type="SFNode" accessType="initializeOnly">'
                     f'<Box DEF="{name}_Second" size="{vec(self.after)}"/></field></Script>')
        elif self.rule == "freed":
            fields |= {"fixed": "true", "forces": vec(self.push), "torques": torque,
                       "inertia": moments(*self.before)}
        else:
            fields["inertia"] = moments(0.5, 0.5, 0.5)
            if self.rule != "centre-moved":
                fields["centerOfMass"] = vec(self.centre)
            if self.rule == "centre-spin":
                fields["angularVelocity"] = vec(self.turning())
            if self.rule == "centre-force":
                fields["forces"] = vec(self.push)
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0">'
                + body(f"{name}_B", " ".join(f'{k}="{v}"' for k, v in fields.items()), model)
                + f'</RigidBodyCollection>{spare}')

    def predict(self, sends):
        p = Prediction()
        if len(sends) < len(self.sends):
            return p
        tick = self.clock.ticks - 1
        times = split_times(self.clock, self.CHANGE, tick)
        about = AXES[self.axis]
        if self.rule in ("inertia", "density", "freed"):
            first, second = self.before[self.axis], self.after[self.axis]
            if self.rule == "density":
                first, second = self.box_moment(self.before), self.box_moment(self.after)
            if self.rule == "freed":
                p.store(self.CHANGE - 1, "B.position", within(self.start, 1e-6), "freed")
                rates = [self.torque * b / first for _, b in times]
                p.store(tick, "B.linearVelocity", within_all(
                    [xm.scale(self.push, b / self.mass) for _, b in times], 5e-3), "freed")
            else:
                rates = [self.torque * (a / first + b / second) for a, b in times]
            p.store(tick, "B.angularVelocity", within_all(
                [xm.scale(about, w) for w in rates], 0.01 * max(map(abs, rates)) + 1e-4), self.rule)
            return p
        if self.rule == "centre-force":
            p.store(tick, "B.angularVelocity", within(ZERO, 1e-4), "centre-force")
            p.store(tick, "B.linearVelocity", within_all(
                [xm.scale(self.push, (a + b) / self.mass) for a, b in times], 5e-3), "centre-force")
            return p
        turns = [self.spin * (b if self.rule == "centre-moved" else a + b) for a, b in times]
        places, poses = [], []
        for angle in turns:
            q = xm.quat((*about, angle))
            places.append(xm.sub(xm.add(self.start, self.centre), xm.rotate(q, self.centre)))
            poses.append(q)
        p.store(tick, "B.position", within_all(places, 5e-3), self.rule)
        p.store(tick, "B.orientation", rot_want(poses, 5e-3), self.rule)
        return p


class Membership(Model):
    """Two bodies that drift; one of them, or a joint on it, comes or goes at tick CHANGE."""

    node = "RigidBodyCollection"
    further = True
    parts = {"A": "RigidBody", "B": "RigidBody"}
    stored = {"A.position": "SFVec3f", "B.position": "SFVec3f"}
    covers = ("bodies", "joints")
    requires = ("physics",)
    solo = True
    ticks = 40
    clocks = FAST
    CHANGE = 12
    rules = {
        "other": Rule("37.4.11", "The other body of the collection goes on as it was."),
        "body-out": Rule("37.4.11", "A body taken out of bodies is no longer moved."),
        "body-in": Rule("37.4.11", "A body put into bodies is moved from then on."),
        "joint-in": Rule("37.4.11", "A SliderJoint put into joints lets its body move only along its axis "
                         "from then on."),
        "joint-out": Rule("37.4.11", "A body whose SliderJoint is taken out of joints is moved by its "
                          "forces across the joint's axis again."),
    }

    def configure(self, rng):
        self.rule = rng.choice([r for r in self.rules if r != "other"])
        axes = rng.sample(AXES, 2)
        self.along, self.across = axes
        self.drift = tuple(rng.choice((-1.0, 0.5, 1.5)) for _ in range(3))
        self.speeds = rng.choice((-1.0, 0.5, 2.0)), rng.choice((-1.5, 1.0))
        self.push = rng.choice((-3.0, 2.0))
        self.places = (-6.0, 0.0, 1.0), (6.0, 2.0, 0.0)
        self.grounded = self.rule.startswith("joint") and rng.random() < 0.5    # body1 is a fixed body, or the world
        change = {"body-out": "bodies {name}_A", "body-in": "bodies {name}_A {name}_B",
                  "joint-in": "joints {name}_J", "joint-out": "joints"}[self.rule]
        self.sends.append(act(self.CHANGE, "send {name}." + change))

    def velocity(self):
        """Of body B: along the joint's axis and, where nothing holds it, across."""
        out = xm.scale(self.along, self.speeds[0])
        return out if self.rule == "joint-out" else xm.add(out, xm.scale(self.across, self.speeds[1]))

    def xml(self, name):
        first = body(f"{name}_A", f'{ROUND} position="{vec(self.places[0])}" linearVelocity="{vec(self.drift)}"')
        push = f'forces="{vec(xm.scale(self.across, self.push))}"' if self.rule == "joint-out" else ""
        second = body(f"{name}_B", f'{ROUND} position="{vec(self.places[1])}" '
                                   f'linearVelocity="{vec(self.velocity())}" {push}')
        slider, spare = "", ""
        if self.rule.startswith("joint"):
            slider = joint("SliderJoint", f"{name}_J",
                           f'axis="{vec(self.along)}" minSeparation="-90" maxSeparation="90"',
                           f"{name}_G" if self.grounded else None, f"{name}_B")
        if self.rule in ("body-in", "joint-in"):
            kept = second if self.rule == "body-in" else slider
            spare = f'<Script><field name="spare" type="SFNode" accessType="initializeOnly">{kept}</field></Script>'
        ground = body(f"{name}_G", 'fixed="true" position="1 -4 5"') if self.grounded else ""
        inside = ground + first + ("" if self.rule == "body-in" else second) + (slider if self.rule == "joint-out" else "")
        return f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" constantForceMix="0">{inside}</RigidBodyCollection>{spare}'

    def predict(self, sends):
        p = Prediction()
        if not sends:
            return p
        for tick in (self.CHANGE - 1, self.CHANGE + 8, self.clock.ticks - 1):
            times = split_times(self.clock, self.CHANGE, tick)
            p.store(tick, "A.position", within_all(
                [xm.add(self.places[0], xm.scale(self.drift, a + b)) for a, b in times], 5e-3), "other")
            wants = []
            for a, b in times:
                if self.rule == "joint-out":
                    # A constant force from rest; the integrator may be first order.
                    along, across = self.speeds[0] * (a + b), 0.5 * self.push * b * b
                elif self.rule == "joint-in":
                    along, across = self.speeds[0] * (a + b), self.speeds[1] * a
                else:
                    t = a if self.rule == "body-out" else b
                    along, across = self.speeds[0] * t, self.speeds[1] * t
                wants.append(xm.add(self.places[1], xm.add(xm.scale(self.along, along),
                                                           xm.scale(self.across, across))))
            slack = 0.5 * abs(self.push) * times[-1][1] / 60 if self.rule == "joint-out" else 0.0
            p.store(tick, "B.position", within_all(wants, 5e-3 + 1.5 * slack), self.rule)
        return p


class Suspension(Model):
    """A force along axis1 of a DoubleAxisHingeJoint on a body that hangs from a fixed one."""

    node = "DoubleAxisHingeJoint"
    root = "RigidBodyCollection"
    further = True
    parts = {"J": "DoubleAxisHingeJoint", "B": "RigidBody"}
    stored = {"B.position": "SFVec3f"}
    covers = ("J.suspensionForce", "J.axis1")
    requires = ("physics",)
    solo = True
    ticks = 40
    clocks = FAST
    rules = {
        "hard": Rule("37.4.8", "With suspensionForce 0 the joint holds its anchor hard."),
        "springy": Rule("37.4.8", "With suspensionForce above 0 the anchor gives way along axis1, less than a "
                        "free body would.", "reading"),
        "across": Rule("37.4.8", "The suspension does not give way across axis1.", "reading"),
    }

    def configure(self, rng):
        self.axis, other = rng.sample(range(3), 2)
        self.axes = AXES[self.axis], AXES[other]
        self.load = rng.choice((-4.0, 3.0))
        self.suspension = rng.choice((0.0, 5.0, 20.0))
        self.across = rng.random() < 0.3
        self.at = rng.choice((ZERO, (2.0, 0.0, -1.0)))

    def xml(self, name):
        load = xm.scale(self.axes[1] if self.across else self.axes[0], self.load)
        attributes = (f'anchorPoint="{vec(self.at)}" axis1="{vec(self.axes[0])}" axis2="{vec(self.axes[1])}" '
                      f'suspensionForce="{self.suspension}"')
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0" constantForceMix="0">'
                + body(f"{name}_G", f'fixed="true" position="{vec(self.at)}"')
                + body(f"{name}_B", f'{ROUND} position="{vec(self.at)}" forces="{vec(load)}"')
                + joint(self.node, f"{name}_J", attributes, f"{name}_G", f"{name}_B") + '</RigidBodyCollection>')

    def predict(self, sends):
        p = Prediction()
        tick = self.clock.ticks - 1
        slack = [2e-3] * 3
        middle, rule = self.at, "hard" if not self.suspension else "across"
        if self.suspension and not self.across:
            free = 0.5 * self.load * min(sum(t) for t in split_times(self.clock, 0, tick)) ** 2
            # Somewhere between a hundredth of a free body's way and nine tenths of it.
            middle = xm.add(self.at, xm.scale(self.axes[0], 0.455 * free))
            slack[self.axis] = 0.445 * abs(free)
            rule = "springy"
        p.store(tick, "B.position", exact(middle, atol=tuple(slack)), rule)
        return p


def ball(name, part, radius):
    return (f'<CollidableShape DEF="{name}_{part}" containerField="geometry"><Shape>'
            f'<Sphere radius="{radius}"/></Shape></CollidableShape>')


class Watched(Model):
    """A CollisionSensor over a collision space of two collidables on two bodies."""

    node = "CollisionSensor"
    root = "Group"
    requires = ("physics",)
    further = True
    solo = True
    ticks = 10
    clocks = FAST
    parts = {"C": "CollisionSensor"}
    stored = {"C.isActive": "SFBool"}

    def scene(self, name, still, moving, collider="", space="", apart=False):
        """`still` and `moving` are the attributes and content of a fixed and of a free body. The fixed one's
        collidable is in the collision space, or `apart` in the collection itself."""
        first = f'<CollidableShape USE="{name}_Still" containerField="collidables"/>'
        return (f'<Group DEF="{name}"><RigidBodyCollection gravity="0 0 0">'
                + body(f"{name}_G", still[0] + ' fixed="true"', still[1]) + body(f"{name}_B", *moving)
                + f'<CollisionCollection DEF="{name}_All" containerField="collider" {collider}>'
                f'{first if apart else ""}'
                f'<CollisionSpace DEF="{name}_S" containerField="collidables" {space}>{"" if apart else first}'
                f'<{moving_type(moving)} USE="{name}_Outer" containerField="collidables"/></CollisionSpace>'
                f'</CollisionCollection></RigidBodyCollection><CollisionSensor DEF="{name}_C">'
                f'<CollisionCollection USE="{name}_All" containerField="collider"/></CollisionSensor></Group>')


def moving_type(moving):
    return "CollidableOffset" if moving[1].startswith("<CollidableOffset") else "CollidableShape"


class ColliderPlacement(Watched):
    """A solid in two nested collidables on a turned body, and a small ball beside one face."""

    covers = ("C.isActive", "Outer.translation", "Outer.rotation", "Shape.translation", "Shape.rotation",
              "Outer.collidable", "Shape.shape")
    parts = {"C": "CollisionSensor", "Outer": "CollidableOffset", "Shape": "CollidableShape"}
    rules = {
        "offset": Rule("37.3.1", "translation and rotation place a collidable relative to the centre of its "
                       "body, and in a CollidableOffset relative to that one's place."),
        "clear": Rule("37.4.5", "Collidables that do not touch leave isActive FALSE."),
        "moved": Rule("37.3.1", "A new translation of a CollidableShape inside a CollidableOffset moves it."),
    }
    BALL = 0.125

    def configure(self, rng):
        def place():
            return (tuple(rng.choice((-1.0, -0.25, 0.0, 0.5, 1.5)) for _ in range(3)),
                    (*unit_axis(rng), rng.choice((-2.0, -0.5, 0.75, 1.5))))
        self.body, self.outer, self.inner = place(), place(), place()
        self.size = tuple(rng.sample((0.5, 1.0, 1.75, 2.5), 3))
        # The ball lies over a face of the Box, a little into it or clear of it.
        self.touch = rng.random() < 0.6
        self.gap = -0.0625 if self.touch else 0.0625
        face, self.sign = rng.randrange(3), rng.choice((-1, 1))
        spot = [rng.choice((-0.375, 0.0, 0.375)) * s for s in self.size]
        # A Box, the same solid as a mesh off its origin, or an upright Cylinder.
        self.kind = rng.choice(("Box", "Mesh", "Cylinder"))
        self.origin = tuple(rng.choice((-0.5, 0.25, 1.0)) for _ in range(3)) if self.kind == "Mesh" else ZERO
        if self.kind == "Cylinder":
            self.size = self.size[0], self.size[1], self.size[0]
            spot = [0.0, spot[1], 0.0]
        spot[face] = self.sign * (self.size[face] / 2 + self.BALL + self.gap)
        self.spot = xm.add(tuple(spot), self.origin)
        # The bounds of these solids meet the ball where the solids do.
        self.exact = rng.random() < 0.5
        self.shift = None
        if rng.random() < 0.4:      # moved far off its place in the file until a write brings it there
            self.shift = tuple(9.0 * a for a in rng.choice(AXES))
            self.sends.append(Send(4, "Shape.set_translation", "SFVec3f", self.inner[0]))

    def solid(self):
        a, b, c = self.size
        if self.kind == "Box":
            return f'<Box size="{vec(self.size)}"/>'
        if self.kind == "Cylinder":
            return f'<Cylinder radius="{a / 2}" height="{b}"/>'
        points = [xm.add(self.origin, (x * a / 2, y * b / 2, z * c / 2))
                  for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
        sides = "0 1 3 2 -1 4 6 7 5 -1 0 4 5 1 -1 2 3 7 6 -1 0 2 6 4 -1 1 5 7 3 -1"
        return f'<IndexedFaceSet coordIndex="{sides}"><Coordinate point="{encode("MFVec3f", points)}"/></IndexedFaceSet>'

    def world(self, point):
        for translation, rotation in (self.inner, self.outer, self.body):
            point = xm.add(xm.rotate(xm.quat(rotation), point), translation)
        return point

    def xml(self, name):
        at = xm.add(self.inner[0], self.shift or ZERO)
        attributes = ' translation="{}" rotation="{}"'
        shape = (f'<CollidableShape DEF="{name}_Shape" containerField="collidable"'
                 + attributes.format(vec(at), encode("SFRotation", self.inner[1]))
                 + f'><Shape>{self.solid()}</Shape></CollidableShape>')
        outer = (f'<CollidableOffset DEF="{name}_Outer" containerField="geometry"'
                 + attributes.format(vec(self.outer[0]), encode("SFRotation", self.outer[1]))
                 + f'>{shape}</CollidableOffset>')
        pose = f'position="{vec(self.body[0])}" orientation="{encode("SFRotation", self.body[1])}"'
        still = f'position="{vec(self.world(self.spot))}"', ball(name, "Still", self.BALL)
        return self.scene(name, still, (pose, outer), space=f'useGeometry="{str(self.exact).lower()}"', apart=True)

    def predict(self, sends):
        p = Prediction()
        moved = self.shift is None or bool(sends)
        # A contact may be reported in the frame that makes it or the next one.
        if self.shift is not None:
            p.store(3, "C.isActive", exact(False), "clear")
            if sends and self.touch:
                p.store(6, "C.isActive", exact(True), "moved")
        elif self.touch:
            p.store(2, "C.isActive", exact(True), "offset")
        if not (moved and self.touch):
            p.store(8, "C.isActive", exact(False), "clear")
        return p


class ColliderSwitches(Watched):
    """Two balls that overlap, or whose bounding boxes alone do, and a switch at one level."""

    covers = ("C.isActive", "C.enabled", "All.enabled", "S.enabled", "S.useGeometry", "Outer.enabled")
    parts = {"C": "CollisionSensor", "All": "CollisionCollection", "S": "CollisionSpace",
             "Outer": "CollidableShape"}
    rules = {
        "collidable": Rule("37.3.1", "Only an enabled collidable takes part in collision detection."),
        "space": Rule("37.3.2", "Only an enabled collision space takes part in collision detection."),
        "collection": Rule("37.4.4", "An enabled CollisionCollection detects collisions; a disabled one does not."),
        "sensor": Rule("37.4.5", "Only an enabled CollisionSensor reports collisions."),
        "geometry": Rule("37.4.6", "With useGeometry TRUE collidables collide where their geometry meets."),
        "bounds": Rule("37.4.6", "With useGeometry FALSE collidables collide where their bounds meet."),
    }
    CHANGE = 4
    LEVELS = {"collidable": "Outer", "space": "S", "collection": "All", "sensor": "C"}

    def configure(self, rng):
        self.rule = rng.choice(list(self.rules))
        self.radii = rng.choice((0.5, 1.0)), rng.choice((0.5, 0.75))
        self.centre = tuple(rng.choice((-2.0, 0.0, 1.0)) for _ in range(3))
        reach = sum(self.radii)
        if self.rule in ("geometry", "bounds"):
            # Off on a diagonal the balls are clear of each other and their boxes overlap.
            apart = 0.75 * reach
            self.away = tuple(rng.choice((-1, 1)) * apart for _ in range(3))
        else:
            self.away = xm.scale(rng.choice(AXES), rng.choice((-1, 1)) * (reach - 0.0625))
            self.sends.append(Send(self.CHANGE, f"{self.LEVELS[self.rule]}.set_enabled", "SFBool", True))

    def xml(self, name):
        def off(level):
            return f'enabled="{str(self.rule != level).lower()}"'
        outer = ball(name, "Outer", self.radii[1]).replace(" containerField", f' {off("collidable")} containerField', 1)
        still = f'position="{vec(self.centre)}"', ball(name, "Still", self.radii[0])
        # Too heavy for the push of a contact to part the balls within the run.
        moving = f'mass="1000" position="{vec(xm.add(self.centre, self.away))}"', outer
        text = self.scene(name, still, moving, off("collection"),
                          f'{off("space")} useGeometry="{str(self.rule != "bounds").lower()}"')
        return text.replace(f'<CollisionSensor DEF="{name}_C"', f'<CollisionSensor DEF="{name}_C" {off("sensor")}')

    def predict(self, sends):
        p = Prediction()
        if self.rule in ("geometry", "bounds"):
            for tick in (2, 3):
                p.store(tick, "C.isActive", exact(self.rule == "bounds"), self.rule)
            return p
        p.store(self.CHANGE - 1, "C.isActive", exact(False), self.rule)
        if sends:
            p.store(self.CHANGE + 2, "C.isActive", exact(True), self.rule)
        else:
            p.store(self.clock.ticks - 1, "C.isActive", exact(False), self.rule)
        return p


MODELS = [BodyEdits, Membership, Suspension, ColliderPlacement, ColliderSwitches]

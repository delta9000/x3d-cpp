"""Joint constraints (ISO/IEC 19775-1 clause 37), read from the clause.

BallJoint, SingleAxisHingeJoint, SliderJoint, DoubleAxisHingeJoint,
UniversalJoint and MotorJoint between a fixed body 1 and a free body 2 with no
gravity: hinge and slider stops, motors and forceOutput. DoubleAxisHingeStops
turns the first axis toward symmetric stops: resting at bounce 0, full
reflection at bounce 1 (§37.4.8), and positive constantForceMix (§37.4.11),
where the motion at and after a soft stop is open.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from ._physics_detail import (
    FIXED_STEP,
    PHYSICS_CLOCKS,
    ZERO,
    grid,
    gvec,
    plans,
    quat_exp,
    rot_want,
    unit_axis,
    within,
    within_all,
)
from .framework import (
    ANY,
    MAY,
    MUST,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    Want,
    encode,
)
from .physics_motion import RigidBodyMotion

# Two bodies and one joint in a collection with no gravity. Body 1 is fixed,
# so body 2's motion is the one free motion the joint allows, which with no
# force is uniform: a turn about the hinge or anchor at a constant rate, or a
# slide along the axis at a constant speed until a stop holds it.

PERPENDICULAR = [((1.0, 0.0, 0.0), (0.0, 0.6, 0.8)), ((0.0, 1.0, 0.0), (0.8, 0.0, 0.6)),
                 ((0.0, 0.0, 1.0), (0.6, 0.8, 0.0)), ((0.6, 0.8, 0.0), (0.0, 0.0, 1.0)),
                 ((0.6, 0.8, 0.0), (-0.8, 0.6, 0.0)), ((0.0, 0.6, 0.8), (1.0, 0.0, 0.0)),
                 ((0.8, 0.0, 0.6), (0.0, 1.0, 0.0)), ((0.0, 0.8, -0.6), (0.0, 0.6, 0.8))]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def local(q, v):
    """v expressed in the frame of a body with orientation q."""
    return xm.rotate(xm.quat_conj(q), v)


def elapsed_times(dt: float, ticks: int):
    """Per tick, the model's elapsed time under each clock plan, and whether
    every plan evaluated the model at that tick."""
    out = []
    ps = plans(dt)
    totals = [0.0] * len(ps)
    for k in range(ticks):
        steps = [p.steps(k, True) for p in ps]
        totals = [t + sum(s) for t, s in zip(totals, steps)]
        out.append((list(totals), all(steps)))
    return out


class JointModel(Model):
    """The shared part of the joint models; a subclass names the joint."""

    root = "RigidBodyCollection"
    requires = ("physics",)
    ticks = 48
    clocks = PHYSICS_CLOCKS
    joint_outputs: dict[str, str] = {}
    motions: tuple[str, ...] = ("rest",)
    motion_rule = "holds"       # the rule that decides body 2's motion
    common_rules = {
        "gate": Rule("37.3.3", "An output not selected by forceOutput is not sent: \"NONE\" or an "
                     "empty list selects none, \"ALL\" selects every output, other values select "
                     "the outputs they name exactly, and values beside \"NONE\" are ignored."),
        "on-change": Rule("37.3.3", "A selected output is sent after each evaluation that changes "
                          "it, at the start of the next frame or in the frame of the evaluation "
                          "itself; whether an unchanged value is sent again is not stated"
                          " (finding CONF-RBP-JOINT-ON-CHANGE).",
                          "reading"),
        "switch": Rule("37.3.3", "Which outputs come in the frame forceOutput changes and the "
                       "next one.", "open"),
        "both-none-all": Rule("37.3.3", "A list holding both \"ALL\" and \"NONE\".", "open"),
        "first-frame": Rule("37.2.2.1", "Outputs in the first frame, before the model has run.",
                            "open"),
        "stop-hit": Rule("37.2.4.2", "The frames around a stop's impact.", "open"),
        "soft-stop": Rule("37.4.11", "With the collection's constantForceMix above 0 joints and "
                          "their stops are a fraction springy, so how a body leaves a stop it "
                          "hit is not stated.", "open"),
        "local": Rule("37.4.1", "The body anchor point and axis outputs are the joint's anchor and "
                      "axes, as carried by each body, in that body's frame: either its frame now "
                      "or its frame at the start (37.2.5.1).", "reading"),
        "fixed-body": Rule("37.4.10", "Body 1 is fixed: it does not move."),
        "holds": Rule("37.2.4.1", "The joint keeps body 2 on the motion it allows; with no force "
                      "that motion is uniform, so body 2 turns about the joint at a constant rate "
                      "or slides along it at a constant speed."),
        "sign": Rule("37.4.12", "Angles and separations count from the initial pose (37.2.5.1); "
                     "which turning sense is positive is not stated, so either sign is accepted "
                     "for an angle and its rate together.", "reading"),
        "clock": RigidBodyMotion.rules["clock"],
    }

    optional_rules = ("on-change", "local", "sign")

    @classmethod
    def all_rules(cls, own: dict[str, Rule], uses: tuple[str, ...] = ("on-change",),
                  holds: bool = True) -> dict[str, Rule]:
        """The shared rules, of the optional ones only those the model `uses`, and its own.
        `holds` is False for a model whose own rule decides body 2's motion."""
        common = {r: rule for r, rule in cls.common_rules.items()
                  if (r not in cls.optional_rules or r in uses) and (holds or r != "holds")}
        return {**common, **own}

    def configure(self, rng: random.Random) -> None:
        self.motion = rng.choice(self.motions)
        u, r_dir = rng.choice(PERPENDICULAR)
        if rng.random() < 0.5:
            u = xm.scale(u, -1.0)
        self.axis_u = tuple(xm.f32(c) for c in u)
        self.r_dir = r_dir
        self.anchor = gvec(rng, -2, 2)
        self.radius = rng.choice([0.0, 0.5, 1.0, 1.5]) if self.motion != "slide" else 0.0
        self.p1 = xm.add(self.anchor, gvec(rng, -1, 1, 0.25))
        self.q1 = (*unit_axis(rng), grid(rng, -3, 3, 1 / 16))
        self.p2 = tuple(xm.f32(c) for c in xm.add(self.anchor, xm.scale(r_dir, self.radius)))
        self.q2 = (*unit_axis(rng), grid(rng, -3, 3, 1 / 16))
        self.m2 = rng.choice([0.5, 1.0, 2.0])
        self.hard = rng.random() < 0.4      # constantForceMix 0, else the default 0.0001
        self.rate = grid(rng, 0.125, 0.875, 1 / 16) * (1 if rng.random() < 0.5 else -1) \
            if self.motion != "rest" else 0.0
        names = list(self.joint_outputs)
        choice = rng.choice(["default", "none", "empty", "all", "some", "some", "none-some",
                             "all-some", "bogus", "both"])
        self.force_output = {
            "default": None, "none": ["NONE"], "empty": [], "all": ["ALL"],
            "some": rng.sample(names, rng.randint(1, len(names))),
            "none-some": ["NONE", *rng.sample(names, 1)],
            "all-some": [*rng.sample(names, 1), "ALL"],
            "bogus": [rng.choice(["angle_changed", "all", "None", "position"]),
                      *rng.sample(names, rng.randint(0, 1))],
            "both": ["NONE", "ALL"],
        }[choice]
        self.configure_joint(rng)
        if rng.random() < 0.3:
            k = rng.randint(4, self.clock.ticks - 4)
            self.sends.append(Send(k, "J.set_forceOutput", "MFString",
                                   rng.choice([["ALL"], ["NONE"], [], rng.sample(names, 1)])))

    def configure_joint(self, rng: random.Random) -> None:
        pass

    def selected(self, values) -> set[str] | None:
        """The outputs a forceOutput list selects; None when the clause is silent."""
        values = ["NONE"] if values is None else values
        if "ALL" in values and "NONE" in values:
            return None
        if "ALL" in values:
            return set(self.joint_outputs)
        if "NONE" in values or not values:
            return set()
        return {v for v in values if v in self.joint_outputs}

    def joint_attrs(self) -> list[str]:
        return []

    def xml(self, name: str) -> str:
        def body(sub, p, q, extra):
            return (f'<RigidBody DEF="{name}_{sub}" containerField="bodies" '
                    f'position="{encode("SFVec3f", p)}" orientation="{encode("SFRotation", q)}" '
                    f'inertia="0.5 0 0 0 0.5 0 0 0 0.5" {extra}/>')
        v2, w2 = self.initial_motion()
        b1 = body("B1", self.p1, self.q1, 'fixed="true"')
        b2 = body("B2", self.p2, self.q2,
                  f'mass="{encode("SFFloat", self.m2)}" '
                  f'linearVelocity="{encode("SFVec3f", v2)}" '
                  f'angularVelocity="{encode("SFVec3f", w2)}"')
        attrs = [f'DEF="{name}_J"', 'containerField="joints"'] + self.joint_attrs()
        if self.force_output is not None:
            attrs.append("forceOutput='" + " ".join(f'"{v}"' for v in self.force_output) + "'")
        joint = (f'<{self.node} {" ".join(attrs)}>'
                 f'<RigidBody USE="{name}_B1" containerField="body1"/>'
                 f'<RigidBody USE="{name}_B2" containerField="body2"/></{self.node}>')
        cfm = ' constantForceMix="0"' if self.hard else ""
        return (f'<RigidBodyCollection DEF="{name}" gravity="0 0 0"{cfm}>{b1}{b2}{joint}'
                f'</RigidBodyCollection>')

    def initial_motion(self):
        """Body 2's linear and angular velocity."""
        if self.motion == "turn":
            w = xm.scale(self.axis_u, self.rate)
            return tuple(xm.f32(c) for c in cross(w, xm.sub(self.p2, self.anchor))), \
                tuple(xm.f32(c) for c in w)
        return ZERO, ZERO

    # ---- what a subclass predicts

    def values_at(self, tau: float) -> dict[str, list]:
        """Each output's allowed values after the model has run for tau seconds."""
        return {}

    def body2_at(self, tau: float):
        """Body 2's position and orientation (as a quaternion) at tau."""
        q2 = xm.quat(self.q2)
        if self.motion == "turn":
            turn_q = quat_exp(xm.scale(self.axis_u, self.rate), tau)
            r = xm.rotate(turn_q, xm.sub(self.p2, self.anchor))
            return xm.add(self.anchor, r), xm.normalize(xm.quat_mul(turn_q, q2))
        return self.p2, q2

    def poses_at(self, tau: float) -> list[tuple]:
        """The poses the clause allows body 2 at tau: one, unless it leaves a sense open."""
        return [self.body2_at(tau)]

    def tolerance(self, tau: float) -> float:
        return 2e-3 + 0.01 * abs(self.rate) * tau * (1 + self.radius)

    def hit_window(self, tau: float) -> bool:
        return False

    def soft_after_stop(self, tau: float) -> bool:
        """Whether body 2 has hit a stop by tau under a soft (constantForceMix) joint."""
        return False

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        dt = 1.0 / clock.fps
        times = elapsed_times(dt, clock.ticks)
        current = self.force_output
        switched: set[int] = set()
        for s in sends:
            if s.field == "J.set_forceOutput":
                switched |= {s.tick, s.tick + 1}
        by_tick = {s.tick: s for s in sends if s.field == "J.set_forceOutput"}
        for k in range(clock.ticks):
            if k in by_tick:
                current = by_tick[k].value
            taus, all_ran = times[k]
            prev = times[k - 1] if k else ([0.0] * len(taus), False)
            # Body state, now: the plans' elapsed times bound it.
            eps = self.tolerance(max(taus))
            p.store(k, "B1.position", within(self.p1, 2e-3), "fixed-body")
            poses = [pose for t in taus for pose in self.poses_at(t)]
            rule = self.motion_rule
            soft = any(self.soft_after_stop(t) for t in taus + prev[0])
            if not soft and not any(self.hit_window(t) for t in taus + prev[0]):
                p.store(k, "B2.position", within_all([q for q, _ in poses], eps), rule)
                p.store(k, "B2.orientation", rot_want([q for _, q in poses], eps), rule)
            # Outputs.
            chosen = self.selected(current)
            for short in self.joint_outputs:
                fname = "J." + short
                if k in switched:
                    p.emit(k, fname, ANY, "switch", OPEN)
                    continue
                if chosen is None:
                    p.emit(k, fname, ANY, "both-none-all", OPEN)
                    continue
                if short not in chosen:
                    p.emit(k, fname, ANY, "gate", NEVER)
                    continue
                if k == 0:
                    p.emit(k, fname, ANY, "first-frame", OPEN)
                    continue
                window = taus + prev[0]
                if soft and short != "body1AnchorPoint":
                    p.emit(k, fname, ANY, "soft-stop", OPEN)
                    continue
                if any(self.hit_window(t) for t in window):
                    p.emit(k, fname, ANY, "stop-hit", OPEN)
                    continue
                allowed: list = []
                rule, also = None, ()
                for t in window:
                    vals, rule, also = self.output_values(short, t)
                    allowed += vals
                changing = all(short in self.changing(t) for t in window)
                presence = MUST if changing and all_ran and prev[1] else MAY
                if allowed:
                    p.note("on-change")
                for extra in also:
                    p.note(extra)
                if not allowed:
                    p.emit(k, fname, ANY, rule or "every-frame", presence)
                else:
                    ftype = self.joint_outputs[short]
                    want = within_all(allowed, eps) if ftype == "SFVec3f" else \
                        scalar_want(allowed, eps)
                    p.emit(k, fname, want, rule, presence)
        return p

    def changing(self, tau: float) -> set[str]:
        """The outputs whose value changes with every evaluation around tau."""
        return set()

    def output_values(self, fname: str, tau: float) -> tuple[list, str | None, tuple]:
        """The values an output may take at tau, the rule that decides them, and
        the other rules they rest on."""
        return [], None, ()


def scalar_want(values, eps: float) -> Want:
    vals = sorted({round(v, 9) for v in values})
    big = max([abs(v) for v in vals] + [eps, 1.0])
    return Want(tuple(vals), eps / big, big)


def anchor_outputs(model: JointModel, fname: str):
    if fname == "body1AnchorPoint":
        return [local(xm.quat(model.q1), xm.sub(model.anchor, model.p1))], "local", ()
    if fname == "body2AnchorPoint":
        return [local(xm.quat(model.q2), xm.sub(model.anchor, model.p2))], "local", ()
    return [], None, ()


class BallJoint(JointModel):
    node = "BallJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "BallJoint"}
    joint_outputs = {"body1AnchorPoint": "SFVec3f", "body2AnchorPoint": "SFVec3f"}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.anchorPoint", "J.forceOutput", "J.body1AnchorPoint", "J.body2AnchorPoint",
              "J.body1", "J.body2")
    motions = ("rest", "turn", "turn")
    rules = JointModel.all_rules({}, uses=("on-change", "local"))

    def joint_attrs(self):
        return [f'anchorPoint="{encode("SFVec3f", self.anchor)}"']

    def output_values(self, fname, tau):
        return anchor_outputs(self, fname)


class SingleAxisHingeJoint(JointModel):
    node = "SingleAxisHingeJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "SingleAxisHingeJoint"}
    joint_outputs = {"angle": "SFFloat", "angleRate": "SFFloat",
                     "body1AnchorPoint": "SFVec3f", "body2AnchorPoint": "SFVec3f"}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.anchorPoint", "J.axis", "J.forceOutput", "J.angle", "J.angleRate",
              "J.body1AnchorPoint", "J.body2AnchorPoint")
    motions = ("rest", "turn", "turn")
    rules = JointModel.all_rules({
        "angle": Rule("37.4.12", "angle is the turn of body 2 about the axis since the initial "
                      "pose and angleRate its rate of change."),
    }, uses=("on-change", "local", "sign"))

    def joint_attrs(self):
        return [f'anchorPoint="{encode("SFVec3f", self.anchor)}"',
                f'axis="{encode("SFVec3f", self.axis_u)}"']

    def changing(self, tau):
        return {"angle"} if self.rate else set()

    def output_values(self, fname, tau):
        if fname == "angle":
            a = self.rate * tau
            return [a, -a], "angle", ("sign",)
        if fname == "angleRate":
            return [self.rate, -self.rate], "angle", ("sign",)
        return anchor_outputs(self, fname)



class SliderJoint(JointModel):
    node = "SliderJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "SliderJoint"}
    joint_outputs = {"separation": "SFFloat", "separationRate": "SFFloat"}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.axis", "J.forceOutput", "J.maxSeparation", "J.minSeparation", "J.sliderForce",
              "J.separation", "J.separationRate")
    motions = ("rest", "slide", "slide", "push", "push")
    rules = JointModel.all_rules({
        "separation": Rule("37.4.13", "separation is how far body 2 has moved apart from body 1 "
                           "along the axis since the initial pose (37.2.5.1), positive apart, "
                           "and separationRate its rate of change.", "reading"),
        "slider-force": Rule("37.4.13", "A positive sliderForce pushes the bodies apart along the "
                             "axis and a negative one together; on a fixed body 1 it accelerates "
                             "body 2 alone, by sliderForce over its mass."),
        "stops": Rule("37.4.13", "With minSeparation <= maxSeparation the separation stays "
                      "between them; with stopBounce 0 a body reaching a stop stays there, and "
                      "with minSeparation > maxSeparation there are no stops."),
    }, uses=("on-change",))

    def configure_joint(self, rng):
        self.gap = rng.choice([0.5, 1.0])
        self.p2 = tuple(xm.f32(c) for c in xm.add(self.p1, xm.scale(self.axis_u, self.gap)))
        self.q2 = self.q1 if rng.random() < 0.5 else self.q2
        self.speed = grid(rng, 0.125, 1.0, 1 / 16) * (1 if rng.random() < 0.7 else -1) \
            if self.motion == "slide" else 0.0
        self.force = grid(rng, 0.25, 2.0, 0.25) * (1 if rng.random() < 0.7 else -1) \
            if self.motion == "push" else 0.0
        self.min_sep, self.max_sep = rng.choice([(0.0, 1.0), (0.0, 1.0), (0.0, 0.25), (0.0, 0.5),
                                                 (0.0, 2.0), (0.5, 0.25)])
        self.default_stops = (self.min_sep, self.max_sep) == (0.0, 1.0) and rng.random() < 0.5
        self.rate = 0.0

    def joint_attrs(self):
        a = [f'axis="{encode("SFVec3f", self.axis_u)}"']
        if self.force:
            a.append(f'sliderForce="{encode("SFFloat", self.force)}"')
        if not self.default_stops:
            a.append(f'minSeparation="{encode("SFFloat", self.min_sep)}"')
            a.append(f'maxSeparation="{encode("SFFloat", self.max_sep)}"')
        return a

    def initial_motion(self):
        return tuple(xm.f32(c) for c in xm.scale(self.axis_u, self.speed)), ZERO

    def stops(self) -> bool:
        return self.min_sep <= self.max_sep

    def free_sep(self, tau):
        """Separation and rate with no stops."""
        if self.motion == "slide":
            return self.speed * tau, self.speed
        if self.motion == "push":
            a = self.force / self.m2
            return 0.5 * a * tau * tau, a * tau
        return 0.0, 0.0

    def hit_time(self) -> float | None:
        if not self.stops():
            return None
        if self.motion == "slide":
            return 0.0 if self.speed < 0 else self.max_sep / self.speed
        if self.motion == "push":
            return 0.0 if self.force < 0 else math.sqrt(2 * self.max_sep * self.m2 / self.force)
        return None

    def sep_at(self, tau):
        hit = self.hit_time()
        if hit is not None and tau >= hit:
            return (self.min_sep if (self.speed < 0 or self.force < 0) else self.max_sep), 0.0
        return self.free_sep(tau)

    def hit_window(self, tau):
        hit = self.hit_time()
        if hit is None:
            return False
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        return hit - 2 * step <= tau <= hit + 3 * step

    def soft_after_stop(self, tau):
        hit = self.hit_time()
        return not self.hard and hit is not None and tau >= hit - 2 * max(1.0 / self.clock.fps,
                                                                          FIXED_STEP)

    def body2_at(self, tau):
        return xm.add(self.p2, xm.scale(self.axis_u, self.sep_at(tau)[0])), xm.quat(self.q2)

    def tolerance(self, tau):
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        a = abs(self.force) / self.m2
        return 2e-3 + 0.01 * abs(self.speed) * tau + a * step * tau

    def changing(self, tau):
        hit = self.hit_time()
        if hit is not None and tau >= hit:
            return set()
        out = set()
        if self.speed:
            out.add("separation")
        if self.force:
            out |= {"separation", "separationRate"}
        return out

    def output_values(self, fname, tau):
        sep, rate = self.sep_at(tau)
        why = ("slider-force",) if self.force else ()
        if self.hit_time() is not None and tau >= self.hit_time():
            return [sep if fname == "separation" else rate], "stops", ("separation",) + why
        return [sep if fname == "separation" else rate], "separation", why


class TwoAxisModel(JointModel):
    """DoubleAxisHingeJoint and UniversalJoint: axis1 on body 1, axis2 on body 2,
    body 2's centre at the anchor so its two turns do not couple."""

    motions = ("rest", "turn1", "turn2", "both")

    def configure_joint(self, rng):
        a1, a2 = rng.choice(PERPENDICULAR)
        self.axis1 = tuple(xm.f32(c) for c in a1)
        self.axis2 = tuple(xm.f32(c) for c in a2)
        self.p2 = self.anchor
        self.radius = 0.0

        def rate():
            return grid(rng, 0.125, 0.75, 1 / 16) * (1 if rng.random() < 0.5 else -1)
        self.rate1 = rate() if self.motion in ("turn1", "both") else 0.0
        self.rate2 = rate() if self.motion in ("turn2", "both") else 0.0
        self.rate = max(abs(self.rate1), abs(self.rate2))

    def joint_attrs(self):
        return [f'anchorPoint="{encode("SFVec3f", self.anchor)}"',
                f'axis1="{encode("SFVec3f", self.axis1)}"',
                f'axis2="{encode("SFVec3f", self.axis2)}"']

    def initial_motion(self):
        w = xm.add(xm.scale(self.axis1, self.rate1), xm.scale(self.axis2, self.rate2))
        return ZERO, tuple(xm.f32(c) for c in w)

    def body2_at(self, tau):
        q = xm.quat_mul(quat_exp(xm.scale(self.axis2, self.rate2), tau), xm.quat(self.q2))
        q = xm.quat_mul(quat_exp(xm.scale(self.axis1, self.rate1), tau), q)
        return self.p2, xm.normalize(q)

    def axis_outputs(self, fname, tau):
        if fname == "body1Axis":
            return [local(xm.quat(self.q1), self.axis1)], "local", ()
        if fname == "body2Axis":
            # Axis 2 rides body 2: in its frame now it stays put; in its frame
            # at the start it follows the turn about axis 1.
            moved = xm.rotate(quat_exp(xm.scale(self.axis1, self.rate1), tau), self.axis2)
            return [local(xm.quat(self.q2), self.axis2), local(xm.quat(self.q2), moved)], \
                "local", ()
        return anchor_outputs(self, fname)


class DoubleAxisHingeJoint(TwoAxisModel):
    node = "DoubleAxisHingeJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "DoubleAxisHingeJoint"}
    joint_outputs = {"body1AnchorPoint": "SFVec3f", "body1Axis": "SFVec3f",
                     "body2AnchorPoint": "SFVec3f", "body2Axis": "SFVec3f",
                     "hinge1Angle": "SFFloat", "hinge1AngleRate": "SFFloat",
                     "hinge2Angle": "SFFloat", "hinge2AngleRate": "SFFloat"}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.anchorPoint", "J.axis1", "J.axis2", "J.forceOutput", *outputs)
    rules = JointModel.all_rules({
        "hinge-angles": Rule("37.4.8", "hingeNAngle is the turn of body 2 about axisN since the "
                             "initial pose and hingeNAngleRate its rate of change."),
    }, uses=("on-change", "local", "sign"))

    def changing(self, tau):
        return ({"hinge1Angle"} if self.rate1 else set()) | \
            ({"hinge2Angle"} if self.rate2 else set())

    def output_values(self, fname, tau):
        for n, rate in ((1, self.rate1), (2, self.rate2)):
            if fname == f"hinge{n}Angle":
                return [rate * tau, -rate * tau], "hinge-angles", ("sign",)
            if fname == f"hinge{n}AngleRate":
                return [rate, -rate], "hinge-angles", ("sign",)
        return self.axis_outputs(fname, tau)


class UniversalJoint(TwoAxisModel):
    node = "UniversalJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "UniversalJoint"}
    joint_outputs = {"body1AnchorPoint": "SFVec3f", "body1Axis": "SFVec3f",
                     "body2AnchorPoint": "SFVec3f", "body2Axis": "SFVec3f"}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.anchorPoint", "J.axis1", "J.axis2", "J.forceOutput", *outputs)
    rules = JointModel.all_rules({}, uses=("on-change", "local"))

    def output_values(self, fname, tau):
        return self.axis_outputs(fname, tau)


class MotorJoint(JointModel):
    node = "MotorJoint"
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "MotorJoint"}
    joint_outputs = {f"motor{n}{s}": "SFFloat" for n in (1, 2, 3) for s in ("Angle", "AngleRate")}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.forceOutput", *outputs)
    motions = ("rest",)
    rules = JointModel.all_rules({
        "motor-values": Rule("37.4.9", "The motor angle and rate outputs of a joint with no "
                             "torque and bodies at rest.", "open"),
    }, uses=())

    def output_values(self, fname, tau):
        return [], "motor-values", ()


class DoubleAxisHingeStops(DoubleAxisHingeJoint):
    """Pure turn about axis 1 toward symmetric stops."""

    solo = True
    ticks = 48
    clocks = [(64, 0.0)]
    outputs = {}
    stored = {"J.hinge1Angle": "SFFloat", "J.hinge1AngleRate": "SFFloat"}
    covers = ("J.minAngle1", "J.maxAngle1", "J.stop1Bounce", "J.stop1ConstantForceMix",
              "J.hinge1Angle", "J.hinge1AngleRate")
    rules = {
        "steady-turn": Rule("37.4.8", "Before reaching either stop the hinge turns freely."),
        "soft-free-turn": Rule("37.4.11", "Positive constantForceMix does not resist "
                               "the torque-free motion inside the hinge's range."),
        "hard-stop": Rule("37.4.8", "A hard stop prevents travel beyond its angle limit."),
        "stop-no-bounce": Rule("37.4.8", "With zero bounce the hinge rests at a hard stop."),
        "stop-full-bounce": Rule("37.4.8", "A unit bounce reflects the incoming rotation "
                                "at a hard stop.", "reading"),
    }

    def configure(self, rng):
        self.anchor = self.p1 = self.p2 = ZERO
        self.q1 = self.q2 = (0.0, 0.0, 1.0, 0.0)
        self.axis1 = (1.0, 0.0, 0.0)
        self.axis2 = (0.0, 1.0, 0.0)
        self.rate1 = rng.choice((-1.0, 1.0))
        self.rate2 = 0.0
        self.m2 = 1.0
        self.hard = rng.choice((True, True, False))
        self.force_output = ["ALL"]
        self.limit = rng.choice((0.25, 0.375))
        self.bounce = rng.choice((0.0, 1.0))

    def joint_attrs(self):
        return super().joint_attrs() + [
            f'minAngle1="{-self.limit}"',
            f'maxAngle1="{self.limit}"',
            f'stop1Bounce="{self.bounce}"',
            'stop1ConstantForceMix="0"',
        ]

    def predict(self, sends):
        prediction = Prediction()
        before = self.clock.fps // 8
        after = round((self.limit + 0.125) * self.clock.fps)
        tolerance = 2 / self.clock.fps
        prediction.store(before, "J.hinge1Angle", scalar_want((-0.125, 0.125), tolerance),
                         "steady-turn" if self.hard else "soft-free-turn")
        if not self.hard:
            return prediction
        prediction.store(after, "J.hinge1Angle",
                         scalar_want((0.0,), self.limit + tolerance), "hard-stop")
        rule = "stop-full-bounce" if self.bounce else "stop-no-bounce"
        prediction.store(after, "J.hinge1AngleRate",
                         scalar_want((-self.bounce, self.bounce), 0.0625), rule)
        if self.bounce:
            return_angle = self.limit - 0.125
            prediction.store(after + 2, "J.hinge1Angle",
                             scalar_want((-return_angle, return_angle), 2 * tolerance), rule)
        return prediction

MODELS = [BallJoint, SingleAxisHingeJoint, SliderJoint, DoubleAxisHingeJoint,
          UniversalJoint, MotorJoint, DoubleAxisHingeStops]

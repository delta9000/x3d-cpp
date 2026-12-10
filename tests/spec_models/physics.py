"""Rigid body physics (ISO/IEC 19775-1 clause 37), read from the clause.

The clause names no integrator and says the results are not exact (37.2.1,
37.3.3), so these models do not predict trajectories to the last digit. They
predict what the laws of motion the clause invokes decide (a body under
constant force, a free spin, a joint that holds) and compare within a
tolerance that grows with the integration error a first-order integrator makes
on the same frame steps. A value outside the band between the exact motion and
both first-order Euler integrators, widened by half, is a difference.

37.2.2.1 evaluates the model once per frame, after the event cascade, with its
time kept in step with the frame time. When the first frame advances the model
is not stated, so both "no step at the first frame" and "a full frame step at
the first frame" are accepted; likewise a collection enabled again after a gap
may advance by one frame or by the whole gap.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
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
    exact,
)

# ----------------------------------------------------------------- helpers

PHYSICS_CLOCKS = [(16, 0.0), (32, 0.0), (64, 0.0), (32, 1.0e9), (64, 86400.0)]
SUBSTEPS = 16


def grid(rng: random.Random, lo: float, hi: float, step: float = 0.125) -> float:
    """A value in [lo, hi] on a binary grid, so it is exact in float32."""
    return xm.f32(round(rng.uniform(lo, hi) / step) * step)


def gvec(rng: random.Random, lo: float, hi: float, step: float = 0.125):
    return tuple(grid(rng, lo, hi, step) for _ in range(3))


def unit_axis(rng: random.Random):
    """A unit axis exactly representable: a coordinate axis or a 3-4-5 diagonal."""
    choices = [(1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (0.6, 0.8, 0.0),
               (0.0, 0.6, 0.8), (0.8, 0.0, 0.6)]
    a = rng.choice(choices)
    return tuple(xm.f32(-c if rng.random() < 0.3 else c) for c in a)


ZERO = (0.0, 0.0, 0.0)


def vsum(vs):
    out = ZERO
    for v in vs:
        out = xm.add(out, v)
    return out


def within(value, eps: float, *, sf: str = "vec") -> Want:
    """A vector within `eps` of `value` in every component."""
    big = max([abs(c) for c in value] + [eps, 1.0])
    return Want((tuple(value),), eps / big, big)


def within_all(values, eps: float) -> Want:
    vals = []
    for v in values:
        if not any(max(abs(a - b) for a, b in zip(v, w)) <= eps * 1e-3 for w in vals):
            vals.append(tuple(v))
    big = max([abs(c) for v in vals for c in v] + [eps, 1.0])
    return Want(tuple(vals), eps / big, big)


def rot_want(quats, eps: float) -> Want:
    """Orientations within about `eps` radians (compared as rotation matrices)."""
    vals = []
    for q in quats:
        r = to_rotation(q)
        if not any(xm.rotation_between(q, xm.quat(w)) <= 1e-6 for w in vals):
            vals.append(r)
    return Want(tuple(vals), max(eps, 1e-5) / 20, 1.0)


def to_rotation(q):
    w, x, y, z = xm.normalize(q)
    if w < 0:
        w, x, y, z = -w, -x, -y, -z
    s = math.sqrt(max(0.0, 1 - w * w))
    angle = 2 * math.acos(max(-1.0, min(1.0, w)))
    if s < 1e-12:
        return (0.0, 0.0, 1.0, 0.0)
    return (x / s, y / s, z / s, angle)


def quat_exp(w, h):
    """The rotation of angular velocity w over time h, as a quaternion."""
    n = xm.norm(w)
    if n * h == 0:
        return (1.0, 0.0, 0.0, 0.0)
    return xm.quat((*xm.scale(w, 1 / n), n * h))


def turn(q, w, h):
    return xm.normalize(xm.quat_mul(quat_exp(w, h), q))


# ---------------------------------------------------------------- integrators
# The state of one body: position, linear velocity, orientation (w x y z) and
# angular velocity. `a` is the constant acceleration, `c` the damping rate
# (deceleration per unit velocity); `alpha` and `ca` the angular ones.


def exact_step(state, h, a, c, alpha, ca):
    p, v, q, w = state
    if c == 0:
        p2 = xm.add(xm.add(p, xm.scale(v, h)), xm.scale(a, 0.5 * h * h))
        v2 = xm.add(v, xm.scale(a, h))
    else:
        vinf = xm.scale(a, 1 / c)
        e = math.exp(-c * h)
        d = xm.sub(v, vinf)
        p2 = xm.add(xm.add(p, xm.scale(vinf, h)), xm.scale(d, (1 - e) / c))
        v2 = xm.add(vinf, xm.scale(d, e))

    def omega(t):
        if ca == 0:
            return xm.add(w, xm.scale(alpha, t))
        winf = xm.scale(alpha, 1 / ca)
        return xm.add(winf, xm.scale(xm.sub(w, winf), math.exp(-ca * t)))

    q2 = q
    for j in range(SUBSTEPS):
        q2 = turn(q2, omega((j + 0.5) * h / SUBSTEPS), h / SUBSTEPS)
    return (p2, v2, q2, omega(h))


def symplectic_step(state, h, a, c, alpha, ca):
    p, v, q, w = state
    v2 = xm.add(v, xm.scale(xm.sub(a, xm.scale(v, c)), h))
    w2 = xm.add(w, xm.scale(xm.sub(alpha, xm.scale(w, ca)), h))
    return (xm.add(p, xm.scale(v2, h)), v2, turn(q, w2, h), w2)


def explicit_step(state, h, a, c, alpha, ca):
    p, v, q, w = state
    v2 = xm.add(v, xm.scale(xm.sub(a, xm.scale(v, c)), h))
    w2 = xm.add(w, xm.scale(xm.sub(alpha, xm.scale(w, ca)), h))
    return (xm.add(p, xm.scale(v, h)), v2, turn(q, w, h), w2)


STEPPERS = (exact_step, symplectic_step, explicit_step)


def vdiff(a, b) -> float:
    return max(abs(x - y) for x, y in zip(a, b))


# ------------------------------------------------------------------ clocks
# 37.2.2.1 keeps the model's time in step with the frame time. A plan says how
# long the steps of one frame are for an instance whose collection runs.

FIXED_STEP = 1.0 / 60.0     # the runner's step for the fixed-step reading


class FramePlan:
    """Each frame advances the model by the frame interval."""

    def __init__(self, dt: float, first: bool, gap: bool):
        self.dt, self.first, self.gap = dt, first, gap
        self.last: int | None = None

    def steps(self, k: int, runs: bool) -> list[float]:
        if not runs:
            return []
        if self.last is None:
            h = self.dt if self.first else 0.0
        elif self.gap:
            h = (k - self.last) * self.dt
        else:
            h = self.dt
        self.last = k
        return [h] if h > 0 else []


class FixedPlan:
    """The model advances in whole fixed steps as frame time accrues, carrying
    the remainder; the first frame only records the time. While the instance
    does not run, the carried time is kept or dropped."""

    def __init__(self, dt: float, step: float, reset: bool):
        self.dt, self.step, self.reset = dt, step, reset
        self.acc = 0.0

    def steps(self, k: int, runs: bool) -> list[float]:
        if k == 0:
            return []
        if not runs and self.reset:
            self.acc = 0.0
            return []
        self.acc += self.dt
        n = 0
        while self.acc >= self.step:
            self.acc -= self.step
            n += 1
        return [self.step] * n if runs else []


def plans(dt: float):
    return [FramePlan(dt, first, gap) for first in (False, True) for gap in (False, True)] + \
        [FixedPlan(dt, FIXED_STEP, reset) for reset in (False, True)]


# ------------------------------------------------------------- RigidBody


class RigidBodyMotion(Model):
    """One RigidBody alone in its RigidBodyCollection, with no collider."""

    node = "RigidBody"
    root = "RigidBodyCollection"
    parts = {"B": "RigidBody"}
    outputs: dict[str, str] = {}
    stored = {"B.position": "SFVec3f", "B.linearVelocity": "SFVec3f",
              "B.orientation": "SFRotation", "B.angularVelocity": "SFVec3f"}
    covers = ("B.position", "B.orientation", "B.linearVelocity", "B.angularVelocity",
              "B.forces", "B.torques", "B.mass", "B.inertia", "B.massDensityModel", "B.fixed",
              "B.enabled",
              "B.useGlobalGravity", "B.autoDamp", "B.linearDampingFactor",
              "B.angularDampingFactor", "gravity", "enabled")
    requires = ("physics",)
    ticks = 48
    clocks = PHYSICS_CLOCKS
    rules = {
        "initial": Rule("37.4.10", "position, orientation and the velocities hold their authored "
                        "values until the first evaluation."),
        "inertia": Rule("37.2.3", "A body acted on by no force keeps its linear velocity and moves "
                        "in a straight line."),
        "gravity": Rule("37.4.11", "A body whose useGlobalGravity is TRUE accelerates by the "
                        "collection's gravity; one whose useGlobalGravity is FALSE does not."),
        "forces": Rule("37.4.10", "The forces are applied every frame until changed; together "
                       "they accelerate the body by their sum divided by its mass."),
        "spin": Rule("37.2.3", "A body with an isotropic inertia and no torque keeps its angular "
                     "velocity, and its orientation turns about it."),
        "torques": Rule("37.4.10", "The torques are applied every frame until changed; with an "
                        "isotropic inertia I they change the angular velocity by their sum over I."),
        "derived-inertia": Rule("37.4.10", "An inertia left at its default, the identity matrix, "
                                "is not taken as given: the body turns with the inertia of its "
                                "massDensityModel as a uniform solid of the body's mass (2/5 m r^2 "
                                "for a Sphere, m s^2 / 6 for a cube Box of side s). The clause "
                                "gives both fields and does not say which wins.", "reading"),
        "velocity": Rule("37.4.10", "A linearVelocity set with no forces defined is where the "
                         "motion starts, and gravity then changes it as it changes any velocity "
                         "(read over 'a constant velocity value ... every presentation frame').",
                         "reading"),
        "set-velocity": Rule("37.4.10", "A velocity sent to the body replaces its velocity for "
                             "this frame's evaluation."),
        "teleport": Rule("37.4.10", "A position or orientation sent to the body moves it, and the "
                         "evaluation of that frame starts there (37.2.2.1)."),
        "fixed": Rule("37.4.10", "A fixed body does not move: position and orientation keep "
                      "their values."),
        "body-disabled": Rule("37.4.10", "A body with enabled FALSE is not submitted to the "
                              "physics model: its fields keep their values."),
        "collection-disabled": Rule("37.4.11", "While the collection's enabled is FALSE its "
                                    "model is not run: its bodies keep their values."),
        "damp": Rule("37.4.10", "With autoDamp TRUE a force of -linearDampingFactor times the "
                     "velocity and a torque of -angularDampingFactor times the angular velocity "
                     "act on the body (the clause's EXAMPLE).", "reading"),
        "no-damp": Rule("37.4.10", "With autoDamp FALSE no damping is applied, whatever the "
                        "damping factors are."),
        "clock": Rule("37.2.2.1", "The model's time follows the frame time: each frame advances "
                      "it by the frame interval, or it advances in whole fixed steps (the runner's "
                      "1/60 s) that trail the frame time by less than one step. Whether the first "
                      "frame advances it, and whether a collection enabled again catches up the "
                      "time it missed, is not stated; all of these are accepted.", "open"),
        "unfixed": Rule("37.4.10", "The velocity a fixed body reports, and the motion of a body "
                        "made fixed or free at run time beyond staying put.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.mass = rng.choice([0.5, 1.0, 1.0, 2.0, 4.0])
        self.inertia = rng.choice([0.25, 0.5, 1.0, 1.0, 2.0])
        # The identity inertia comes with a massDensityModel to derive it from.
        self.density = None
        if self.inertia == 1.0:
            self.density = rng.choice([("Sphere", rng.choice([0.25, 0.5, 1.0, 2.0])),
                                       ("Box", rng.choice([0.5, 1.0, 2.0]))])
        self.position = gvec(rng, -4, 4)
        self.orientation = (*unit_axis(rng), grid(rng, -3, 3, 1 / 16)) \
            if rng.random() < 0.6 else (0.0, 0.0, 1.0, 0.0)
        self.velocity = gvec(rng, -2, 2) if rng.random() < 0.6 else ZERO
        self.spin = gvec(rng, -2, 2) if rng.random() < 0.5 else ZERO
        self.forces = [gvec(rng, -2, 2, 0.25) for _ in range(rng.choice([0, 0, 1, 2, 3]))]
        self.torques = [gvec(rng, -1, 1, 0.25) for _ in range(rng.choice([0, 0, 1, 2]))]
        self.gravity = rng.choice([None, None, ZERO, gvec(rng, -4, 4, 0.5),
                                   (0.0, xm.f32(-9.8), 0.0)])
        self.use_gravity = rng.random() < 0.75
        self.fixed = rng.random() < 0.1
        self.body_enabled = rng.random() < 0.9
        self.enabled = rng.random() < 0.92
        self.auto_damp = rng.random() < 0.3
        self.damping = (grid(rng, 0, 1, 1 / 16), grid(rng, 0, 1, 1 / 16))
        self.explicit_damping = rng.random() < 0.5
        if not (self.auto_damp or self.explicit_damping):
            # The factors are not written, so a later set_autoDamp TRUE damps
            # with their defaults.
            self.damping = (xm.f32(0.001), xm.f32(0.001))

        for k in range(1, self.clock.ticks - 2):
            if rng.random() > 0.06:
                continue
            what = rng.choice(["position", "orientation", "velocity", "spin", "forces",
                               "torques", "body-enabled", "enabled", "enabled", "fixed",
                               "gravity", "useGlobalGravity", "mass", "autoDamp"])
            if what == "position":
                self.sends.append(Send(k, "B.set_position", "SFVec3f", gvec(rng, -4, 4)))
            elif what == "orientation":
                self.sends.append(Send(k, "B.set_orientation", "SFRotation",
                                       (*unit_axis(rng), grid(rng, -3, 3, 1 / 16))))
            elif what == "velocity":
                self.sends.append(Send(k, "B.set_linearVelocity", "SFVec3f", gvec(rng, -2, 2)))
            elif what == "spin":
                self.sends.append(Send(k, "B.set_angularVelocity", "SFVec3f", gvec(rng, -2, 2)))
            elif what == "forces":
                self.sends.append(Send(k, "B.set_forces", "MFVec3f",
                                       [gvec(rng, -2, 2, 0.25) for _ in range(rng.choice([0, 1, 2]))]))
            elif what == "torques":
                self.sends.append(Send(k, "B.set_torques", "MFVec3f",
                                       [gvec(rng, -1, 1, 0.25) for _ in range(rng.choice([0, 1]))]))
            elif what == "body-enabled":
                self.sends.append(Send(k, "B.set_enabled", "SFBool", rng.random() < 0.5))
            elif what == "enabled":
                self.sends.append(Send(k, "set_enabled", "SFBool", rng.random() < 0.5))
            elif what == "fixed":
                self.sends.append(Send(k, "B.set_fixed", "SFBool", True))
            elif what == "gravity":
                self.sends.append(Send(k, "set_gravity", "SFVec3f", gvec(rng, -4, 4, 0.5)))
            elif what == "useGlobalGravity":
                self.sends.append(Send(k, "B.set_useGlobalGravity", "SFBool", rng.random() < 0.5))
            elif what == "mass":
                self.sends.append(Send(k, "B.set_mass", "SFFloat", rng.choice([0.5, 1.0, 2.0])))
            else:
                self.sends.append(Send(k, "B.set_autoDamp", "SFBool", rng.random() < 0.5))

    def xml(self, name: str) -> str:
        c = []
        if self.gravity is not None:
            c.append(f'gravity="{encode("SFVec3f", self.gravity)}"')
        if not self.enabled:
            c.append('enabled="false"')
        b = [f'DEF="{name}_B"', 'containerField="bodies"',
             f'mass="{encode("SFFloat", self.mass)}"',
             f'inertia="{self.inertia_text()}"',
             f'position="{encode("SFVec3f", self.position)}"',
             f'orientation="{encode("SFRotation", self.orientation)}"',
             f'linearVelocity="{encode("SFVec3f", self.velocity)}"',
             f'angularVelocity="{encode("SFVec3f", self.spin)}"']
        if self.forces:
            b.append(f'forces="{encode("MFVec3f", self.forces)}"')
        if self.torques:
            b.append(f'torques="{encode("MFVec3f", self.torques)}"')
        if not self.use_gravity:
            b.append('useGlobalGravity="false"')
        if self.fixed:
            b.append('fixed="true"')
        if not self.body_enabled:
            b.append('enabled="false"')
        if self.auto_damp:
            b.append('autoDamp="true"')
        if self.auto_damp or self.explicit_damping:
            b.append(f'linearDampingFactor="{encode("SFFloat", self.damping[0])}"')
            b.append(f'angularDampingFactor="{encode("SFFloat", self.damping[1])}"')
        solid = ""
        if self.density:
            kind, size = self.density
            solid = (f'<Sphere containerField="massDensityModel" radius="{xm.fmt32(size)}"/>'
                     if kind == "Sphere" else
                     f'<Box containerField="massDensityModel" size="{xm.fmt32(size)} '
                     f'{xm.fmt32(size)} {xm.fmt32(size)}"/>')
        return (f'<RigidBodyCollection DEF="{name}" {" ".join(c)}>'
                f'<RigidBody {" ".join(b)}>{solid}</RigidBody></RigidBodyCollection>')

    def moment(self, mass: float) -> float:
        """The body's moment of inertia about any axis through its centre."""
        if not self.density:
            return self.inertia
        kind, size = self.density
        return 0.4 * mass * size * size if kind == "Sphere" else mass * size * size / 6.0

    def inertia_text(self) -> str:
        i = xm.fmt32(self.inertia)
        return f"{i} 0 0 0 {i} 0 0 0 {i}"

    # ---- 37.2.2.1, 37.4.10, 37.4.11

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        dt = 1.0 / clock.fps
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)

        p.initial["B.position"] = (within(self.position, 1e-6), "initial")
        p.initial["B.linearVelocity"] = (within(self.velocity, 1e-6), "initial")
        p.initial["B.orientation"] = (rot_want([xm.quat(self.orientation)], 1e-5), "initial")
        p.initial["B.angularVelocity"] = (within(self.spin, 1e-6), "initial")

        histories = [self.history(by_tick, plan) for plan in plans(dt)]
        for k in range(clock.ticks):
            states = [h[k] for h in histories]
            info = states[0][1]
            self.store_tick(p, k, [s[0] for s in states], info, dt)
        return p

    def history(self, by_tick, plan):
        """Per tick: (one state per stepper, facts about the tick)."""
        s = dict(mass=self.mass, forces=list(self.forces), torques=list(self.torques),
                 gravity=self.gravity if self.gravity is not None else (0.0, xm.f32(-9.8), 0.0),
                 use_gravity=self.use_gravity, fixed=self.fixed, body=self.body_enabled,
                 enabled=self.enabled, damp=self.auto_damp)
        state = (self.position, self.velocity, xm.quat(self.orientation), self.spin)
        states = [state] * len(STEPPERS)
        out = []
        why: set[str] = set()
        made_fixed = self.fixed
        vset = xm.norm(self.velocity) > 0
        for k in range(self.clock.ticks):
            teleported = False
            for send in by_tick.get(k, []):
                name = send.field.split(".")[-1][4:]
                v = send.value
                if send.field.startswith("B."):
                    if name == "position":
                        states = [(v, st[1], st[2], st[3]) for st in states]
                        teleported = True
                    elif name == "orientation":
                        states = [(st[0], st[1], xm.quat(v), st[3]) for st in states]
                        teleported = True
                    elif name == "linearVelocity":
                        states = [(st[0], v, st[2], st[3]) for st in states]
                        why.add("set-velocity")
                        vset = vset or xm.norm(v) > 0
                    elif name == "angularVelocity":
                        states = [(st[0], st[1], st[2], v) for st in states]
                        why.add("set-velocity")
                    elif name == "forces":
                        s["forces"] = list(v)
                    elif name == "torques":
                        s["torques"] = list(v)
                    elif name == "enabled":
                        s["body"] = v
                    elif name == "fixed":
                        s["fixed"] = v
                        made_fixed = True
                    elif name == "useGlobalGravity":
                        s["use_gravity"] = v
                    elif name == "mass":
                        s["mass"] = v
                    elif name == "autoDamp":
                        s["damp"] = v
                else:
                    if name == "enabled":
                        s["enabled"] = v
                    elif name == "gravity":
                        s["gravity"] = v
            moves = s["enabled"] and s["body"] and not s["fixed"]
            hs = plan.steps(k, s["enabled"] and s["body"])
            g = s["gravity"] if s["use_gravity"] else ZERO
            force = vsum(s["forces"])
            a = xm.add(g, xm.scale(force, 1 / s["mass"]))
            tq = vsum(s["torques"])
            moment = self.moment(s["mass"])
            alpha = xm.scale(tq, 1 / moment)
            c = self.damping[0] / s["mass"] if s["damp"] else 0.0
            ca = self.damping[1] / moment if s["damp"] else 0.0
            if moves and hs:
                for h in hs:
                    states = [step(st, h, a, c, alpha, ca) for step, st in zip(STEPPERS, states)]
                if xm.norm(force) > 0:
                    why.add("forces")
                if xm.norm(g) > 0:
                    why.add("gravity")
                    if not s["forces"] and vset:
                        why.add("velocity")
                if xm.norm(tq) > 0:
                    why.add("torques")
                if s["damp"]:
                    why.add("damp")
            info = dict(moves=moves, fixed=s["fixed"], made_fixed=made_fixed, body=s["body"],
                        enabled=s["enabled"], why=frozenset(why), teleported=teleported,
                        damp=s["damp"])
            out.append((list(states), info))
        return out

    def store_tick(self, p: Prediction, k: int, histories, info, dt) -> None:
        """histories: per history, the states of the three steppers."""
        why = info["why"]
        if info["fixed"]:
            lin = ang = "fixed"
        elif not info["body"]:
            lin = ang = "body-disabled"
        elif not info["enabled"]:
            lin = ang = "collection-disabled"
        else:
            lin = next((r for r in ("damp", "velocity", "forces", "gravity", "set-velocity")
                        if r in why), None) or ("teleport" if info["teleported"] else "inertia")
            if lin == "inertia" and self.explicit_damping and self.damping[0] > 0 \
                    and not info["damp"]:
                lin = "no-damp"
            ang = next((r for r in ("damp", "torques") if r in why), None) or \
                ("teleport" if info["teleported"] else "spin")
            if self.density and ang in ("damp", "torques"):
                ang = "derived-inertia"   # the inertia decides the turn
        pos = [st[0] for h in histories for st in h]
        centers = [h[0] for h in histories]
        eps_p = max(vdiff(st[0], h[0][0]) for h in histories for st in h)
        eps_v = max(vdiff(st[1], h[0][1]) for h in histories for st in h)
        eps_q = max(xm.rotation_between(st[2], h[0][2]) for h in histories for st in h)
        eps_w = max(vdiff(st[3], h[0][3]) for h in histories for st in h)
        base = 1e-3
        p.store(k, "B.position", within_all([c[0] for c in centers],
                                            1.5 * eps_p + base * (1 + 0.01 * xm.norm(pos[0]))),
                lin)
        p.store(k, "B.orientation", rot_want([c[2] for c in centers], 1.5 * eps_q + base), ang)
        if info["made_fixed"]:
            return        # the velocities of a fixed body are not stated ("unfixed")
        p.store(k, "B.linearVelocity", within_all([c[1] for c in centers], 1.5 * eps_v + base),
                lin)
        p.store(k, "B.angularVelocity", within_all([c[3] for c in centers], 1.5 * eps_w + base),
                ang)



# ------------------------------------------------------------------ joints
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
    common_rules = {
        "gate": Rule("37.3.3", "An output not selected by forceOutput is not sent: \"NONE\" or an "
                     "empty list selects none, \"ALL\" selects every output, other values select "
                     "the outputs they name exactly, and values beside \"NONE\" are ignored."),
        "on-change": Rule("37.3.3", "A selected output is sent after each evaluation that changes "
                          "it, at the start of the next frame or in the frame of the evaluation "
                          "itself; whether an unchanged value is sent again is not stated.",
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
    def all_rules(cls, own: dict[str, Rule], uses: tuple[str, ...] = ("on-change",)
                  ) -> dict[str, Rule]:
        """The shared rules, of the optional ones only those the model `uses`, and its own."""
        common = {r: rule for r, rule in cls.common_rules.items()
                  if r not in cls.optional_rules or r in uses}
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
        by_tick = {s.tick: s for s in sends}
        for k in range(clock.ticks):
            if k in by_tick:
                current = by_tick[k].value
            taus, all_ran = times[k]
            prev = times[k - 1] if k else ([0.0] * len(taus), False)
            # Body state, now: the plans' elapsed times bound it.
            eps = self.tolerance(max(taus))
            p.store(k, "B1.position", within(self.p1, 2e-3), "fixed-body")
            positions = [self.body2_at(t)[0] for t in taus]
            rule = "holds"
            soft = any(self.soft_after_stop(t) for t in taus + prev[0])
            if not soft and not any(self.hit_window(t) for t in taus + prev[0]):
                p.store(k, "B2.position", within_all(positions, eps), rule)
                p.store(k, "B2.orientation",
                        rot_want([self.body2_at(t)[1] for t in taus], eps), rule)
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


MODELS = [RigidBodyMotion, BallJoint, SingleAxisHingeJoint, SliderJoint, DoubleAxisHingeJoint,
          UniversalJoint, MotorJoint, DoubleAxisHingeStops, CollisionActivity, AutoDisableMotion]

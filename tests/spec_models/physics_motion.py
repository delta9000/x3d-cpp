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
from ._physics_detail import (
    PHYSICS_CLOCKS,
    ZERO,
    grid,
    gvec,
    plans,
    rot_want,
    turn,
    unit_axis,
    vsum,
    within,
    within_all,
)
from .framework import (
    Model,
    Prediction,
    Rule,
    Send,
    encode,
)

SUBSTEPS = 16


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
                                "gives both fields and does not say which wins"
                                " (finding CONF-RBP-IDENTITY-INERTIA).", "reading"),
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
                      "time it missed, is not stated; all of these are accepted"
                      " (finding CONF-RBP-STEP-CLOCK).", "open"),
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

MODELS = [RigidBodyMotion]

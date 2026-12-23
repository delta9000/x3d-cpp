"""Joint motors and hinge stops (ISO/IEC 19775-1 clause 37), read from the clause.

The scene of physics_joints.py: a fixed body 1, a free body 2 with equal
moments of inertia, no gravity. A MotorJoint torque speeds body 2 up about one
axis (37.4.9), a DoubleAxisHingeJoint motor brings each hinge to its desired
rate with at most its torque (37.4.8), and a SingleAxisHingeJoint turns into a
stop (37.4.12). No clause says which turning sense is positive, so each model
accepts either.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from ._physics_detail import FIXED_STEP, ZERO, grid, quat_exp, unit_axis
from .framework import Rule, Send, encode
from .physics_joints import PERPENDICULAR, JointModel, SingleAxisHingeJoint, TwoAxisModel, \
    anchor_outputs

INERTIA = 0.5       # every principal moment of body 2, as JointModel.xml writes it


class MotorJointTorque(JointModel):
    """A torque about one axis of a MotorJoint, among axes that do not act."""

    node = "MotorJoint"
    further = True
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "MotorJoint"}
    joint_outputs = {f"motor{n}{s}": "SFFloat" for n in (1, 2, 3) for s in ("Angle", "AngleRate")}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.body1", "J.body2", "J.enabledAxes", "J.autoCalc",
              *(f"J.{f}" for n in (1, 2, 3) for f in
                (f"motor{n}Axis", f"axis{n}Torque", f"axis{n}Angle",
                 f"motor{n}Angle", f"motor{n}AngleRate")))
    motions = ("torque", "torque", "torque", "idle")
    motion_rule = "torque"
    rules = JointModel.all_rules({
        "torque": Rule("37.4.9", "An axis's torque turns body 2 about that axis with angular "
                       "acceleration torque / inertia, body 1 being fixed, and moves its centre "
                       "nowhere; a torque set to 0 leaves the rate as it is."),
        "axes": Rule("37.4.9", "enabledAxes n enables the first n axes; a torque on another axis, "
                     "or on one whose vector is 0 0 0, does nothing."),
        "rate": Rule("37.4.9", "motorNAngleRate is the rate at which the motor turns about "
                     "axis N."),
        "auto-angle": Rule("37.4.9", "With autoCalc TRUE motorNAngle is the turn about axis N "
                           "since the initial pose."),
        "user-angle": Rule("37.4.9", "With autoCalc FALSE the angle is provided from outside: "
                           "motorNAngle is axisNAngle and turns nothing"
                           " (finding MOTOR-AUTOCALC-ANGLE-INFO).", "reading"),
        "other-axes": Rule("37.4.9", "The angle and rate about an axis the torque does not turn "
                           "body 2 about.", "open"),
    }, uses=("on-change", "sign"), holds=False)

    def configure_joint(self, rng: random.Random) -> None:
        self.p2 = self.anchor
        self.radius = 0.0
        self.axes = [unit_axis(rng) for _ in range(3)]
        self.auto = rng.random() < 0.4
        self.enabled = 3 if self.auto else rng.choice([1, 1, 2, 3])
        self.driven = rng.randrange(self.enabled)
        self.torques = [0.0, 0.0, 0.0]
        self.off_tick = None
        self.accel = 0.0
        if self.motion == "torque":
            torque = grid(rng, 1 / 16, 5 / 16, 1 / 16) * (1 if rng.random() < 0.5 else -1)
            self.torques[self.driven] = torque
            self.accel = torque / INERTIA
            if rng.random() < 0.4:
                self.off_tick = rng.randint(6, self.clock.ticks - 6)
                self.sends.append(Send(self.off_tick, f"J.set_axis{self.driven + 1}Torque",
                                       "SFFloat", 0.0))
        elif not self.auto and rng.random() < 0.3:
            self.enabled = 0
        # Torques that must do nothing.
        for n in range(3):
            if n >= self.enabled and rng.random() < 0.7:
                self.torques[n] = grid(rng, 0.5, 2.0, 0.25)
            elif n != self.driven and rng.random() < 0.3:
                self.axes[n] = ZERO
                self.torques[n] = grid(rng, 0.5, 2.0, 0.25)
        self.angles = [grid(rng, -1.5, 1.5) if not self.auto and rng.random() < 0.5 else 0.0
                       for _ in range(3)]

    def joint_attrs(self) -> list[str]:
        out = [f'enabledAxes="{self.enabled}"', f'autoCalc="{str(self.auto).lower()}"']
        for n in range(3):
            out.append(f'motor{n + 1}Axis="{encode("SFVec3f", self.axes[n])}"')
            if self.torques[n]:
                out.append(f'axis{n + 1}Torque="{encode("SFFloat", self.torques[n])}"')
            if self.angles[n]:
                out.append(f'axis{n + 1}Angle="{encode("SFFloat", self.angles[n])}"')
        return out

    def turned(self, tau: float) -> tuple[float, float]:
        """The angle and rate about the driven axis after the model ran tau seconds."""
        on = tau if self.off_tick is None else min(tau, self.off_tick / self.clock.fps)
        rate = self.accel * on
        return 0.5 * self.accel * on * on + rate * (tau - on), rate

    def poses_at(self, tau):
        angle, _ = self.turned(tau)
        q2 = xm.quat(self.q2)
        return [(self.p2, xm.normalize(xm.quat_mul(
            quat_exp(xm.scale(self.axes[self.driven], s), angle), q2))) for s in (1.0, -1.0)]

    def tolerance(self, tau):
        # The torque may start or stop up to two steps apart from the frame it is set in.
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        return 2e-3 + 2 * abs(self.accel) * step * (tau + step)

    def changing(self, tau):
        if not self.accel:
            return set()
        n = self.driven + 1
        off = None if self.off_tick is None else self.off_tick / self.clock.fps
        out = {f"motor{n}Angle"} if self.auto else set()
        if off is None or tau < off - 2 * max(1.0 / self.clock.fps, FIXED_STEP):
            out.add(f"motor{n}AngleRate")
        return out

    def output_values(self, fname, tau):
        n = int(fname[5])
        angle, rate = self.turned(tau)
        if fname.endswith("Angle") and not self.auto and n <= self.enabled:
            return [self.angles[n - 1]], "user-angle", ()
        if n != self.driven + 1 or n > self.enabled:
            return [], "other-axes", ()
        if fname.endswith("Rate"):
            return [rate, -rate], "rate", ("sign", "axes")
        return [angle, -angle], "auto-angle", ("sign", "axes")

    def predict(self, sends):
        p = super().predict(sends)
        if self.motion == "idle":           # nothing may turn body 2
            for fields in p.stored.values():
                for name in ("B2.position", "B2.orientation"):
                    if name in fields:
                        fields[name] = (fields[name][0], "axes")
        return p


def approach(rate: float, target: float, slope: float, tau: float) -> tuple[float, float]:
    """The angle turned and the rate after tau, the rate moving to target at `slope`."""
    if slope <= 0.0 or rate == target:
        return rate * tau, rate
    a = slope if target > rate else -slope
    done = (target - rate) / a
    if tau <= done:
        return rate * tau + 0.5 * a * tau * tau, rate + a * tau
    return rate * done + 0.5 * a * done * done + target * (tau - done), target


class DoubleAxisHingeMotors(TwoAxisModel):
    """The motors of a DoubleAxisHingeJoint, starting at rest or against a turn."""

    node = "DoubleAxisHingeJoint"
    further = True
    parts = {"B1": "RigidBody", "B2": "RigidBody", "J": "DoubleAxisHingeJoint"}
    joint_outputs = {f"hinge{n}{s}": "SFFloat" for n in (1, 2) for s in ("Angle", "AngleRate")}
    outputs = {f"J.{f}": t for f, t in joint_outputs.items()}
    stored = {"B1.position": "SFVec3f", "B2.position": "SFVec3f", "B2.orientation": "SFRotation"}
    covers = ("J.body1", "J.body2", "J.desiredAngularVelocity1", "J.maxTorque1",
              "J.desiredAngularVelocity2", "J.maxTorque2", *outputs)
    motions = ("rest", "rest", "turn1", "turn2", "both")
    motion_rule = "motor"
    rules = JointModel.all_rules({
        "motor": Rule("37.4.8", "Each axis's motor applies up to maxTorqueN to bring hingeN to "
                      "desiredAngularVelocityN, so the rate changes by at most maxTorqueN / "
                      "inertia a second and then stays; a maxTorqueN of 0 leaves the hinge "
                      "free."),
        "hinge-angles": Rule("37.4.8", "hingeNAngle is the turn of body 2 about axisN since the "
                             "initial pose and hingeNAngleRate its rate of change."),
    }, uses=("on-change", "sign"), holds=False)

    def configure_joint(self, rng: random.Random) -> None:
        super().configure_joint(rng)
        self.hard = True            # a soft joint may let its motor slip (37.4.11)
        seconds = self.clock.ticks / self.clock.fps
        top = min(0.875, 2.25 / seconds)        # keeps axis 1 off its default stops at +-pi
        self.rates = [max(-top, min(top, r)) for r in (self.rate1, self.rate2)]
        self.rate1, self.rate2 = self.rates
        self.wanted = [grid(rng, -top, top, 1 / 16) for _ in range(2)]
        self.torques = [rng.choice([0.0, 0.125, 0.25, 0.5, 4.0]) for _ in range(2)]

    def joint_attrs(self):
        out = super().joint_attrs()
        for n in (1, 2):
            out.append(f'desiredAngularVelocity{n}="{encode("SFFloat", self.wanted[n - 1])}"')
            out.append(f'maxTorque{n}="{encode("SFFloat", self.torques[n - 1])}"')
        return out

    def hinge(self, n: int, sense: float, tau: float) -> tuple[float, float]:
        return approach(self.rates[n - 1], sense * self.wanted[n - 1],
                        self.torques[n - 1] / INERTIA, tau)

    def poses_at(self, tau):
        out = []
        for sense in (1.0, -1.0):
            q = xm.quat(self.q2)
            q = xm.quat_mul(quat_exp(self.axis2, self.hinge(2, sense, tau)[0]), q)
            q = xm.quat_mul(quat_exp(self.axis1, self.hinge(1, sense, tau)[0]), q)
            out.append((self.p2, xm.normalize(q)))
        return out

    def tolerance(self, tau):
        # The rate may lead or lag its ramp by a step, never by more than the whole change.
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        lag = max(min(2 * t / INERTIA * step, abs(r) + abs(w))
                  for t, r, w in zip(self.torques, self.rates, self.wanted))
        return 5e-3 + 0.01 * tau + lag * (min(tau, 1.0) + step)

    def changing(self, tau):
        return {f"hinge{n}Angle" for n in (1, 2)
                if all(abs(self.hinge(n, s, tau)[1]) > 0.05 for s in (1.0, -1.0))}

    def output_values(self, fname, tau):
        n = int(fname[5])
        pairs = [(s * a, s * r) for s in (1.0, -1.0) for a, r in (self.hinge(n, s, tau),)]
        return [r if fname.endswith("Rate") else a for a, r in pairs], "hinge-angles", \
            ("sign", "motor")


class SingleAxisHingeStops(SingleAxisHingeJoint):
    """A hinge that turns freely into a stop."""

    further = True
    covers = ("J.body1", "J.body2", "J.minAngle", "J.maxAngle", "J.stopBounce", "J.angle",
              "J.angleRate")
    motions = ("turn",)
    motion_rule = "stops"
    rules = JointModel.all_rules({
        "angle": SingleAxisHingeJoint.rules["angle"],
        "stops": Rule("37.4.12", "The hinge turns freely between minAngle and maxAngle and no "
                      "further."),
        "bounce": Rule("37.4.12", "At a stop the hinge turns back at stopBounce times the rate it "
                       "came with: it rests there at 0, keeps its speed at 1, and in between "
                       "loses the rest.", "reading"),
    }, uses=("on-change", "local", "sign"), holds=False)

    def configure_joint(self, rng: random.Random) -> None:
        self.hard = True                    # how a soft stop is left is not stated (37.4.11)
        self.low, self.high = (-rng.choice([0.25, 0.5, 0.75, 1.25]),
                               rng.choice([0.25, 0.5, 0.75, 1.25]))
        self.stop_bounce = rng.choice([0.0, 0.0, 0.5, 1.0])
        self.rate = grid(rng, 0.375, 0.875, 1 / 16) * (1 if rng.random() < 0.5 else -1)

    def joint_attrs(self):
        return [*super().joint_attrs(), f'minAngle="{self.low}"', f'maxAngle="{self.high}"',
                f'stopBounce="{self.stop_bounce}"']

    def limits(self) -> tuple[tuple[float, float], tuple[float, float]]:
        """The stops (ahead, behind) as turns along the initial way: maxAngle ahead if that
        way counts as positive, minAngle if it counts as negative."""
        return (self.high, self.low), (-self.low, -self.high)

    def swing(self, stops: tuple[float, float], tau: float) -> tuple[float, float, float | None]:
        """Turn and rate along the initial way, and when a stop was last hit."""
        speed, at, start, hit = abs(self.rate), 0.0, 0.0, None
        way = 1.0
        while speed > 0.0:
            wall = stops[0] if way > 0 else stops[1]
            reach = start + abs(wall - at) / speed
            if tau < reach:
                return at + way * speed * (tau - start), way * speed, hit
            at, start, hit = wall, reach, reach
            speed *= self.stop_bounce
            way = -way
        return at, 0.0, hit

    def hit_window(self, tau):
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        hits = [self.swing(stops, tau + ahead)[2] for stops in self.limits()
                for ahead in (0.0, 2 * step)]
        return any(hit is not None and hit - 2 * step <= tau <= hit + 3 * step for hit in hits)

    def bounced(self, tau) -> bool:
        return any(self.swing(stops, tau)[2] is not None for stops in self.limits())

    def poses_at(self, tau):
        way = xm.scale(self.axis_u, 1.0 if self.rate > 0 else -1.0)
        out = []
        for stops in self.limits():
            q = xm.quat((*way, self.swing(stops, tau)[0]))
            r = xm.rotate(q, xm.sub(self.p2, self.anchor))
            out.append((xm.add(self.anchor, r), xm.normalize(xm.quat_mul(q, xm.quat(self.q2)))))
        return out

    def tolerance(self, tau):
        step = max(1.0 / self.clock.fps, FIXED_STEP)
        late = 2 * step * abs(self.rate) if self.bounced(tau) else 0.0
        return super().tolerance(tau) + late * (1 + self.radius)

    def changing(self, tau):
        moving = all(abs(self.swing(stops, tau)[1]) > 0.05 for stops in self.limits())
        return {"angle"} if moving else set()

    def output_values(self, fname, tau):
        if fname not in ("angle", "angleRate"):
            return anchor_outputs(self, fname)
        pick = 1 if fname == "angleRate" else 0
        values = [sense * self.swing(stops, tau)[pick]
                  for stops, sense in zip(self.limits(), (1.0, -1.0))]
        return values, "bounce" if self.bounced(tau) else "angle", ("sign", "stops")


MODELS = [MotorJointTorque, DoubleAxisHingeMotors, SingleAxisHingeStops]

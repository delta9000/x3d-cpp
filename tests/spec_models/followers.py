"""Followers (ISO/IEC 19775-1 clause 39), read from the clause.

Chasers: each set_destination at time T_n adds the transition
A_n(t) = (d_n - d_(n-1)) R((t - T_n)/D), R(x) = (1 - cos(pi x))/2 on [0, 1]
(Equation 1 of 39.3.1); the output is the destination before the stored
events plus every transition. Not modelled: a destination equal to the one
set, and duration 0.

Dampers: each internal filter i takes the output of filter i-1 (the first
takes the destination) and, at each tick, moves its own output by Equation
(5) of 39.3.2: o = in + (o_prev - in) * exp(-dT / tau). Before each step the
end test of 39.3.2 runs on the previous outputs: when every filter is within
`tolerance` of its input, the output is set to the destination and the
transition ends.

Not modelled: tolerance -1 (the browser picks the end test) and tolerance 0,
a difference within 0.01% of the tolerance and the state after it,
set_destination to the value already reached, and tau or order 0 beyond the
forwarded value.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import ANY, MAY, MUST, OPEN, Model, Prediction, Rule, Send, encode, exact


def distances(a, b):
    """Largest component and Euclidean distance between two values (or element max over lists)."""
    if isinstance(a, list):
        if not a:
            return 0.0, 0.0
        pairs = [distances(u, v) for u, v in zip(a, b)]
        return max(m for m, _ in pairs), max(e for _, e in pairs)
    if not isinstance(a, tuple):
        d = abs(a - b)
        return d, d
    diffs = [abs(x - y) for x, y in zip(a, b)]
    return max(diffs), math.sqrt(sum(x * x for x in diffs))


def toward(target, current, alpha):
    if isinstance(target, list):
        return [toward(t, c, alpha) for t, c in zip(target, current)]
    if not isinstance(target, tuple):
        return target + (current - target) * alpha
    return tuple(t + (c - t) * alpha for t, c in zip(target, current))


def quat_to_rot(q):
    """Unit quaternion (w, x, y, z) to canonical SFRotation (ax, ay, az, angle)."""
    w, x, y, z = xm.normalize(q)
    if w < 0.0:
        w, x, y, z = -w, -x, -y, -z
    s = math.sqrt(x * x + y * y + z * z)
    if s < 1e-12:
        return (0.0, 1.0, 0.0, 0.0)
    return (x / s, y / s, z / s, 2.0 * math.atan2(s, w))


class DamperModel(Model):
    """The shared X3DDamperNode reading; subclasses name the node and its type."""

    ftype = "SFFloat"
    ticks = 80
    rules = {
        "init-same": Rule(
            "39.3.3", "With initialValue equal to initialDestination the node sends that value "
            "once on initialization."),
        "init-start": Rule(
            "39.3.3", "With different initial values the node starts a transition from "
            "initialValue to initialDestination and sends isActive TRUE."),
        "init-within": Rule(
            "39.3.2", "The end test also runs at initialization: initial values already within "
            "tolerance send the destination at the first tick, and isActive FALSE may follow the "
            "TRUE of the start.", "reading"),
        "load-step": Rule(
            "39.3.2", "The initial transition takes its first step at the second tick, one frame "
            "after initialization.", "reading"),
        "start": Rule(
            "39.3.3", "A destination that starts a transition sends isActive TRUE."),
        "step": Rule(
            "39.3.2", "Each tick of a transition moves every filter by Equation (5), the first "
            "filter towards the destination and each other towards the new output of the one "
            "before, and sends the last filter's output. As 39.2 says the output follows "
            "events received at earlier times, a destination received in a timestamp applies "
            "from the next step; tau and tolerance received in it apply to its own step"
            " (finding FOL-DAMPER-ONE-STEP).",
            "reading"),
        "end": Rule(
            "39.3.2", "Before a step, when every filter is within tolerance of its input, the "
            "output becomes the destination, is sent, and isActive goes FALSE."),
        "end-vector": Rule(
            "39.3.2", "The end test of a vector or colour damper measures each filter's "
            "difference as the length of the difference vector; then as \"end\".", "reading"),
        "end-restart": Rule(
            "39.3.2", "isActive at a tick that ends one transition and starts the next is not "
            "compared.", "open"),
        "set-value": Rule(
            "39.3.3", "set_value stops any transition, sets every filter to the value and sends "
            "it; the next tick moves towards the destination."),
        "forward": Rule(
            "39.3.2", "With order 0 or tau 0 a destination is forwarded to value_changed at "
            "once."),
        "set-value-forward": Rule(
            "39.3.3", "Whether set_value overrides a forwarded destination with order 0 or tau "
            "0 is not stated.", "open"),
        "store": Rule("39.3.2", "tau and tolerance hold the last value received."),
        "set-value-stop": Rule(
            "39.3.3", "A set_value received during a transition sends isActive FALSE after the "
            "received value."),
        "set-value-restart": Rule(
            "39.3.3", "A set_value away from the destination starts a transition back to it, "
            "which sends isActive TRUE: at once when the node was idle, at the next tick when "
            "the set_value stopped a transition (one event per field per timestamp)"
            " (finding FOL-10).",
            "reading"),
        "set-value-active": Rule(
            "39.3.3", "isActive at the tick after a stopping set_value is not compared when an "
            "input arrives or the new transition ends there.", "open"),
        "browser-tolerance": Rule(
            "39.3.2", "With tolerance -1 the browser chooses when a transition ends; the "
            "outputs after its start are not compared.", "open"),
        "tolerance-edge": Rule(
            "39.3.2", "A difference within 0.01% of the tolerance, and everything after it, is "
            "not compared.", "open"),
        "init-first": Rule(
            "39.3.3", "Whether the first tick of an initial transition sends initialValue is "
            "not stated.", "open"),
    }

    stored = {"tau": "SFTime", "tolerance": "SFFloat"}
    covers = ("set_destination", "set_value", "tau", "tolerance", "order", "initialValue",
              "initialDestination", "isActive", "value_changed")

    def draw_value(self, rng):
        raise NotImplementedError

    def same_val(self, a, b) -> bool:
        return a == b

    def init_base(self, v):
        return v

    def make_tap(self, prev_d, new_d):
        return sub(new_d, prev_d)

    def fold_tap(self, base, delta):
        return add(base, delta)

    def eval_taps(self, base, taps, t, dur):
        o = base
        for start, delta in taps:
            o = add(o, scale(delta, chaser_r((t - start) / dur)))
        return o

    def step_toward(self, target, current, alpha):
        return toward(target, current, alpha)

    def dist(self, a, b):
        return distances(a, b)

    def same_val(self, a, b) -> bool:
        return a == b

    def nudged(self, value, size, rng):
        """A value at most `size` away from `value` in every component."""
        lo01 = self.ftype == "SFColor"
        if isinstance(value, list):
            return [self.nudged(v, size, rng) for v in value]
        if not isinstance(value, tuple):
            return xm.f32(value + rng.uniform(-size, size))
        return tuple(xm.f32(min(1.0, max(0.0, x + rng.uniform(-size, size)))) if lo01 else
                     xm.f32(x + rng.uniform(-size, size)) for x in value)

    def configure(self, rng: random.Random) -> None:
        self.order = rng.choice([1, 2, 3, 3, 4, 5, 0]) if rng.random() < 0.95 else 0
        self.tau = rng.choice([0.0625, 0.125, 0.25, 0.375])
        self.tolerance = -1.0 if rng.random() < 0.1 else xm.f32(rng.uniform(0.002, 0.05))
        self.initial_value = self.draw_value(rng)
        pick = rng.random()
        if pick < 0.55:
            self.initial_destination = self.initial_value
        elif pick < 0.65 and self.tolerance > 0:
            self.initial_destination = self.nudged(self.initial_value, 2 * self.tolerance, rng)
        else:
            self.initial_destination = self.draw_value(rng)
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.08:
                self.sends.append(Send(k, "set_destination", self.ftype, self.draw_value(rng)))
            elif pick < 0.11:
                self.sends.append(Send(k, "set_value", self.ftype, self.draw_value(rng)))
            elif pick < 0.125:
                self.sends.append(Send(k, "set_tau", "SFTime",
                                       rng.choice([0.0625, 0.125, 0.25])))
            elif pick < 0.135:
                self.sends.append(Send(k, "set_tolerance", "SFFloat",
                                       xm.f32(rng.uniform(0.002, 0.05))))

    def xml(self, name: str) -> str:
        return (f'<{self.node} DEF="{name}" order="{self.order}" tau="{xm.fmt64(self.tau)}" '
                f'tolerance="{xm.fmt32(self.tolerance)}" '
                f'initialValue="{encode(self.ftype, self.initial_value)}" '
                f'initialDestination="{encode(self.ftype, self.initial_destination)}"/>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock = self.clock
        dt = 1.0 / clock.fps
        tau, tol, order = self.tau, self.tolerance, self.order
        d = self.initial_destination
        o = [self.initial_value] * max(order, 1)
        by_tick = {s.tick: s for s in sends}
        lost = None             # once the state is no longer known: the rule why
        active = False
        restart_at = -1         # a set_value that stopped a transition restarts it here

        def lose(k, rule):
            nonlocal lost
            for name in self.outputs:
                p.emit(k, name, ANY, rule, OPEN)
            lost = rule

        for k in range(clock.ticks):
            s = by_tick.get(k)
            if lost:
                for name in self.outputs:
                    p.emit(k, name, ANY, lost, OPEN)
                if s is not None and s.field in ("set_tau", "set_tolerance"):
                    p.store(k, s.field[4:], exact(s.value), "store")
                continue
            if k == 0:
                if self.same_val(self.initial_value, d):
                    p.emit(0, "value_changed", exact(d), "init-same")
                elif order == 0 or tau == 0.0:
                    p.emit(0, "value_changed", ANY, "forward", OPEN)
                    p.emit(0, "isActive", ANY, "forward", OPEN)
                    lost = "forward"
                elif tol < 0:
                    p.emit(0, "isActive", exact(True), "init-start")
                    p.emit(0, "value_changed", ANY, "browser-tolerance", OPEN)
                    lost = "browser-tolerance"
                else:
                    first = self.dist(d, self.initial_value)
                    if abs(first[1] - tol) <= 1e-4 * tol + 1e-7:
                        lose(0, "tolerance-edge")
                    elif first[1] <= tol:
                        o = [d] * len(o)
                        p.emit(0, "value_changed", exact(d), "init-within")
                        p.emit(0, "isActive", exact(False), "init-within", MAY)
                    else:
                        p.emit(0, "isActive", exact(True), "init-start")
                        p.emit(0, "value_changed", exact(self.initial_value), "init-first", MAY)
                        active = True
                continue
            restart_now = restart_at == k
            quiet = restart_now and s is not None   # isActive not compared this tick
            if quiet:
                p.emit(k, "isActive", ANY, "set-value-active", OPEN)
            stepped = True
            pending = None
            if s is not None:
                if s.field == "set_tau":
                    tau = s.value
                    p.store(k, "tau", exact(tau), "store")
                    if tau == 0.0 and active:
                        lose(k, "forward")
                        continue
                elif s.field == "set_tolerance":
                    tol = s.value
                    p.store(k, "tolerance", exact(tol), "store")
                elif s.field == "set_value":
                    if order == 0 or tau == 0.0:
                        lose(k, "set-value-forward")
                        continue
                    o = [s.value] * max(order, 1)
                    p.emit(k, "value_changed", exact(s.value), "set-value")
                    moves = not self.same_val(s.value, d)
                    if not quiet:
                        if active:
                            p.emit(k, "isActive", exact(False), "set-value-stop")
                            if moves:
                                restart_at = k + 1
                        elif moves:
                            p.emit(k, "isActive", exact(True), "set-value-restart")
                    active = moves
                    stepped = False
                else:  # set_destination
                    if order == 0 or tau == 0.0:
                        o = [s.value] * max(order, 1)
                        d = s.value
                        p.emit(k, "value_changed", exact(d), "forward")
                        p.emit(k, "isActive", ANY, "forward", OPEN)
                        continue
                    if self.same_val(s.value, o[-1]) and all(self.same_val(x, s.value) for x in o):
                        lose(k, "tolerance-edge")
                        continue
                    if not active:
                        d = s.value
                        if tol < 0:
                            p.emit(k, "isActive", exact(True), "start")
                            lose(k, "browser-tolerance")
                            continue
                        if not quiet:
                            p.emit(k, "isActive", exact(True), "start")
                        active = True
                        continue
                    pending = s.value
            if not active or not stepped:
                continue
            if tol < 0:
                lose(k, "browser-tolerance")
                continue
            # 39.3.2: test for the end before calculating the new output.
            ins = [d] + o[:-1]
            pairs = [self.dist(a, b) for a, b in zip(ins, o)]
            if any(abs(e - tol) <= 1e-4 * tol + 1e-7 for _, e in pairs):
                lose(k, "tolerance-edge")
                continue
            if all(e <= tol for _, e in pairs):
                o = [d] * len(o)
                end = "end-vector" if isinstance(d, (tuple, list)) else "end"
                p.emit(k, "value_changed", exact(d), end)
                if pending is not None:
                    # Ends and restarts in one timestamp.
                    if not quiet:
                        p.emit(k, "isActive", ANY, "end-restart", OPEN)
                    d = pending
                    continue
                if restart_now and not quiet:
                    p.emit(k, "isActive", ANY, "set-value-active", OPEN)
                elif not quiet:
                    p.emit(k, "isActive", exact(False), end)
                active = False
                continue
            alpha = math.exp(-dt / tau)
            new = []
            for i, prev in enumerate(o):
                target = d if i == 0 else new[i - 1]
                new.append(self.step_toward(target, prev, alpha))
            o = new
            if pending is not None:
                d = pending
            p.emit(k, "value_changed", exact(o[-1]), "load-step" if self.load_tick(k, sends)
                   else "step")
            if restart_now and not quiet:
                p.emit(k, "isActive", exact(True), "set-value-restart")
        return p

    def load_tick(self, k, sends) -> bool:
        """The first step of the initial transition, before any input."""
        return k == 1 and not self.same_val(self.initial_value, self.initial_destination) and \
            not any(s.tick == 1 for s in sends)


class ScalarDamper(DamperModel):
    node = "ScalarDamper"
    ftype = "SFFloat"
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end-vector"}
    outputs = {"isActive": "SFBool", "value_changed": "SFFloat"}

    def draw_value(self, rng):
        return xm.f32(rng.uniform(-5, 5))


class PositionDamper(DamperModel):
    node = "PositionDamper"
    ftype = "SFVec3f"
    outputs = {"isActive": "SFBool", "value_changed": "SFVec3f"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(3))


class PositionDamper2D(DamperModel):
    node = "PositionDamper2D"
    ftype = "SFVec2f"
    outputs = {"isActive": "SFBool", "value_changed": "SFVec2f"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(2))


class ColorDamper(DamperModel):
    node = "ColorDamper"
    ftype = "SFColor"
    outputs = {"isActive": "SFBool", "value_changed": "SFColor"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(0, 1)) for _ in range(3))


class OrientationDamper(DamperModel):
    node = "OrientationDamper"
    ftype = "SFRotation"
    outputs = {"isActive": "SFBool", "value_changed": "SFRotation"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def draw_value(self, rng):
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        return (*axis, xm.f32(rng.uniform(-math.pi + 0.1, math.pi - 0.1)))

    def step_toward(self, target, current, alpha):
        return quat_to_rot(xm.quat_slerp(xm.quat(target), xm.quat(current), alpha))

    def dist(self, a, b):
        d = xm.rotation_between(xm.quat(a), xm.quat(b))
        return d, d

    def same_val(self, a, b) -> bool:
        return xm.rotation_between(xm.quat(a), xm.quat(b)) < 1e-6

    def nudged(self, value, size, rng):
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        delta = xm.quat((*axis, rng.uniform(1e-3, size)))
        return quat_to_rot(xm.quat_mul(xm.quat(value), delta))


class CoordinateDamper(DamperModel):
    node = "CoordinateDamper"
    ftype = "MFVec3f"
    outputs = {"isActive": "SFBool", "value_changed": "MFVec3f"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def configure(self, rng: random.Random) -> None:
        self.length = rng.randint(1, 4)
        super().configure(rng)

    def draw_value(self, rng):
        return [tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(3)) for _ in range(self.length)]


class TexCoordDamper2D(DamperModel):
    node = "TexCoordDamper2D"
    ftype = "MFVec2f"
    outputs = {"isActive": "SFBool", "value_changed": "MFVec2f"}
    rules = {k: v for k, v in DamperModel.rules.items() if k != "end"}

    def configure(self, rng: random.Random) -> None:
        self.length = rng.randint(1, 4)
        super().configure(rng)

    def draw_value(self, rng):
        return [tuple(xm.f32(rng.uniform(-2, 2)) for _ in range(2)) for _ in range(self.length)]


def add(a, b):
    if isinstance(a, list):
        return [add(u, v) for u, v in zip(a, b)]
    if not isinstance(a, tuple):
        return a + b
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    if isinstance(a, list):
        return [sub(u, v) for u, v in zip(a, b)]
    if not isinstance(a, tuple):
        return a - b
    return tuple(x - y for x, y in zip(a, b))


def scale(a, f):
    if isinstance(a, list):
        return [scale(u, f) for u in a]
    if not isinstance(a, tuple):
        return a * f
    return tuple(x * f for x in a)


def chaser_r(x: float) -> float:
    """The core function R(x) of 39.3.1: a half cosine from 0 to 1."""
    if x <= 0.0:
        return 0.0
    if x >= 1.0:
        return 1.0
    return (1.0 - math.cos(math.pi * x)) / 2.0


class ChaserModel(Model):
    """The shared X3DChaserNode reading; subclasses name the node and its type.

    Each set_destination at time T_n adds A_n(t) = (d_n - d_(n-1)) R((t - T_n)/D)
    (Equation 1); the output is d_(k-1) plus every transition (Equation 3).
    """

    ftype = "SFFloat"
    ticks = 80
    rules = {
        "init-same": Rule(
            "39.3.3", "With initialValue equal to initialDestination the node sends that value "
            "once on initialization."),
        "init-start": Rule(
            "39.3.3", "With different initial values the node starts a transition from "
            "initialValue to initialDestination and sends isActive TRUE."),
        "init-first": Rule(
            "39.3.3", "Whether the first tick of an initial transition sends initialValue is "
            "not stated.", "open"),
        "start": Rule("39.3.3", "A destination that starts a transition sends isActive TRUE."),
        "step": Rule(
            "39.3.1", "Each tick of a transition sends the last destination before the stored "
            "events plus the transition of every event received in the last duration seconds, "
            "each the change of destination times R((t - T)/duration). Events keep the time "
            "they were received: no time slots (finding FOL-CHASER-AFTER-INPUTS).", "reading"),
        "start-value": Rule(
            "39.3.1", "The tick of an event that starts a transition may send the unchanged "
            "output.", "reading"),
        "end": Rule(
            "39.3.1", "duration seconds after the last event every transition is complete: the "
            "output is the destination, and isActive goes FALSE."),
        "set-value": Rule(
            "39.3.3", "set_value stops any transition, sends the value, and a transition from it "
            "to the destination that is set starts at once."),
        "set-value-stop": Rule(
            "39.3.3", "A set_value received during a transition sends isActive FALSE after the "
            "received value."),
        "set-value-restart": Rule(
            "39.3.3", "A set_value away from the destination starts a transition back to it, "
            "which sends isActive TRUE: at once when the node was idle, at the next tick when "
            "the set_value stopped a transition (one event per field per timestamp).",
            "reading"),
        "set-value-active": Rule(
            "39.3.3", "isActive at the tick after a stopping set_value is not compared when an "
            "input arrives there.", "open"),
        "same-destination": Rule(
            "39.3.1", "A destination equal to the one set adds a transition of zero size; "
            "whether it starts or prolongs a transition is not stated.", "open"),
    }
    covers = ("set_destination", "set_value", "duration", "initialValue", "initialDestination",
              "isActive", "value_changed")

    def draw_value(self, rng):
        raise NotImplementedError

    def same_val(self, a, b) -> bool:
        return a == b

    def init_base(self, v):
        return v

    def make_tap(self, prev_d, new_d):
        return sub(new_d, prev_d)

    def fold_tap(self, base, delta):
        return add(base, delta)

    def eval_taps(self, base, taps, t, dur):
        o = base
        for start, delta in taps:
            o = add(o, scale(delta, chaser_r((t - start) / dur)))
        return o

    def configure(self, rng: random.Random) -> None:
        self.duration = rng.choice([0.25, 0.5, 0.75, 1.0])
        self.initial_value = self.draw_value(rng)
        self.initial_destination = (self.initial_value if rng.random() < 0.6
                                    else self.draw_value(rng))
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.07:
                self.sends.append(Send(k, "set_destination", self.ftype, self.draw_value(rng)))
            elif pick < 0.09:
                self.sends.append(Send(k, "set_value", self.ftype, self.draw_value(rng)))

    def xml(self, name: str) -> str:
        return (f'<{self.node} DEF="{name}" duration="{xm.fmt64(self.duration)}" '
                f'initialValue="{encode(self.ftype, self.initial_value)}" '
                f'initialDestination="{encode(self.ftype, self.initial_destination)}"/>')

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        clock, dur = self.clock, self.duration
        by_tick = {s.tick: s for s in sends}
        d = self.initial_destination
        base = self.init_base(self.initial_value)
        taps: list[tuple[float, object]] = []
        active = False
        lost = None
        restart_at = -1

        def output(t):
            return self.eval_taps(base, taps, t, dur)

        for k in range(clock.ticks):
            t = clock.time(k)
            s = by_tick.get(k)
            if lost:
                for name in self.outputs:
                    p.emit(k, name, ANY, lost, OPEN)
                continue
            if k == 0:
                if self.same_val(self.initial_value, d):
                    p.emit(0, "value_changed", exact(d), "init-same")
                else:
                    p.emit(0, "isActive", exact(True), "init-start")
                    p.emit(0, "value_changed", exact(self.initial_value), "init-first", MAY)
                    taps = [(t, self.make_tap(self.initial_value, d))]
                    active = True
                continue
            restart_now = restart_at == k
            quiet = restart_now and s is not None
            if quiet:
                p.emit(k, "isActive", ANY, "set-value-active", OPEN)
            if s is not None and s.field == "set_value":
                v = s.value
                p.emit(k, "value_changed", exact(v), "set-value")
                moves = not self.same_val(v, d)
                if not quiet:
                    if active:
                        p.emit(k, "isActive", exact(False), "set-value-stop")
                        if moves:
                            restart_at = k + 1
                    elif moves:
                        p.emit(k, "isActive", exact(True), "set-value-restart")
                base = self.init_base(v)
                taps = [(t, self.make_tap(v, d))] if moves else []
                active = moves
                continue
            if s is not None:   # set_destination
                if self.same_val(s.value, d):
                    lost = "same-destination"
                    for name in self.outputs:
                        p.emit(k, name, ANY, lost, OPEN)
                    continue
                # Fold transitions that are complete into the base.
                done = [(st, dl) for st, dl in taps if t - st >= dur]
                for _, dl in done:
                    base = self.fold_tap(base, dl)
                taps = [(st, dl) for st, dl in taps if t - st < dur]
                taps.append((t, self.make_tap(d, s.value)))
                d = s.value
                if not active:
                    if not quiet:
                        p.emit(k, "isActive", exact(True), "start")
                    p.emit(k, "value_changed", exact(output(t)), "start-value", MAY)
                    active = True
                    continue
            if not active:
                continue
            if all(t - st >= dur for st, _ in taps):
                base, taps = self.init_base(d), []
                p.emit(k, "value_changed", exact(d), "end")
                if not quiet:
                    p.emit(k, "isActive", ANY if restart_now else exact(False),
                           "set-value-active" if restart_now else "end",
                           OPEN if restart_now else MUST)
                active = False
                continue
            p.emit(k, "value_changed", exact(output(t)), "step")
            if restart_now and not quiet:
                p.emit(k, "isActive", exact(True), "set-value-restart")
        return p


class ScalarChaser(ChaserModel):
    node = "ScalarChaser"
    ftype = "SFFloat"
    outputs = {"isActive": "SFBool", "value_changed": "SFFloat"}

    def draw_value(self, rng):
        return xm.f32(rng.uniform(-5, 5))


class PositionChaser(ChaserModel):
    node = "PositionChaser"
    ftype = "SFVec3f"
    outputs = {"isActive": "SFBool", "value_changed": "SFVec3f"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(3))


class PositionChaser2D(ChaserModel):
    node = "PositionChaser2D"
    ftype = "SFVec2f"
    outputs = {"isActive": "SFBool", "value_changed": "SFVec2f"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(2))


class ColorChaser(ChaserModel):
    node = "ColorChaser"
    ftype = "SFColor"
    outputs = {"isActive": "SFBool", "value_changed": "SFColor"}

    def draw_value(self, rng):
        return tuple(xm.f32(rng.uniform(0, 1)) for _ in range(3))


class OrientationChaser(ChaserModel):
    node = "OrientationChaser"
    ftype = "SFRotation"
    outputs = {"isActive": "SFBool", "value_changed": "SFRotation"}

    def draw_value(self, rng):
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        return (*axis, xm.f32(rng.uniform(-math.pi + 0.1, math.pi - 0.1)))

    def same_val(self, a, b) -> bool:
        return xm.rotation_between(xm.quat(a), xm.quat(b)) < 1e-6

    def init_base(self, v):
        return xm.quat(v)

    def make_tap(self, prev_d, new_d):
        return xm.quat_mul(xm.quat_conj(xm.quat(prev_d)), xm.quat(new_d))

    def fold_tap(self, base, delta):
        return xm.quat_mul(base, delta)

    def eval_taps(self, base, taps, t, dur):
        res = base
        for start, delta_q in taps:
            res = xm.quat_slerp(res, xm.quat_mul(res, delta_q), chaser_r((t - start) / dur))
        return quat_to_rot(res)


class CoordinateChaser(ChaserModel):
    node = "CoordinateChaser"
    ftype = "MFVec3f"
    outputs = {"isActive": "SFBool", "value_changed": "MFVec3f"}

    def configure(self, rng: random.Random) -> None:
        self.length = rng.randint(1, 4)
        super().configure(rng)

    def draw_value(self, rng):
        return [tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(3)) for _ in range(self.length)]


class TexCoordChaser2D(ChaserModel):
    node = "TexCoordChaser2D"
    ftype = "MFVec2f"
    outputs = {"isActive": "SFBool", "value_changed": "MFVec2f"}

    def configure(self, rng: random.Random) -> None:
        self.length = rng.randint(1, 4)
        super().configure(rng)

    def draw_value(self, rng):
        return [tuple(xm.f32(rng.uniform(-2, 2)) for _ in range(2)) for _ in range(self.length)]


MODELS = [ScalarDamper, PositionDamper, PositionDamper2D, ColorDamper,
          OrientationDamper, CoordinateDamper, TexCoordDamper2D,
          ScalarChaser, PositionChaser, PositionChaser2D, ColorChaser,
          OrientationChaser, CoordinateChaser, TexCoordChaser2D]

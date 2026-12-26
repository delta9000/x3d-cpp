"""Interpolation component (ISO/IEC 19775-1 clause 19), read from the clause.

19.2.2 defines the piecewise-linear function every linear interpolator
evaluates, 19.3.1 the events of X3DInterpolatorNode, and 19.4 what each node
interpolates. 19.2.4 gives the Hermite spline of the three Spline nodes.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import (
    ANY,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    Want,
    encode,
    exact,
    one_of,
)


def grid(rng: random.Random, lo: int, hi: int, step: int) -> float:
    """A float32-exact value k / step with lo <= k <= hi."""
    return rng.randint(lo, hi) / step


def random_keys(rng: random.Random, n: int) -> list[float]:
    keys = sorted(grid(rng, -16, 32, 16) for _ in range(n))
    if n >= 2 and rng.random() < 0.35:        # a discontinuity: one key twice
        i = rng.randrange(n - 1)
        keys[i + 1] = keys[i]
    if n >= 3 and rng.random() < 0.1:         # and three times
        i = rng.randrange(n - 2)
        keys[i + 1] = keys[i + 2] = keys[i]
    return sorted(keys)


def random_fraction(rng: random.Random, keys: list[float]) -> float:
    if not keys:
        return grid(rng, -64, 64, 64)
    lo, hi = keys[0], keys[-1]
    pick = rng.random()
    if pick < 0.25:
        return rng.choice(keys)                               # exactly on a key
    if pick < 0.45 and len(keys) > 1:
        i = rng.randrange(len(keys) - 1)
        return (keys[i] + keys[i + 1]) / 2                    # a midpoint
    if pick < 0.55:
        return lo - grid(rng, 1, 64, 16)                      # below the range
    if pick < 0.65:
        return hi + grid(rng, 1, 64, 16)                      # above the range
    if pick < 0.9:
        return xm.f32(lo + (hi - lo) * rng.random()) if hi > lo else lo
    return grid(rng, -128, 256, 64)


class KeyframeModel(Model):
    """The piecewise-linear f(t) of 19.2.2 for one value per key."""

    value_type = "SFFloat"          # one key value, and the output for single-valued nodes
    multi = False                   # the output holds m values per key
    extra_attributes = ""

    rules = {
        "no-keys": Rule("19.3.1", "A node with no keys sends no event."),
        "clamp-low": Rule("19.2.2", "A fraction below the first key gives the first key value."),
        "clamp-high": Rule("19.2.2", "A fraction above the last key gives the last key value."),
        "at-key": Rule("19.2.2", "A fraction equal to a key gives that key's value."),
        "between": Rule("19.2.2", "Between two keys the value is the interpolant of their values."),
        "repeated-key": Rule(
            "19.2.2", "At a key given more than once the value is the first or the last value "
            "given for that key."),
        "initial": Rule(
            "19.3.1", "value_changed read before any input is keyValue[0], or the type's initial "
            "value when keyValue is empty."),
        "store": Rule("4.4.2.2", "An inputOutput field holds the value it last received."),
        "uncounted": Rule(
            "19.3.1", "Key and key value counts that do not correspond leave the result undefined.",
            "open"),
        "same-time": Rule(
            "4.4.8.3", "A fraction and a new key list with one timestamp apply in either order.",
            "open"),
    }

    # ---- per type

    def random_value(self, rng: random.Random):
        return grid(rng, -512, 512, 8)

    def acceptable_pair(self, a, b) -> bool:
        return True

    def interpolate(self, a, b, s: float):
        return a + (b - a) * s

    def at(self, value):
        """The output for a fraction exactly at a key."""
        return value

    def magnitude(self) -> float:
        return 64.0

    initial_empty: object = 0.0
    tol = 2e-5

    # ---- configuration

    def random_frames(self, rng: random.Random, n: int, m: int) -> list:
        """n frames of m values each, flattened; neighbours can be interpolated."""
        frames: list[list] = []
        for _ in range(n):
            for _attempt in range(200):
                frame = [self.random_value(rng) for _ in range(m)]
                if not frames or all(self.acceptable_pair(a, b) for a, b in zip(frames[-1], frame)):
                    break
            frames.append(frame)
        return [v for frame in frames for v in frame]

    def configure(self, rng: random.Random) -> None:
        n = rng.choice([0, 1, 2, 2, 3, 3, 4, 5, 6])
        self.m = rng.choice([1, 2, 3, 4]) if self.multi else 1
        self.key = random_keys(rng, n)
        self.key_value = self.random_frames(rng, n, self.m)
        ticks = self.clock.ticks
        key, key_value = self.key, self.key_value
        rekey = {rng.randrange(1, ticks) for _ in range(rng.choice([0, 0, 0, 1, 2]))}
        for k in range(ticks):
            if k in rekey:
                n2 = rng.choice([0, 1, 2, 3, 4])
                key = random_keys(rng, n2)
                key_value = self.random_frames(rng, n2, self.m)
                self.sends.append(Send(k, "set_key", "MFFloat", key))
                if rng.random() < 0.9:      # else the counts stop corresponding
                    self.sends.append(Send(k, "set_keyValue", "M" + self.value_type[1:], key_value))
                if rng.random() < 0.85:
                    continue                # a fraction in the same tick is the rare case
            if rng.random() < 0.6:
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       xm.f32(random_fraction(rng, key))))

    @property
    def mf_type(self) -> str:
        return "M" + self.value_type[1:]

    def xml(self, name: str) -> str:
        return (f'<{self.node} DEF="{name}" key="{encode("MFFloat", self.key)}" '
                f'keyValue="{encode(self.mf_type, self.key_value)}"{self.extra_attributes}/>')

    # ---- the function of 19.2.2

    def frame(self, key_value: list, i: int, m: int):
        return key_value[i * m:(i + 1) * m] if self.multi else key_value[i]

    def shaped(self, frame, fn):
        return [fn(v) for v in frame] if self.multi else fn(frame)

    def pair(self, a, b, fn):
        return [fn(x, y) for x, y in zip(a, b)] if self.multi else fn(a, b)

    def evaluate(self, key: list[float], key_value: list, t: float) -> tuple[Want, str]:
        n = len(key)
        m = len(key_value) // n
        scale = self.magnitude()

        def value_at(i):
            return self.shaped(self.frame(key_value, i, m), self.at)

        def at_key(i) -> tuple[Want, str]:
            first = key.index(key[i])
            last = n - 1 - key[::-1].index(key[i])
            if first == last:
                return exact(value_at(first), scale=scale, tol=self.tol), "at-key"
            return one_of(value_at(first), value_at(last), scale=scale, tol=self.tol), "repeated-key"

        if t < key[0]:
            return exact(value_at(0), scale=scale, tol=self.tol), "clamp-low"
        if t > key[-1]:
            return exact(value_at(n - 1), scale=scale, tol=self.tol), "clamp-high"
        if t in key:
            return at_key(key.index(t))
        i = max(j for j in range(n) if key[j] < t)      # key[i] < t < key[i + 1]
        s = (t - key[i]) / (key[i + 1] - key[i])
        value = self.pair(self.frame(key_value, i, m), self.frame(key_value, i + 1, m),
                          lambda a, b: self.interpolate(a, b, s))
        return exact(value, scale=scale, tol=self.tol), "between"

    def counted(self, key: list, key_value: list) -> bool:
        if not key:
            return True
        if self.multi:
            return bool(key_value) and len(key_value) % len(key) == 0
        return len(key_value) == len(key)

    outputs: dict[str, str] = {}
    stored: dict[str, str] = {}

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        key, key_value = list(self.key), list(self.key_value)
        if not self.multi:
            first = self.at(key_value[0]) if key_value else self.initial_empty
            p.initial["value_changed"] = (exact(first, scale=self.magnitude(), tol=self.tol), "initial")
        elif not key_value:
            p.initial["value_changed"] = (exact([]), "initial")
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in sorted(by_tick):
            fraction = None
            rekeyed = False
            for s in by_tick[k]:
                if s.field == "set_key":
                    key, rekeyed = list(s.value), True
                    p.store(k, "key", exact(key), "store")
                elif s.field == "set_keyValue":
                    key_value, rekeyed = list(s.value), True
                    p.store(k, "keyValue", exact(key_value, scale=self.magnitude()), "store")
                else:
                    fraction = s.value
            if fraction is None:
                continue
            if rekeyed:
                p.emit(k, "value_changed", ANY, "same-time", OPEN)
            elif not key:
                p.emit(k, "value_changed", ANY, "no-keys", NEVER)
            elif not self.counted(key, key_value):
                p.emit(k, "value_changed", ANY, "uncounted", OPEN)
            else:
                want, rule = self.evaluate(key, key_value, fraction)
                p.emit(k, "value_changed", want, rule)
        return p


def keyframe(node: str, value_type: str, *, multi: bool = False):
    """Fill in the fields every keyframe model declares from its types."""
    def wrap(cls):
        cls.node = node
        cls.value_type = value_type
        cls.multi = multi
        mf = "M" + value_type[1:]
        cls.outputs = {"value_changed": mf if multi else value_type}
        cls.stored = {"value_changed": mf if multi else value_type, "key": "MFFloat",
                      "keyValue": mf}
        cls.covers = ("set_fraction", "key", "keyValue", "value_changed")
        return cls
    return wrap


@keyframe("ScalarInterpolator", "SFFloat")
class ScalarInterpolator(KeyframeModel):
    pass


def random_vec(rng: random.Random, width: int):
    return tuple(grid(rng, -512, 512, 8) for _ in range(width))


@keyframe("PositionInterpolator", "SFVec3f")
class PositionInterpolator(KeyframeModel):
    initial_empty = (0.0, 0.0, 0.0)

    def random_value(self, rng):
        return random_vec(rng, 3)

    def interpolate(self, a, b, s):
        return xm.lerp(a, b, s)


@keyframe("PositionInterpolator2D", "SFVec2f")
class PositionInterpolator2D(KeyframeModel):
    initial_empty = (0.0, 0.0)

    def random_value(self, rng):
        return random_vec(rng, 2)

    def interpolate(self, a, b, s):
        return xm.lerp(a, b, s)


@keyframe("CoordinateInterpolator", "SFVec3f", multi=True)
class CoordinateInterpolator(PositionInterpolator):
    pass


@keyframe("CoordinateInterpolator2D", "SFVec2f", multi=True)
class CoordinateInterpolator2D(PositionInterpolator2D):
    pass


def random_unit(rng: random.Random):
    while True:
        v = (rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))
        n = xm.norm(v)
        if 0.2 < n <= 1:
            return tuple(xm.f32(c / n) for c in v)


@keyframe("NormalInterpolator", "SFVec3f", multi=True)
class NormalInterpolator(KeyframeModel):
    """19.4.5: interpolation along the shortest arc on the unit sphere."""

    rules = {
        **KeyframeModel.rules,
        "between": Rule(
            "19.4.5", "Between two keys each normal lies on the shortest arc between its key "
            "normals, at an arc length proportional to the fraction, and has unit length."),
        "at-key": Rule("19.4.5", "A fraction equal to a key gives that key's normals, normalized."),
    }
    tol = 1e-4

    def magnitude(self):
        return 1.0

    def random_value(self, rng):
        return random_unit(rng)

    def acceptable_pair(self, a, b):
        return xm.dot(a, b) > -0.8          # opposite normals are undefined

    def interpolate(self, a, b, s):
        return xm.slerp_unit(xm.normalize(a), xm.normalize(b), s)

    def at(self, value):
        return xm.normalize(value)


def random_rotation(rng: random.Random):
    axis = random_unit(rng)
    angle = rng.choice([0.0, rng.uniform(-6.5, 6.5), rng.uniform(0, 3.1), rng.uniform(3.2, 6.2)])
    return (*axis, xm.f32(angle))


@keyframe("OrientationInterpolator", "SFRotation")
class OrientationInterpolator(KeyframeModel):
    """19.4.6: the shortest path between two orientations, linear in arc length."""

    rules = {
        **KeyframeModel.rules,
        "between": Rule(
            "19.4.6", "Between two keys the orientation lies on the shortest path between the key "
            "orientations, linear in arc length; a key pair more than pi apart interpolates on "
            "the arc complement."),
    }
    initial_empty = (0.0, 0.0, 1.0, 0.0)

    def random_value(self, rng):
        return random_rotation(rng)

    def acceptable_pair(self, a, b):
        # Orientations a half turn apart have no shortest path (undefined).
        return xm.rotation_between(xm.quat(a), xm.quat(b)) < math.pi - 0.2

    def interpolate(self, a, b, s):
        q = xm.quat_slerp(xm.quat(a), xm.quat(b), s)
        w = max(-1.0, min(1.0, q[0]))
        angle = 2 * math.acos(w)
        sin = math.sqrt(max(0.0, 1 - w * w))
        if sin < 1e-12:
            return (0.0, 0.0, 1.0, 0.0)
        return (q[1] / sin, q[2] / sin, q[3] / sin, angle)


def quat_exp(v):
    """The unit quaternion of a rotation by 2|v| about v."""
    a = xm.norm(v)
    return (math.cos(a), *(xm.scale(v, math.sin(a) / a) if a > 1e-12 else v))


def quat_log(q):
    """The inverse of quat_exp, for the turn of at most pi."""
    if q[0] < 0:
        q = xm.scale(q, -1.0)
    n = xm.norm(q[1:])
    return xm.scale(q[1:], math.atan2(n, q[0]) / n) if n > 1e-12 else (0.0, 0.0, 0.0)


def squad_controls(keys):
    """Shoemake's inner quaternions; an end key is its own."""
    inner = list(keys)
    for i in range(1, len(keys) - 1):
        back = quat_log(xm.quat_mul(xm.quat_conj(keys[i]), keys[i - 1]))
        ahead = quat_log(xm.quat_mul(xm.quat_conj(keys[i]), keys[i + 1]))
        inner[i] = xm.quat_mul(keys[i], quat_exp(xm.scale(xm.add(back, ahead), -0.25)))
    return inner


class SquadOrientationInterpolator(Model):
    """19.4.13: spherical cubic interpolation through evenly spaced key rotations."""

    node = "SquadOrientationInterpolator"
    outputs = {"value_changed": "SFRotation"}
    stored = {"normalizeVelocity": "SFBool"}
    covers = ("set_fraction", "key", "keyValue", "normalizeVelocity", "value_changed")
    rules = {
        "at-key": Rule("19.4.13", "At a key the value is the key rotation."),
        "clamp": Rule("19.2.2", "A fraction outside the keys gives the nearest end's key value.", "reading"),
        "between": Rule("19.4.13", "Between keys the value is Shoemake's squad: slerp of the slerps of the keys "
                                   "and of their inner quaternions, by 2h(1 - h).", "reading"),
        "ends": Rule("19.4.13", "The inner quaternion of the first and last key is the key itself, for which "
                                "the clause gives no rule (finding INTERP-SQUAD-END-KEYS).", "reading"),
        "no-velocity": Rule("19.2.4", "normalizeVelocity rescales keyVelocity values. The node has no such "
                                      "field, so the value is the same with the flag set.", "reading"),
        "initial": KeyframeModel.rules["initial"],
        "store": KeyframeModel.rules["store"],
    }

    def configure(self, rng: random.Random) -> None:
        # Turns between keys stay small, where every arc involved is the shortest one.
        turns = [xm.quat(random_rotation(rng))]
        for _ in range(rng.choice((1, 2, 3, 4, 4, 8))):
            x, y, z, _ = random_rotation(rng)
            turns.append(xm.quat_mul(turns[-1], xm.quat((x, y, z, rng.uniform(0.1, 1.2)))))
        self.value = []
        for i, q in enumerate(turns):
            # Change the representation at some keys without changing the
            # turn. The relative quaternions then cross hemispheres.
            if i % 3 == 2:
                q = xm.scale(q, -1.0)
            axis = xm.scale(q[1:], 1 / max(xm.norm(q[1:]), 1e-9))
            self.value.append(tuple(map(xm.f32, (*axis, 2 * math.atan2(xm.norm(q[1:]), q[0])))))
        self.key = [i / 8 for i in range(len(turns))]
        self.normalize = rng.random() < 0.5
        if rng.random() < 0.5:
            self.sends.append(Send(rng.randrange(1, self.clock.ticks), "set_normalizeVelocity", "SFBool",
                                   not self.normalize))
        for k in range(self.clock.ticks):
            if rng.random() < 0.7:
                fraction = rng.choice((rng.randrange(-8, 72) / 64, rng.choice(self.key)))
                self.sends.append(Send(k, "set_fraction", "SFFloat", fraction))

    def xml(self, name: str) -> str:
        return (f'<SquadOrientationInterpolator DEF="{name}" key="{encode("MFFloat", self.key)}" '
                f'keyValue="{encode("MFRotation", self.value)}" '
                f'normalizeVelocity="{encode("SFBool", self.normalize)}"/>')

    def evaluate(self, t: float) -> tuple[tuple, str]:
        if t < self.key[0] or t > self.key[-1]:
            return self.value[0 if t < self.key[0] else -1], "clamp"
        if t in self.key:
            return self.value[self.key.index(t)], "at-key"
        keys = [xm.quat(self.value[0])]
        for v in self.value[1:]:
            q = xm.quat(v)
            keys.append(q if xm.dot(q, keys[-1]) >= 0 else xm.scale(q, -1.0))
        inner = squad_controls(keys)
        i = max(j for j, key in enumerate(self.key) if key < t)
        h = (t - self.key[i]) / (self.key[i + 1] - self.key[i])
        q = xm.slerp_unit(xm.slerp_unit(keys[i], keys[i + 1], h),
                          xm.slerp_unit(inner[i], inner[i + 1], h), 2 * h * (1 - h))
        n = xm.norm(q[1:])
        axis = xm.scale(q[1:], 1 / n) if n > 1e-9 else (0.0, 0.0, 1.0)
        return (*axis, 2 * math.atan2(n, q[0])), "ends" if i in (0, len(keys) - 2) else "between"

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        p.initial["value_changed"] = (exact(self.value[0]), "initial")
        normalize = self.normalize
        for s in sends:
            if s.field == "set_normalizeVelocity":
                normalize = s.value
                p.store(s.tick, "normalizeVelocity", exact(normalize), "store")
                continue
            want, rule = self.evaluate(s.value)
            if normalize and rule in ("between", "ends"):
                p.note("no-velocity")
            p.emit(s.tick, "value_changed", exact(want, tol=1e-4), rule)
        return p


def random_color(rng: random.Random):
    hsv = (rng.random(), rng.uniform(0.3, 1.0), rng.uniform(0.3, 1.0))
    return tuple(xm.f32(c) for c in xm.hsv_to_rgb(hsv))


def hue_distance(a, b) -> float:
    d = abs(xm.rgb_to_hsv(a)[0] - xm.rgb_to_hsv(b)[0]) % 1.0
    return min(d, 1 - d)


@keyframe("ColorInterpolator", "SFColor")
class ColorInterpolator(KeyframeModel):
    """19.4.1: linear interpolation in HSV space, events in RGB."""

    rules = {
        **KeyframeModel.rules,
        "between": Rule(
            "19.4.1", "Between two keys the colour is the linear interpolant of the key colours "
            "in HSV space, hue taking the shorter way round, sent as RGB."),
    }
    initial_empty = (0.0, 0.0, 0.0)
    tol = 2e-4

    def magnitude(self):
        return 1.0

    def random_value(self, rng):
        return random_color(rng)

    def acceptable_pair(self, a, b):
        return hue_distance(a, b) < 0.4     # complementary hues are undefined

    def interpolate(self, a, b, s):
        ha, sa, va = xm.rgb_to_hsv(a)
        hb, sb, vb = xm.rgb_to_hsv(b)
        dh = hb - ha
        if dh > 0.5:
            dh -= 1
        elif dh < -0.5:
            dh += 1
        return xm.hsv_to_rgb((ha + dh * s, sa + (sb - sa) * s, va + (vb - va) * s))



# ----------------------------------------------------------- 19.2.4 Hermite


def strict_keys(rng: random.Random, n: int) -> list[float]:
    """n strictly increasing keys: a spline segment of zero length divides by zero."""
    return sorted(rng.sample(range(-16, 33), n)) if n else []


class SplineModel(Model):
    """The Hermite spline of 19.2.4 with its non-uniform key adjustment."""

    width = 1                       # components of one value
    value_type = "SFFloat"

    rules = {
        "no-keys": Rule("19.3.1", "A node with no keys sends no event."),
        "clamp-low": Rule(
            "19.2.2", "A fraction below the first key gives the first key value.", "reading"),
        "clamp-high": Rule(
            "19.2.2", "A fraction at or above the last key gives the last key value.", "reading"),
        "segment": Rule(
            "19.2.4", "Within a segment the value is S^T H C with the tangents T0 at its first "
            "key and T1 at its second, each scaled for unequal key intervals."),
        "computed-velocity": Rule(
            "19.2.4", "A velocity the author does not give is (v[i+1] - v[i-1]) / 2, and is "
            "zero at the two ends of an open spline."),
        "given-velocity": Rule(
            "19.2.4", "keyVelocity supplies every velocity when it has one value per key, and "
            "the first and last when it has two; any other size is ignored."),
        "normalized-velocity": Rule(
            "19.2.4", "With normalizeVelocity a given velocity is rescaled to the length of "
            "the whole path, D_tot / |keyVelocity[i]|."),
        "closed": Rule(
            "19.2.4", "A closed spline wraps key values and key intervals round its ends; "
            "closed is ignored when the end key values differ or both end velocities are "
            "given. The model wraps the interval lengths, not the key numbers.", "reading"),
        "initial": KeyframeModel.rules["initial"],
        "store": KeyframeModel.rules["store"],
        "uncounted": KeyframeModel.rules["uncounted"],
        "same-time": KeyframeModel.rules["same-time"],
    }
    covers = ("set_fraction", "key", "keyValue", "keyVelocity", "closed", "normalizeVelocity",
              "value_changed")
    initial_empty: object = 0.0

    # ---- values as tuples of `width` components

    def vec(self, value) -> tuple:
        return (value,) if self.width == 1 else tuple(value)

    def unvec(self, v: tuple):
        return v[0] if self.width == 1 else v

    def random_value(self, rng: random.Random):
        return self.unvec(tuple(grid(rng, -256, 256, 8) for _ in range(self.width)))

    def random_velocity(self, rng: random.Random):
        while True:
            v = tuple(grid(rng, -256, 256, 8) for _ in range(self.width))
            if any(v):
                return self.unvec(v)

    def configure(self, rng: random.Random) -> None:
        n = rng.choice([0, 1, 2, 2, 3, 3, 4, 5, 6])
        self.state = self.random_state(rng, n)
        self.sends = []
        state = dict(self.state)
        ticks = self.clock.ticks
        changes = {rng.randrange(1, ticks) for _ in range(rng.choice([0, 0, 1, 2, 3]))}
        mf = "M" + self.value_type[1:]
        for k in range(ticks):
            if k in changes:
                what = rng.choice(["closed", "normalizeVelocity", "keyVelocity", "all"])
                if what == "closed":
                    state["closed"] = not state["closed"]
                    self.sends.append(Send(k, "set_closed", "SFBool", state["closed"]))
                elif what == "normalizeVelocity":
                    state["normalizeVelocity"] = not state["normalizeVelocity"]
                    self.sends.append(Send(k, "set_normalizeVelocity", "SFBool",
                                           state["normalizeVelocity"]))
                elif what == "keyVelocity":
                    state["keyVelocity"] = self.random_velocities(rng, len(state["key"]))
                    self.sends.append(Send(k, "set_keyVelocity", mf, state["keyVelocity"]))
                else:
                    fresh = self.random_state(rng, rng.choice([0, 1, 2, 3, 4, 5]))
                    state.update(key=fresh["key"], keyValue=fresh["keyValue"],
                                 keyVelocity=fresh["keyVelocity"])
                    self.sends.append(Send(k, "set_key", "MFFloat", state["key"]))
                    self.sends.append(Send(k, "set_keyValue", mf, state["keyValue"]))
                    self.sends.append(Send(k, "set_keyVelocity", mf, state["keyVelocity"]))
                if rng.random() < 0.85:
                    continue
            if rng.random() < 0.6:
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       xm.f32(random_fraction(rng, state["key"]))))

    def random_velocities(self, rng: random.Random, n: int) -> list:
        size = rng.choice([0, 0, 0, n, n, 2, 2, 1, n + 1])
        return [self.random_velocity(rng) for _ in range(size)]

    def random_state(self, rng: random.Random, n: int) -> dict:
        key = [k / 16 for k in strict_keys(rng, n)]
        values = [self.random_value(rng) for _ in range(n)]
        if n >= 3 and rng.random() < 0.5:
            values[-1] = values[0]          # the end values a closed spline needs
        return {"key": key, "keyValue": values,
                "keyVelocity": self.random_velocities(rng, n),
                "closed": rng.random() < 0.5, "normalizeVelocity": rng.random() < 0.3}

    def xml(self, name: str) -> str:
        st, mf = self.state, "M" + self.value_type[1:]
        return (f'<{self.node} DEF="{name}" key="{encode("MFFloat", st["key"])}" '
                f'keyValue="{encode(mf, st["keyValue"])}" '
                f'keyVelocity="{encode(mf, st["keyVelocity"])}" '
                f'closed="{encode("SFBool", st["closed"])}" '
                f'normalizeVelocity="{encode("SFBool", st["normalizeVelocity"])}"/>')

    # ---- 19.2.4

    def evaluate(self, st: dict, t: float) -> tuple[Want, list[str]]:
        key = st["key"]
        v = [self.vec(x) for x in st["keyValue"]]
        given = [self.vec(x) for x in st["keyVelocity"]]
        n = len(key)
        used = ["segment"]
        biggest = max([abs(c) for x in v for c in x] + [1.0])

        def done(value, rules, scale=biggest):
            return exact(self.unvec(value), scale=scale, tol=5e-5), rules

        if t < key[0]:
            return done(v[0], ["clamp-low"])
        if t >= key[-1]:
            return done(v[-1], ["clamp-high"])

        # Which velocities the author gave.
        if len(given) == n:
            author = dict(enumerate(given))
        elif len(given) == 2:
            author = {0: given[0], n - 1: given[1]}
        else:
            author = {}
        if given:
            used.append("given-velocity")
        closed = st["closed"] and v[0] == v[-1] and not (0 in author and n - 1 in author)
        if st["closed"]:
            used.append("closed")

        d_tot = sum(xm.norm(xm.sub(v[i], v[i + 1])) for i in range(n - 1))

        def velocity(i: int):
            """T_i, and whether the author gave it."""
            if i in author:
                vel = author[i]
                if st["normalizeVelocity"]:
                    used.append("normalized-velocity")
                    vel = xm.scale(vel, d_tot / xm.norm(vel))
                return vel, True
            used.append("computed-velocity")
            if 0 < i < n - 1:
                return xm.scale(xm.sub(v[i + 1], v[i - 1]), 0.5), False
            if closed:      # v[-1] = v[N-2] and v[N] = v[1]
                return xm.scale(xm.sub(v[1], v[n - 2]), 0.5), False
            return tuple(0.0 for _ in range(self.width)), False

        def intervals(i: int) -> tuple[float, float]:
            """The key interval before key i and the one after it."""
            before = key[i] - key[i - 1] if i > 0 else key[n - 1] - key[n - 2]
            after = key[i + 1] - key[i] if i < n - 1 else key[1] - key[0]
            return before, after

        def t0(i: int):     # the tangent leaving key i
            vel, _ = velocity(i)
            if 0 < i < n - 1 or closed:
                before, after = intervals(i)
                return xm.scale(vel, 2 * before / (before + after))
            return vel

        def t1(i: int):     # the tangent arriving at key i
            vel, _ = velocity(i)
            if 0 < i < n - 1 or closed:
                before, after = intervals(i)
                return xm.scale(vel, 2 * after / (before + after))
            return vel

        i = max(j for j in range(n) if key[j] <= t)
        s = (t - key[i]) / (key[i + 1] - key[i])
        a, b = t0(i), t1(i + 1)
        h = (2 * s**3 - 3 * s**2 + 1, -2 * s**3 + 3 * s**2, s**3 - 2 * s**2 + s, s**3 - s**2)
        value = tuple(h[0] * v[i][c] + h[1] * v[i + 1][c] + h[2] * a[c] + h[3] * b[c]
                      for c in range(self.width))
        scale = max([biggest] + [abs(c) for c in a] + [abs(c) for c in b])
        return done(value, used, scale)

    def usable(self, st: dict) -> bool:
        """Whether 19.2.4 defines the result for this state."""
        if len(st["keyValue"]) != len(st["key"]):
            return False
        return not (st["normalizeVelocity"] and any(not any(self.vec(x)) for x in st["keyVelocity"]))

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        st = {k: (list(x) if isinstance(x, list) else x) for k, x in self.state.items()}
        first = st["keyValue"][0] if st["keyValue"] else self.initial_empty
        p.initial["value_changed"] = (exact(first, scale=64.0), "initial")
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in sorted(by_tick):
            fraction, changed = None, False
            for s in by_tick[k]:
                if s.field == "set_fraction":
                    fraction = s.value
                    continue
                name = s.field[4:]
                st[name] = list(s.value) if isinstance(s.value, list) else s.value
                changed = True
                p.store(k, name, exact(st[name], scale=64.0), "store")
            if fraction is None:
                continue
            if changed:
                p.emit(k, "value_changed", ANY, "same-time", OPEN)
            elif not st["key"]:
                p.emit(k, "value_changed", ANY, "no-keys", NEVER)
            elif not self.usable(st):
                p.emit(k, "value_changed", ANY, "uncounted", OPEN)
            else:
                want, rules = self.evaluate(st, fraction)
                for extra in dict.fromkeys(rules[1:]):
                    p.note(extra)
                p.emit(k, "value_changed", want, rules[0])
        return p


def spline(node: str, value_type: str, width: int, initial_empty):
    def wrap(cls):
        cls.node, cls.value_type, cls.width, cls.initial_empty = node, value_type, width, initial_empty
        mf = "M" + value_type[1:]
        cls.outputs = {"value_changed": value_type}
        cls.stored = {"value_changed": value_type, "key": "MFFloat", "keyValue": mf,
                      "keyVelocity": mf, "closed": "SFBool", "normalizeVelocity": "SFBool"}
        return cls
    return wrap


@spline("SplineScalarInterpolator", "SFFloat", 1, 0.0)
class SplineScalarInterpolator(SplineModel):
    pass


@spline("SplinePositionInterpolator", "SFVec3f", 3, (0.0, 0.0, 0.0))
class SplinePositionInterpolator(SplineModel):
    pass


@spline("SplinePositionInterpolator2D", "SFVec2f", 2, (0.0, 0.0))
class SplinePositionInterpolator2D(SplineModel):
    pass


# ------------------------------------------------------ 19.4.4 EaseInEaseOut


class EaseInEaseOut(Model):
    """19.4.4: the ten-step algorithm for modifiedFraction_changed."""

    node = "EaseInEaseOut"
    outputs = {"modifiedFraction_changed": "SFFloat"}
    stored = {"key": "MFFloat", "easeInEaseOut": "MFVec2f"}
    covers = ("set_fraction", "key", "easeInEaseOut", "modifiedFraction_changed")
    rules = {
        "ease-out": Rule("19.4.4", "Step 8: below the easeOut scope the result is (t / eOut) u^2."),
        "constant": Rule("19.4.4", "Step 9: between the scopes the result is t (2u - eOut)."),
        "ease-in": Rule("19.4.4", "Step 10: in the easeIn scope the result is 1 - t (1 - u)^2 / eIn."),
        "rescale": Rule("19.4.4", "Step 6: when eIn + eOut exceeds 1 both are divided by the sum."),
        "domain": Rule(
            "19.4.4", "The steps give the eased fraction within one key interval. The runtime "
            "maps it back onto that interval, key[i] + eased * (key[i+1] - key[i]), so the "
            "result is continuous at an interior key; the literal text sends the local value"
            " (finding INTERP-EASE-DOMAIN).",
            "reading"),
        "outside": Rule(
            "19.4.4", "The clause defines no result outside the key range or with fewer than "
            "two keys.", "open"),
        "store": KeyframeModel.rules["store"],
        "same-time": KeyframeModel.rules["same-time"],
    }

    def configure(self, rng: random.Random) -> None:
        n = rng.choice([0, 1, 2, 2, 2, 3, 4, 5])
        self.key = [k / 16 for k in strict_keys(rng, n)]
        self.ease = self.random_ease(rng, n)
        key = self.key
        ticks = self.clock.ticks
        rekey = {rng.randrange(1, ticks) for _ in range(rng.choice([0, 0, 1, 2]))}
        for k in range(ticks):
            if k in rekey:
                n2 = rng.choice([2, 3, 4])
                key = [x / 16 for x in strict_keys(rng, n2)]
                self.sends.append(Send(k, "set_key", "MFFloat", key))
                self.sends.append(Send(k, "set_easeInEaseOut", "MFVec2f", self.random_ease(rng, n2)))
                if rng.random() < 0.85:
                    continue
            if rng.random() < 0.6:
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       xm.f32(random_fraction(rng, key))))

    @staticmethod
    def random_ease(rng: random.Random, n: int) -> list:
        choices = [0, 0, 4, 8, 12, 16, rng.randint(0, 16), rng.randint(0, 16)]
        return [(rng.choice(choices) / 16, rng.choice(choices) / 16) for _ in range(n)]

    def xml(self, name: str) -> str:
        return (f'<EaseInEaseOut DEF="{name}" key="{encode("MFFloat", self.key)}" '
                f'easeInEaseOut="{encode("MFVec2f", self.ease)}"/>')

    @staticmethod
    def eased(u: float, e_out: float, e_in: float) -> tuple[float, list[str]]:
        rules = []
        total = e_in + e_out
        if total > 1.0:
            e_in, e_out = e_in / total, e_out / total
            rules.append("rescale")
        t = 1.0 / (2.0 - e_out - e_in)
        if u < e_out:
            return (t / e_out) * u * u, ["ease-out", *rules]
        if u <= 1.0 - e_in:
            return t * (2 * u - e_out), ["constant", *rules]
        return 1.0 - (t * (1.0 - u) ** 2) / e_in, ["ease-in", *rules]

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        key, ease = list(self.key), list(self.ease)
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        out = "modifiedFraction_changed"
        for k in sorted(by_tick):
            fraction, changed = None, False
            for s in by_tick[k]:
                if s.field == "set_key":
                    key, changed = list(s.value), True
                    p.store(k, "key", exact(key), "store")
                elif s.field == "set_easeInEaseOut":
                    ease, changed = list(s.value), True
                    p.store(k, "easeInEaseOut", exact(ease), "store")
                else:
                    fraction = s.value
            if fraction is None:
                continue
            n = len(key)
            if changed:
                p.emit(k, out, ANY, "same-time", OPEN)
            elif n < 2 or len(ease) != n or fraction < key[0] or fraction > key[-1]:
                p.emit(k, out, ANY, "outside", OPEN)
            else:
                i = min(max(j for j in range(n) if key[j] <= fraction), n - 2)
                span = key[i + 1] - key[i]
                u = (fraction - key[i]) / span
                value, rules = self.eased(u, ease[i][1], ease[i + 1][0])
                for extra in rules[1:]:
                    p.note(extra)
                if key[i] != 0.0 or span != 1.0:
                    p.note("domain")
                p.emit(k, out, exact(key[i] + value * span, tol=5e-5, scale=2.0), rules[0])
        return p


MODELS = [ScalarInterpolator, PositionInterpolator, PositionInterpolator2D,
          CoordinateInterpolator, CoordinateInterpolator2D, NormalInterpolator,
          OrientationInterpolator, SquadOrientationInterpolator, ColorInterpolator,
          SplineScalarInterpolator, SplinePositionInterpolator, SplinePositionInterpolator2D,
          EaseInEaseOut]

# Shared sampling, prediction bounds and frame clocks for the clause 37 models.
from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import (
    Want,
)

PHYSICS_CLOCKS = [(16, 0.0), (32, 0.0), (64, 0.0), (32, 1.0e9), (64, 86400.0)]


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

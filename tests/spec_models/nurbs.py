"""NURBS component (ISO/IEC 19775-1 clause 27), read from the clause.

27.2.3 defines order, control points, weights and knots. 27.4.7 makes
set_fraction the curve parameter in knot space, 27.4.5 sends the orientation of
the curve's tangent there, and 27.4.9 sends the surface point and the normal on
the ccw side of the quad order 27.3.2 gives.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass

from . import x3dmath as xm
from .framework import (
    ANY,
    MAY,
    MUST,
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

# ------------------------------------------------------------- B-splines
# m control points, degree p = order - 1, knots U[0 .. m + p]. The curve is
# defined on [U[p], U[m]] (the standard NURBS definition 27.2.3 refers to).


def knot_runs(knots: list[float]) -> list[tuple[int, int]]:
    """(start, length) of each run of equal consecutive knots."""
    runs = []
    i = 0
    while i < len(knots):
        j = i
        while j + 1 < len(knots) and knots[j + 1] == knots[i]:
            j += 1
        runs.append((i, j - i + 1))
        i = j + 1
    return runs


def knots_usable(knots: list[float], m: int, order: int) -> bool:
    """A knot vector 27.2.3 accepts: m + order non-decreasing values, no
    interior run longer than order - 1, end runs at most order, and a domain
    of positive length."""
    if len(knots) != m + order:
        return False
    if any(b < a for a, b in zip(knots, knots[1:])):
        return False
    for start, length in knot_runs(knots):
        touches_end = start == 0 or start + length == len(knots)
        if length > (order if touches_end else order - 1):
            return False
    return knots[order - 1] < knots[m]


def uniform_knots(m: int, order: int) -> list[list[float]]:
    """The uniform knot vectors 27.2.3 may mean when the knots are missing:
    the clamped one on [0, 1] and the unclamped one i / (m + order - 1)."""
    inner = m - order
    clamped = [0.0] * order + [(i + 1) / (inner + 1) for i in range(inner)] + [1.0] * order
    total = m + order
    unclamped = [i / (total - 1) for i in range(total)]
    return [clamped, unclamped]


def knot_candidates(knots: list[float], m: int, order: int) -> tuple[list[list[float]], bool] | None:
    """The knot vectors that may apply, and whether a default stood in.

    None when the authored vector has the right length but is not usable,
    which the clause leaves undefined."""
    if len(knots) == m + order:
        return ([list(knots)], False) if knots_usable(knots, m, order) else None
    return uniform_knots(m, order), True


def span(U: list[float], m: int, p: int, u: float, left: bool = False) -> int:
    """The knot span [U[i], U[i+1]) holding u, i in [p, m - 1]; with `left`,
    the span (U[i], U[i+1]] so a derivative is taken from below."""
    spans = [i for i in range(p, m) if U[i] < U[i + 1]]
    if left:
        for i in spans:
            if U[i] < u <= U[i + 1]:
                return i
        return spans[0]
    for i in spans:
        if U[i] <= u < U[i + 1]:
            return i
    return spans[-1]


def basis(U: list[float], p: int, s: int, u: float) -> tuple[list[float], list[float]]:
    """The m degree-p B-spline basis values at u and their derivatives, by the
    Cox-de Boor recursion seeded on span s."""
    count = len(U) - 1
    N = [1.0 if j == s else 0.0 for j in range(count)]
    lower = N
    for d in range(1, p + 1):
        lower = N
        N = []
        for j in range(count - d):
            value = 0.0
            den = U[j + d] - U[j]
            if den:
                value += (u - U[j]) / den * lower[j]
            den = U[j + d + 1] - U[j + 1]
            if den:
                value += (U[j + d + 1] - u) / den * lower[j + 1]
            N.append(value)
    dN = []
    for j in range(len(N)):
        value = 0.0
        den = U[j + p] - U[j]
        if den:
            value += p / den * lower[j]
        den = U[j + p + 1] - U[j + 1]
        if den:
            value -= p / den * lower[j + 1]
        dN.append(value)
    return N, dN


def clamp_to_domain(U: list[float], m: int, p: int, u: float) -> tuple[float, bool]:
    lo, hi = U[p], U[m]
    if u < lo:
        return lo, True
    if u > hi:
        return hi, True
    return u, False


def ulp32(x: float) -> float:
    """The spacing of float32 values at x."""
    return 2.0 ** (math.frexp(abs(x))[1] - 24) if x else 2.0 ** -149


def snap_to_knot(U: list[float], p: int, m: int, u: float) -> float:
    """u, or the knot of the domain it equals to within float32 precision.

    set_fraction is an SFFloat and the knots are doubles: a fraction can only
    name a knot that is not a float32 to within one float32 step."""
    for t in U[p:m + 1]:
        if abs(u - t) <= ulp32(t):
            return t
    return u


def curve_at(points, weights, U, order, u, left=False):
    """The point C(u) and the derivative C'(u) of the rational curve.

    controlPoint values are homogeneous: the point stored is the weight times
    the Euclidean point (finding NRB-4), so C = sum(N P) / sum(N w)."""
    m, p = len(points), order - 1
    N, dN = basis(U, p, span(U, m, p, u, left), u)
    A = [sum(N[i] * points[i][k] for i in range(m)) for k in range(3)]
    dA = [sum(dN[i] * points[i][k] for i in range(m)) for k in range(3)]
    W = sum(N[i] * weights[i] for i in range(m))
    dW = sum(dN[i] * weights[i] for i in range(m))
    C = tuple(a / W for a in A)
    dC = tuple((da - dW * c) / W for da, c in zip(dA, C))
    return C, dC


def surface_at(points, weights, U, V, uorder, vorder, nu, nv, u, v):
    """S(u, v) and its partial derivatives; P[i, j] = points[i + j * nu]."""
    pu, pv = uorder - 1, vorder - 1
    Nu, dNu = basis(U, pu, span(U, nu, pu, u), u)
    Nv, dNv = basis(V, pv, span(V, nv, pv, v), v)
    A = [0.0] * 3
    Au = [0.0] * 3
    Av = [0.0] * 3
    W = Wu = Wv = 0.0
    for j in range(nv):
        for i in range(nu):
            P = points[i + j * nu]
            w = weights[i + j * nu]
            b, bu, bv = Nu[i] * Nv[j], dNu[i] * Nv[j], Nu[i] * dNv[j]
            for k in range(3):
                A[k] += b * P[k]
                Au[k] += bu * P[k]
                Av[k] += bv * P[k]
            W += b * w
            Wu += bu * w
            Wv += bv * w
    S = tuple(a / W for a in A)
    Su = tuple((a - Wu * s) / W for a, s in zip(Au, S))
    Sv = tuple((a - Wv * s) / W for a, s in zip(Av, S))
    return S, Su, Sv


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def rotation_onto(axis, target):
    """The shortest-arc rotation that turns unit `axis` onto unit `target`."""
    c = max(-1.0, min(1.0, xm.dot(axis, target)))
    n = cross(axis, target)
    if xm.norm(n) < 1e-12:
        if c > 0:
            return (0.0, 0.0, 1.0, 0.0)
        other = (1.0, 0.0, 0.0) if abs(axis[0]) < 0.9 else (0.0, 1.0, 0.0)
        return (*xm.normalize(cross(axis, other)), math.pi)
    return (*xm.normalize(n), math.acos(c))


@dataclass(frozen=True)
class Turns(Want):
    """Rotations that turn `axis` onto the direction each allowed value turns
    it onto. The roll about that direction is not compared."""

    axis: tuple = (0.0, 0.0, 1.0)

    def accepts(self, ftype: str, actual) -> bool:
        if not self.values:
            return True
        got = xm.rotate(xm.quat(actual), self.axis)
        tol = max(self.tol * 20, 2e-4)
        return any(all(abs(a - b) <= tol for a, b in zip(got, xm.rotate(xm.quat(v), self.axis)))
                   for v in self.values)


# ----------------------------------------------------------- generators


def grid(rng: random.Random, lo: int, hi: int, step: int) -> float:
    return rng.randint(lo, hi) / step


def random_point(rng: random.Random):
    return tuple(grid(rng, -64, 64, 4) for _ in range(3))


WEIGHTS = [0.25, 0.5, 0.75, 1.0, 1.0, 1.5, 2.0, 3.0, 4.0]


def random_weights(rng: random.Random, m: int) -> list[float]:
    pick = rng.random()
    if pick < 0.35:
        return []
    if pick < 0.85:
        return [rng.choice(WEIGHTS) for _ in range(m)]
    if pick < 0.95:
        return [rng.choice(WEIGHTS) for _ in range(rng.randrange(1, m))] if m > 1 else []
    return [rng.choice(WEIGHTS) for _ in range(m + rng.randint(1, 2))]


def random_knots(rng: random.Random, m: int, order: int) -> list[float]:
    """A knot vector: clamped, unclamped, with interior repeats, missing, of
    the wrong length, or out of order."""
    pick = rng.random()
    total = m + order
    if pick < 0.18:
        return []
    if pick < 0.25:
        return sorted(grid(rng, 0, 32, 16) for _ in range(rng.choice([total - 1, total + 1, 2])))
    if pick < 0.28:
        knots = sorted(grid(rng, 0, 32, 16) for _ in range(total))
        knots[0], knots[-1] = knots[-1], knots[0]
        return knots
    start = grid(rng, -16, 16, 8)
    step = rng.choice([1 / 16, 1 / 8, 1 / 4, 1 / 2, 1.0])
    clamped = pick < 0.75
    inner = total - (2 * order if clamped else 0)
    values = []
    t = start
    while len(values) < inner:
        run = 1
        if rng.random() < 0.2:
            run = rng.randint(2, max(2, order - 1))
        run = min(run, inner - len(values), max(1, order - 1))
        t += step * rng.randint(1, 3)
        values += [t] * run
    if clamped:
        lo, hi = start, (values[-1] if values else start) + step * rng.randint(1, 3)
        return [lo] * order + values + [hi] * order
    return values


def domain_fraction(rng: random.Random, knots_list: list[list[float]], m: int, order: int) -> float:
    """A set_fraction: on a knot, at an end of the domain, inside it or past it."""
    U = rng.choice(knots_list) if knots_list else [0.0, 1.0]
    p = order - 1
    usable = len(U) > m > p
    lo, hi = (U[p], U[m]) if usable else (0.0, 1.0)
    pick = rng.random()
    if pick < 0.2:
        return xm.f32(rng.choice(U[p:m + 1] if usable else [lo, hi]))
    if pick < 0.3:
        return xm.f32(rng.choice([lo, hi]))
    if pick < 0.4:
        return xm.f32(lo - grid(rng, 1, 32, 16))
    if pick < 0.5:
        return xm.f32(hi + grid(rng, 1, 32, 16))
    if pick < 0.6:
        return grid(rng, -16, 48, 32)
    return xm.f32(lo + (hi - lo) * rng.randint(1, 63) / 64)


def random_order(rng: random.Random) -> int:
    return rng.choice([2, 2, 3, 3, 3, 4, 4, 4, 5, 1])


# ----------------------------------------------------- curve interpolators


CURVE_RULES = {
    "curve": Rule(
        "27.4.7", "A fraction inside the knot domain [knot[order-1], knot[n]] gives the point "
        "of the NURBS curve at that parameter."),
    "clamp": Rule(
        "27.4.7", "A fraction outside the knot domain gives the point at the nearer end of the "
        "domain, as 19.2.2 gives the end key value"
        " (finding NURBS-FRACTION-OUTSIDE-DOMAIN).", "reading"),
    "weights": Rule(
        "27.2.3", "controlPoint holds homogeneous coordinates, the weight times the point, so the "
        "curve is sum(N P) / sum(N w) (finding NRB-4).", "reading"),
    "unit-weights": Rule(
        "27.2.3", "No weights, or fewer weights than control points, give every control point "
        "weight 1."),
    "default-knots": Rule(
        "27.2.3", "A knot vector of the wrong length, or none, is replaced by a uniform vector: "
        "the clamped one on [0,1] or the unclamped one i/(n+order-1)"
        " (finding NURBS-DEFAULT-KNOTS).", "reading"),
    "order-limit": Rule(
        "27.2.3", "An order above 4 may be refused (no event); otherwise it gives the curve "
        "point.", "open"),
    "undefined": Rule(
        "27.2.3", "An order below 2, fewer control points than the order, a usable-length knot "
        "vector out of order or with longer repeats, or more weights than control points "
        "leave the output undefined.", "open"),
    "same-time": Rule(
        "4.4.8.3", "A fraction and a field change with one timestamp apply in either order.", "open"),
    "store": Rule("4.4.2.2", "An inputOutput field holds the value it last received."),
}


class CurveInterpolatorModel(Model):
    """The curve of 27.2.3 evaluated at set_fraction (27.4.5, 27.4.7)."""

    output = "value_changed"
    output_type = "SFVec3f"
    covers = ("set_fraction", "controlPoint", "knot", "order", "weight", "value_changed")

    def configure(self, rng: random.Random) -> None:
        self.order = random_order(rng)
        m = max(1, self.order + rng.choice([0, 0, 1, 1, 2, 3, 4, -1]))
        self.points = [random_point(rng) for _ in range(m)]
        if rng.random() < 0.08 and m > 2:              # a repeated control point
            i = rng.randrange(m - 1)
            self.points[i + 1] = self.points[i]
        self.weight = random_weights(rng, m)
        self.knot = random_knots(rng, m, max(2, self.order))
        self.double = rng.random() < 0.25
        order, knot, weight = self.order, self.knot, self.weight
        changes = {rng.randrange(1, self.clock.ticks) for _ in range(rng.choice([0, 0, 1, 2]))}
        for k in range(self.clock.ticks):
            if k in changes:
                what = rng.choice(["knot", "weight", "order"])
                if what == "knot":
                    knot = random_knots(rng, m, max(2, order))
                    self.sends.append(Send(k, "set_knot", "MFDouble", knot))
                elif what == "weight":
                    weight = random_weights(rng, m)
                    self.sends.append(Send(k, "set_weight", "MFDouble", weight))
                else:
                    order = rng.choice([2, 3, 4])
                    self.sends.append(Send(k, "set_order", "SFInt32", order))
                if rng.random() < 0.9:
                    continue
            if rng.random() < 0.6:
                found = knot_candidates(knot, m, max(2, order)) if order >= 2 else None
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       domain_fraction(rng, found[0] if found else [], m, order)))

    def xml(self, name: str) -> str:
        coord = "CoordinateDouble" if self.double else "Coordinate"
        attrs = f' order="{self.order}"'
        if self.knot:
            attrs += f' knot="{encode("MFDouble", self.knot)}"'
        if self.weight:
            attrs += f' weight="{encode("MFDouble", self.weight)}"'
        return (f'<{self.node} DEF="{name}"{attrs}><{coord} containerField="controlPoint" '
                f'point="{encode("MFVec3f", self.points)}"/></{self.node}>')

    def magnitude(self) -> float:
        return max(1.0, max(abs(c) for p in self.points for c in p))

    def evaluate(self, p: Prediction, k: int, order: int, knot, weight, fraction) -> None:
        raise NotImplementedError

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        order, knot, weight = self.order, list(self.knot), list(self.weight)
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in sorted(by_tick):
            fraction = None
            changed = False
            for s in by_tick[k]:
                if s.field == "set_fraction":
                    fraction = s.value
                    continue
                changed = True
                if s.field == "set_knot":
                    knot = list(s.value)
                    p.store(k, "knot", exact(knot), "store")
                elif s.field == "set_weight":
                    weight = list(s.value)
                    p.store(k, "weight", exact(weight), "store")
                else:
                    order = s.value
                    p.store(k, "order", exact(order), "store")
            if fraction is None:
                continue
            if changed:
                p.emit(k, self.output, ANY, "same-time", OPEN)
                continue
            self.evaluate(p, k, order, knot, weight, fraction)
        return p

    def setup(self, p: Prediction, k: int, order: int, knot, weight):
        """The knot vectors and weights that apply, or None when undefined."""
        m = len(self.points)
        if order < 2 or m < order or len(weight) > m:
            p.emit(k, self.output, ANY, "undefined", OPEN)
            return None
        found = knot_candidates(knot, m, order)
        if found is None:
            p.emit(k, self.output, ANY, "undefined", OPEN)
            return None
        vectors, defaulted = found
        if len(weight) < m:
            weights = [1.0] * m
            if weight:
                p.note("unit-weights")
        else:
            weights = list(weight)
        return vectors, defaulted, weights


class NurbsPositionInterpolator(CurveInterpolatorModel):
    node = "NurbsPositionInterpolator"
    outputs = {"value_changed": "SFVec3f"}
    stored = {"knot": "MFDouble", "weight": "MFDouble", "order": "SFInt32"}
    rules = dict(CURVE_RULES)

    def evaluate(self, p, k, order, knot, weight, fraction):
        found = self.setup(p, k, order, knot, weight)
        if found is None:
            return
        vectors, defaulted, weights = found
        m, deg = len(self.points), order - 1
        values = []
        clamped = False
        for U in vectors:
            u, out = clamp_to_domain(U, m, deg, fraction)
            clamped |= out
            values.append(curve_at(self.points, weights, U, order, u)[0])
        if any(w != 1.0 for w in weights):
            p.note("weights")
        if defaulted:
            p.note("default-knots")
        rule = "clamp" if clamped and not defaulted else "curve"
        if clamped and defaulted:
            p.note("clamp")
        want = one_of(*values, scale=self.magnitude(), tol=2e-5)
        p.emit(k, "value_changed", want, rule, MAY if order > 4 else MUST)


class NurbsOrientationInterpolator(CurveInterpolatorModel):
    node = "NurbsOrientationInterpolator"
    outputs = {"value_changed": "SFRotation"}
    stored = {"knot": "MFDouble", "weight": "MFDouble", "order": "SFInt32"}
    rules = {
        **CURVE_RULES,
        "curve": Rule(
            "27.4.5", "A fraction inside the knot domain gives the orientation of the curve's "
            "tangent there, pointing towards the last knot."),
        "tangent": Rule(
            "27.4.5", "The orientation of a tangent is a rotation that turns +Z onto it; the clause "
            "names neither the axis nor the roll about the tangent, which is not compared"
            " (finding NURBS-ORIENT-AXIS).",
            "reading"),
        "corner": Rule(
            "27.4.5", "Where the curve has no single tangent (a knot repeated order-1 times, or a "
            "vanishing derivative) the orientation is undefined.", "open"),
    }

    def evaluate(self, p, k, order, knot, weight, fraction):
        found = self.setup(p, k, order, knot, weight)
        if found is None:
            return
        vectors, defaulted, weights = found
        m, deg = len(self.points), order - 1
        values = []
        clamped = False
        scale = self.magnitude()
        for U in vectors:
            u, out = clamp_to_domain(U, m, deg, fraction)
            clamped |= out
            u = snap_to_knot(U, deg, m, u)
            sides = [curve_at(self.points, weights, U, order, u, left)[1] for left in (False, True)]
            if u == U[deg]:
                sides = sides[:1]       # the domain's start has only a right derivative
            elif u == U[m]:
                sides = sides[1:]       # and its end only a left one
            if any(xm.norm(d) < 1e-6 * scale for d in sides):
                p.emit(k, "value_changed", ANY, "corner", OPEN)
                return
            dirs = [xm.normalize(d) for d in sides]
            if len(dirs) == 2 and xm.dot(dirs[0], dirs[1]) < 1 - 1e-9:
                p.emit(k, "value_changed", ANY, "corner", OPEN)
                return
            values.append(rotation_onto((0.0, 0.0, 1.0), dirs[0]))
        if any(w != 1.0 for w in weights):
            p.note("weights")
        if defaulted:
            p.note("default-knots")
        if clamped:
            p.note("clamp")
        p.note("curve")
        want = Turns(tuple(values), 2e-5, 1.0)
        p.emit(k, "value_changed", want, "tangent", MAY if order > 4 else MUST)


# --------------------------------------------------- surface interpolator


class NurbsSurfaceInterpolator(Model):
    """27.4.9: the point and the ccw normal of the 27.3.2 surface at (u, v)."""

    node = "NurbsSurfaceInterpolator"
    outputs = {"position_changed": "SFVec3f", "normal_changed": "SFVec3f"}
    stored = {"weight": "MFDouble"}
    covers = ("set_fraction", "controlPoint", "weight", "uDimension", "vDimension", "uKnot",
              "vKnot", "uOrder", "vOrder", "position_changed", "normal_changed")
    rules = {
        "surface": Rule(
            "27.4.9", "A fraction inside both knot domains gives the point of the NURBS surface at "
            "(u, v), with P[i,j] = controlPoint[i + j * uDimension]."),
        "normal": Rule(
            "27.4.9", "normal_changed is the unit normal dS/du x dS/dv, the side from which the "
            "quad (u,v), (u-1,v), (u-1,v-1), (u,v-1) of 27.3.2 appears counter-clockwise."),
        "clamp": Rule(
            "27.4.9", "A fraction outside a knot domain is moved to the nearer end of that "
            "domain, as 19.2.2 gives the end key value"
            " (finding NURBS-FRACTION-OUTSIDE-DOMAIN).", "reading"),
        "weights": CURVE_RULES["weights"],
        "unit-weights": CURVE_RULES["unit-weights"],
        "default-knots": CURVE_RULES["default-knots"],
        "flat": Rule(
            "27.4.9", "Where dS/du x dS/dv vanishes the normal is undefined.", "open"),
        "undefined": Rule(
            "27.2.3", "uDimension x vDimension other than the number of control points, a "
            "dimension below its order, an order below 2, a usable-length knot vector out of "
            "order, or more weights than control points leave the outputs undefined.", "open"),
        "same-time": CURVE_RULES["same-time"],
        "store": CURVE_RULES["store"],
    }

    def configure(self, rng: random.Random) -> None:
        self.uorder = rng.choice([2, 2, 3, 3, 4, 1])
        self.vorder = rng.choice([2, 2, 3, 3, 4])
        self.nu = max(1, max(2, self.uorder) + rng.choice([0, 1, 1, 2, -1]))
        self.nv = max(1, self.vorder + rng.choice([0, 1, 1, 2]))
        count = self.nu * self.nv
        if rng.random() < 0.06:
            count += rng.choice([-1, 1])
        self.points = []
        for j in range(self.nv):
            for i in range(self.nu):
                base = (i * 2.0, j * 2.0, 0.0)
                self.points.append((base[0] + grid(rng, -4, 4, 4), base[1] + grid(rng, -4, 4, 4),
                                    grid(rng, -16, 16, 4)))
        self.points = (self.points + [random_point(rng) for _ in range(2)])[:max(1, count)]
        self.weight = random_weights(rng, len(self.points))
        self.uknot = random_knots(rng, self.nu, max(2, self.uorder))
        self.vknot = random_knots(rng, self.nv, self.vorder)
        self.dims_written = rng.random() < 0.97
        weight = self.weight
        changes = {rng.randrange(1, self.clock.ticks) for _ in range(rng.choice([0, 0, 1]))}
        for k in range(self.clock.ticks):
            if k in changes:
                weight = random_weights(rng, len(self.points))
                self.sends.append(Send(k, "set_weight", "MFDouble", weight))
                if rng.random() < 0.9:
                    continue
            if rng.random() < 0.6:
                uk = knot_candidates(self.uknot, self.nu, max(2, self.uorder))
                vk = knot_candidates(self.vknot, self.nv, self.vorder)
                u = domain_fraction(rng, uk[0] if uk else [], self.nu, max(2, self.uorder))
                v = domain_fraction(rng, vk[0] if vk else [], self.nv, self.vorder)
                self.sends.append(Send(k, "set_fraction", "SFVec2f", (u, v)))

    def xml(self, name: str) -> str:
        attrs = f' uOrder="{self.uorder}" vOrder="{self.vorder}"'
        if self.dims_written:
            attrs += f' uDimension="{self.nu}" vDimension="{self.nv}"'
        if self.uknot:
            attrs += f' uKnot="{encode("MFDouble", self.uknot)}"'
        if self.vknot:
            attrs += f' vKnot="{encode("MFDouble", self.vknot)}"'
        if self.weight:
            attrs += f' weight="{encode("MFDouble", self.weight)}"'
        return (f'<{self.node} DEF="{name}"{attrs}><Coordinate containerField="controlPoint" '
                f'point="{encode("MFVec3f", self.points)}"/></{self.node}>')

    def magnitude(self) -> float:
        return max(1.0, max(abs(c) for p in self.points for c in p))

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        weight = list(self.weight)
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in sorted(by_tick):
            fraction = None
            changed = False
            for s in by_tick[k]:
                if s.field == "set_fraction":
                    fraction = s.value
                else:
                    changed = True
                    weight = list(s.value)
                    p.store(k, "weight", exact(weight), "store")
            if fraction is None:
                continue
            if changed:
                for out in self.outputs:
                    p.emit(k, out, ANY, "same-time", OPEN)
                continue
            self.evaluate(p, k, weight, fraction)
        return p

    def evaluate(self, p: Prediction, k: int, weight, fraction) -> None:
        nu, nv = (self.nu, self.nv) if self.dims_written else (0, 0)
        m = len(self.points)
        uk = knot_candidates(self.uknot, nu, self.uorder) if self.uorder >= 2 else None
        vk = knot_candidates(self.vknot, nv, self.vorder)
        if (nu * nv != m or nu < self.uorder or nv < self.vorder or self.uorder < 2
                or len(weight) > m or uk is None or vk is None):
            for out in self.outputs:
                p.emit(k, out, ANY, "undefined", OPEN)
            return
        weights = list(weight) if len(weight) == m else [1.0] * m
        positions, normals = [], []
        clamped = False
        scale = self.magnitude()
        flat = False
        for U in uk[0]:
            for V in vk[0]:
                u, out_u = clamp_to_domain(U, nu, self.uorder - 1, fraction[0])
                v, out_v = clamp_to_domain(V, nv, self.vorder - 1, fraction[1])
                clamped |= out_u or out_v
                S, Su, Sv = surface_at(self.points, weights, U, V, self.uorder, self.vorder,
                                       nu, nv, u, v)
                positions.append(S)
                n = cross(Su, Sv)
                if xm.norm(n) < 1e-6 * scale * scale or self.kinked(U, self.uorder, u) \
                        or self.kinked(V, self.vorder, v):
                    flat = True
                else:
                    normals.append(xm.normalize(n))
        notes = []
        if any(w != 1.0 for w in weights):
            notes.append("weights")
        if weight and len(weight) < m:
            notes.append("unit-weights")
        if uk[1] or vk[1]:
            notes.append("default-knots")
        for out, values, rule, tol, sc in (("position_changed", positions, "surface", 2e-5, scale),
                                           ("normal_changed", normals, "normal", 1e-4, 1.0)):
            if out == "normal_changed" and flat:
                p.emit(k, out, ANY, "flat", OPEN)
                continue
            for note in notes:
                p.note(note)
            if clamped:
                p.note("clamp")
            if out == "normal_changed":
                p.note("surface")
            p.emit(k, out, one_of(*values, scale=sc, tol=tol), rule)

    @staticmethod
    def kinked(U: list[float], order: int, u: float) -> bool:
        """Whether u sits on an interior knot where the surface is only C0."""
        runs = [(U[s], n) for s, n in knot_runs(U)]
        return any(value == u and n >= order - 1 and 0 < U.index(value) and
                   U.index(value) + n < len(U) for value, n in runs)


MODELS = [NurbsPositionInterpolator, NurbsOrientationInterpolator, NurbsSurfaceInterpolator]

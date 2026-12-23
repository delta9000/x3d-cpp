"""Closed NURBS curves and surfaces (ISO/IEC 19775-1 clause 27).

NurbsClosedCurve draws one spline round the Z axis and NurbsClosedSurface a tube or
collar of such splines. The last control point repeats the first, or the first
order-1 points are repeated, or the ends differ; the knots are periodic, clamped or
missing; and the closed flags are TRUE or FALSE. The control points go once round
the axis, so the angle of an observed point gives its parameter."""

from __future__ import annotations

import math
import random
from functools import cache

from . import x3dmath as xm
from .framework import Rule, encode, exact, one_of
from .geometry import CurvePart, MeshModel, MeshPrediction, SurfacePart
from .nurbs import cross, curve_at, grid

EPS = 4e-5
SAMPLES = 32

RULES = {
    "closed": Rule("27.4.3", "With closed TRUE, equal first and last control points and a periodic "
                   "knot vector the spline runs on past the last point to the first ones, so that "
                   "it meets itself with the smoothness it has inside.", "reading"),
    "closed-default": Rule("27.4.3", "A closed spline without knots takes a uniform periodic knot "
                           "vector, the default 27.2.3 names.", "reading"),
    "repeated": Rule("27.4.3", "A spline that repeats its first order-1 control points at the end, "
                     "on a periodic knot vector, meets itself whatever closed says."),
    "not-asked": Rule("27.4.3", "With closed FALSE a spline is drawn over its own knots alone, even "
                      "if its first and last control points are equal."),
    "ends-differ": Rule("27.4.3", "The closed flag is ignored when the first and last control "
                        "points differ."),
    "seam-weight": Rule("27.4.3", "The closed flag of a curve is ignored when a weight other than 1 "
                        "lies within order-1 control points of the seam, and only then."),
    "clamped": Rule("27.4.3", "Closing smoothly needs a periodic knot vector: on a clamped one the "
                    "spline is drawn over its own knots.", "reading"),
}


class Ring:
    """A spline once round the Z axis, and the parameter of a point on it."""

    KINDS = ("closed", "closed", "closed-default", "repeated", "not-asked", "ends-differ",
             "seam-weight", "clamped")

    def __init__(self, rng: random.Random, curve: bool):
        kinds = self.KINDS if curve else tuple(k for k in self.KINDS if k != "seam-weight")
        self.kind = rng.choice(kinds)
        self.order = rng.choice((2, 3, 4) if curve else (3, 4))
        p = self.order - 1
        inner = rng.random() < 0.4 and curve
        count = rng.randint(max(4, p), 7) + (p if self.kind == "seam-weight" or inner else 0)
        self.flag = self.kind != "not-asked" and (self.kind != "repeated" or rng.random() < 0.5)
        points = []
        for i in range(count):
            angle = 2 * math.pi * i / count
            r = grid(rng, 6, 10, 4)
            points.append((r * math.cos(angle), r * math.sin(angle), grid(rng, -4, 4, 8)))
        points = [tuple(xm.f32(c) for c in q) for q in points]
        steps = [rng.choice((0.5, 1.0, 1.0, 1.5)) for _ in range(count)]
        if self.kind == "closed-default":
            steps = [1.0] * count
        # The knots of the endless spline: a step pattern repeated every `count`.
        endless = [grid(rng, -4, 4, 2)]
        for i in range(2 * count + 2 * p):
            endless.append(endless[-1] + steps[i % count])
        self.weights = []
        if self.kind == "repeated":
            self.points = points + points[:p]
        elif self.kind == "ends-differ":
            self.points = points
        else:
            self.points = points + points[:1]
        n = len(self.points)
        self.knots = endless[:n + self.order]
        # What the spline is evaluated on, after the clause's rules.
        self.full, self.full_knots, self.full_weights = self.points, self.knots, [1.0] * n
        if curve and (self.kind == "seam-weight" or (inner and self.kind == "closed")):
            self.weights = [1.0] * n
            near = [*range(p), *range(n - p, n)]
            if self.kind == "seam-weight":
                self.weights[rng.choice(near)] = rng.choice((0.5, 2.0))
            else:
                # The points beside those near the seam may have any weight.
                self.weights[p] = rng.choice((0.5, 2.0))
                self.weights[n - p - 1] = rng.choice((0.5, 1.0, 2.0))
            self.points = [tuple(xm.f32(c * w) for c in q) for q, w in zip(self.points, self.weights)]
            self.full, self.full_weights = self.points, self.weights
        if self.kind.startswith("closed"):
            more = p - 1
            self.full = [*self.points, *self.points[1:1 + more]]
            self.full_weights = [*self.full_weights, *self.full_weights[1:1 + more]]
            self.full_knots = endless[:n + self.order + more]
            if self.kind == "closed-default":
                self.knots = []
        elif self.kind == "clamped":
            inside = [(i + 1) / (n - p) for i in range(n - self.order)]
            self.knots = self.full_knots = [0.0] * self.order + inside + [1.0] * self.order
        # Whether the drawn spline ends where it starts, and does so smoothly.
        self.joined = self.kind in ("closed", "closed-default", "repeated", "clamped") or (
            self.order == 2 and self.kind != "ends-differ")
        self.smooth = self.joined and self.kind != "clamped" and self.order > 2
        self.lo, self.hi = self.full_knots[p], self.full_knots[len(self.full)]
        self.table = []
        turn = 0.0
        for i in range(SAMPLES + 1):
            q = self.at(i / SAMPLES)[0]
            a = math.atan2(q[1], q[0])
            if self.table:
                turn += (a - self.table[-1] + math.pi) % (2 * math.pi) - math.pi
                a = self.table[0] + turn
            self.table.append(a)

    def at(self, t):
        """The point and its derivative at the fraction t of the drawn knot domain."""
        u = self.lo + (self.hi - self.lo) * min(1.0, max(0.0, t))
        point, slope = curve_at(self.full, self.full_weights, self.full_knots, self.order, u)
        return point, xm.scale(slope, self.hi - self.lo)

    def fraction(self, q):
        """The fraction of the domain at which the spline passes over q's x and y, or None."""
        angle = math.atan2(q[1], q[0])
        start, end = self.table[0], self.table[-1]
        best = None
        for turn in (-1, 0, 1):
            a = angle + 2 * math.pi * turn
            if not start - 1e-4 <= a <= end + 1e-4:
                continue
            i = next((i for i, b in enumerate(self.table[1:]) if a <= b), SAMPLES - 1)
            lo, hi = i / SAMPLES, (i + 1) / SAMPLES
            t = (lo + hi) / 2
            for _ in range(20):         # Newton's method, kept inside the step by bisection
                here, slope = self.at(t)
                off = (math.atan2(here[1], here[0]) - a + math.pi) % (2 * math.pi) - math.pi
                if abs(off) < 1e-9:
                    break
                lo, hi = (t, hi) if off < 0 else (lo, t)
                rate = (here[0] * slope[1] - here[1] * slope[0]) / xm.dot(here[:2], here[:2])
                t = t - off / rate if rate else lo
                if not lo <= t <= hi:
                    t = (lo + hi) / 2
            miss = xm.norm(xm.sub(self.at(t)[0][:2], q[:2]))
            if miss <= EPS and (best is None or miss < best[0] - EPS / 4):
                best = miss, t
        return best and best[1]

    def round(self, t):
        return 0.0 if self.joined and t > 1 - 1e-5 else t


class NurbsClosedCurve(MeshModel):
    node = "NurbsCurve"
    further = True
    covers = ("closed", "controlPoint", "knot", "weight", "order")
    rules = RULES
    position_tol = EPS
    texture = False

    def configure(self, rng: random.Random):
        self.ring = Ring(rng, True)
        self.steps = rng.choice((0, 9, 24, -3))

    def geometry_xml(self):
        r = self.ring
        attrs = f' order="{r.order}" closed="{encode("SFBool", r.flag)}" tessellation="{self.steps}"'
        if r.knots:
            attrs += f' knot="{encode("MFDouble", r.knots)}"'
        if r.weights:
            attrs += f' weight="{encode("MFDouble", r.weights)}"'
        return (f'<NurbsCurve{attrs}><Coordinate containerField="controlPoint" '
                f'point="{encode("MFVec3f", r.points)}"/></NurbsCurve>')

    def predict(self):
        r = self.ring

        @cache
        def param(q):
            t = r.fraction(q)
            if t is None or abs(r.at(t)[0][2] - q[2]) > EPS:
                return None
            return r.round(t)

        rule = "seam-weight" if r.weights and r.kind == "closed" else r.kind
        return MeshPrediction(topology="LINES", extra_rule=rule,
                              curve=CurvePart("closed curve", rule, param, r.joined))


class NurbsClosedSurface(MeshModel):
    """A ring swept along Z by a linear second direction, in either of U and V."""

    node = "NurbsPatchSurface"
    further = True
    covers = ("uClosed", "vClosed", "controlPoint", "uKnot", "vKnot", "uOrder", "vOrder",
              "uDimension", "vDimension")
    rules = {**{k: Rule("27.3.2", r.text, r.kind) for k, r in RULES.items() if k != "seam-weight"},
             "seam-normal": Rule("27.3.2", "A direction that closes smoothly has one normal at the "
                                 "seam, that of the surface there.", "reading"),
             "normal": Rule("27.3.2", "Away from the seam the normal is that of the surface.",
                            "reading"),
             "open-seam": Rule("27.3.2", "The normals where the edges of a surface touch without a "
                               "smooth closing are not stated.", "open")}
    position_tol = EPS

    def configure(self, rng: random.Random):
        self.ring = Ring(rng, False)
        self.round_v = rng.random() < 0.5
        self.height = grid(rng, 12, 24, 4)
        self.steps = rng.choice((0, 9, -2))

    def geometry_xml(self):
        r = self.ring
        n = len(r.points)
        rows = [r.points, [xm.add(q, (0.0, 0.0, self.height)) for q in r.points]]
        if self.round_v:
            points = [rows[i][j] for j in range(n) for i in range(2)]
            around, across = "v", "u"
        else:
            points = [q for row in rows for q in row]
            around, across = "u", "v"
        attrs = (f' {around}Order="{r.order}" {around}Dimension="{n}" {around}Tessellation="{self.steps}"'
                 f' {around}Closed="{encode("SFBool", r.flag)}"'
                 f' {across}Order="2" {across}Dimension="2" {across}Tessellation="2" {across}Knot="0 0 1 1"')
        if r.knots:
            attrs += f' {around}Knot="{encode("MFDouble", r.knots)}"'
        return (f'<NurbsPatchSurface solid="false"{attrs}><Coordinate containerField="controlPoint" '
                f'point="{encode("MFVec3f", points)}"/></NurbsPatchSurface>')

    def predict(self):
        r = self.ring

        @cache
        def around(x, y):
            t = r.fraction((x, y))
            return None if t is None else (t, r.at(t))

        @cache
        def param(q):
            # The rows differ by a shift along Z, so x and y alone fix the angle.
            found = around(*q[:2])
            if found is None:
                return None
            t, (point, _) = found
            v = (q[2] - point[2]) / self.height
            return (t, v) if -EPS <= v <= 1 + EPS else None

        def rim(a, b):
            (ta, va), (tb, vb) = param(a), param(b)
            if any(abs(va - side) < EPS and abs(vb - side) < EPS for side in (0, 1)):
                return True
            if r.joined:
                return False
            return any(abs(ta - side) < 1e-4 and abs(tb - side) < 1e-4 for side in (0, 1))

        @cache
        def normal(t):
            slope = r.at(t)[1]
            n = xm.normalize(cross(slope, (0.0, 0.0, 1.0)))
            return xm.scale(n, -1.0) if self.round_v else n

        def outward(q):
            # The plan view of a chord triangle faces away from the axis, or towards it.
            n = xm.normalize((q[0], q[1], 0.0))
            return xm.scale(n, -1.0) if self.round_v else n

        def values(q):
            t, _ = param(q)
            if r.joined and min(t, 1 - t) < 1e-4:
                if not r.smooth:
                    return {"normal": None}
                return {"normal": (one_of(normal(0.0), normal(1.0), tol=3e-4), "seam-normal", (r.kind,))}
            return {"normal": (exact(normal(t), atol=3e-4), "normal", ())}

        part = SurfacePart("ring", r.kind, lambda q: param(q) is not None, rim, outward, values,
                           ("normal", *(("seam-normal",) if r.smooth else ())))
        return MeshPrediction(extra_rule=r.kind, surface=[part])


MODELS = [NurbsClosedCurve, NurbsClosedSurface]

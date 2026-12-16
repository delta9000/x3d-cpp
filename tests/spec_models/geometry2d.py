"""Geometry2D component (ISO/IEC 19775-1 clause 14), read from the clause.

14.2.1 puts every node in the z = 0 plane with its front face toward +Z. Arcs
and circles are drawn as line segments and discs as triangles whose number the
clause leaves to the browser, so those are checked against the curve or the
region (geometry.CurvePart, SurfacePart); straight-sided nodes are matched
primitive by primitive.
"""

from __future__ import annotations

import math
import random

from .framework import MAY, MUST, Rule, encode, exact, one_of
from .geometry import Check, Corner, CurvePart, MeshModel, MeshPrediction, Primitive, SurfacePart

TAU = 2 * math.pi
UP = (0.0, 0.0, 1.0)
SIZES = [0.5, 1.0, 1.5, 2.0, 3.0]
# Angles on a grid of pi/8 within [-2pi, 2pi], as SFFloat text.
ANGLES = [k * math.pi / 8 for k in range(-16, 17)]

COMMON = {
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "no-color": Rule("14.2.1", "Geometry2D nodes have no color field, so the mesh carries no "
                     "colours."),
    "front-normal": Rule(
        "14.2.1", "A face's normal is +Z: its front face is the one on the positive side of "
        "z = 0.", "reading"),
    "unlit": Rule(
        "11.4.10", "Lines and points carry no normals and are drawn unlit, as for LineSet and "
        "PointSet."),
    "undefined": Rule("14.3", "Values outside a field's range leave the result undefined.",
                      "open"),
}


def _rules(names: tuple[str, ...], **extra: Rule) -> dict[str, Rule]:
    rules = {name: COMMON[name] for name in names}
    rules.update(extra)
    return rules


def _f(x: float) -> str:
    return repr(float(x))


def _start(p: MeshPrediction, solid: bool | None, lines: bool) -> None:
    p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
    if solid is not None:
        p.checks.append(Check("solid", "SFBool", exact(solid), "solid"))
    if lines:
        p.checks.append(Check("normals", "MFVec3f", None, "unlit"))


def _sweep(start: float, end: float) -> float:
    """The counter-clockwise turn from start to end, in (0, 2pi)."""
    d = (end - start) % TAU
    return TAU if d < 1e-6 or TAU - d < 1e-6 else d


def _arc_param(radius: float, start: float, sweep: float, tol: float):
    """Place along the arc from start, counter-clockwise by sweep, of a point on it."""
    def param(q):
        if abs(q[2]) > tol or abs(math.hypot(q[0], q[1]) - radius) > tol:
            return None
        phi = (math.atan2(q[1], q[0]) - start) % TAU
        eps = tol / radius
        if TAU - phi < eps:
            phi = 0.0 if sweep < TAU else phi
        if sweep >= TAU:
            return phi / TAU if TAU - phi >= eps else 0.0
        if phi > sweep + eps:
            return None
        return min(phi / sweep, 1.0)
    return param


def _disc_texcoord(radius: float):
    return lambda q: (exact((q[0] / (2 * radius) + 0.5, q[1] / (2 * radius) + 0.5), tol=1e-4),
                      "face-texcoord", ())


def _face_values(texcoord):
    return lambda q: {"normal": (exact(UP, tol=1e-4), "front-normal", ()),
                      "texcoord": texcoord(q)}


def _plane_part(name, rule, inside, rim, texcoord, tol):
    return SurfacePart(
        name, rule,
        on=lambda q: abs(q[2]) <= tol and inside(q),
        rim=rim, outward=lambda q: UP,
        values=_face_values(texcoord), value_rules=("front-normal", "face-texcoord"))


# ------------------------------------------------------------ Arc2D, Circle2D

ARC_RULES = _rules(
    ("no-color", "unlit"),
    arc=Rule(
        "14.3.1", "The segments join points of the circle of radius `radius` about the origin "
        "in order from startAngle counter-clockwise to endAngle, both ends included; equal "
        "angles give the whole circle."),
    **{"arc-full": Rule(
        "14.3.1", "Angles 2pi or more apart give the whole circle, as 14.3.2 says for "
        "ArcClose2D (finding G2D-ARC-FULL-TURN).", "reading"),
       "undefined": Rule("14.3.1", "A radius of zero or less is an error.", "open")})


class Arc2D(MeshModel):
    node = "Arc2D"
    rules = ARC_RULES
    covers = ("radius", "startAngle", "endAngle")
    texture = False

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(SIZES) if rng.random() > 0.03 else 0.0
        self.start = rng.choice(ANGLES)
        self.end = self.start if rng.random() < 0.15 else rng.choice(ANGLES)
        self.defaults = rng.random() < 0.08
        if self.defaults:
            self.radius, self.start, self.end = 1.0, 0.0, math.pi / 2
        self.position_tol = 1e-4 * max(1.0, self.radius)

    def geometry_xml(self) -> str:
        if self.defaults:
            return "<Arc2D/>"
        return (f'<Arc2D radius="{_f(self.radius)}" startAngle="{_f(self.start)}"'
                f' endAngle="{_f(self.end)}"/>')

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="LINES", extra_rule="arc")
        diff = abs(self.end - self.start)
        if self.radius <= 0:
            p.open_rule = "undefined"
            return p
        _start(p, None, True)
        beyond = diff >= TAU - 1e-6
        sweep = TAU if diff < 1e-6 or beyond else _sweep(self.start, self.end)
        rule = "arc-full" if beyond else "arc"
        p.extra_rule = rule
        p.curve = CurvePart("arc", rule, _arc_param(self.radius, self.start, sweep,
                                                    self.position_tol), sweep >= TAU)
        return p


CIRCLE_RULES = _rules(
    ("no-color", "unlit"),
    circle=Rule("14.3.3", "The segments join points of the circle of radius `radius` about "
                "the origin in order round it, closing the loop."),
    undefined=Rule("14.3.3", "A radius of zero or less is an error.", "open"))


class Circle2D(MeshModel):
    node = "Circle2D"
    rules = CIRCLE_RULES
    covers = ("radius",)
    texture = False

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(SIZES) if rng.random() > 0.03 else 0.0
        self.position_tol = 1e-4 * max(1.0, self.radius)

    def geometry_xml(self) -> str:
        return f'<Circle2D radius="{_f(self.radius)}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="LINES", extra_rule="circle")
        if self.radius <= 0:
            p.open_rule = "undefined"
            return p
        _start(p, None, True)
        p.curve = CurvePart("circle", "circle",
                            _arc_param(self.radius, 0.0, TAU, self.position_tol), True)
        return p


# ----------------------------------------------------------- Disk2D, ArcClose2D

DISK_RULES = _rules(("no-color", "unlit", "solid", "front-normal"), **{
    "disk": Rule(
        "14.3.4", "The triangles on the ring between innerRadius and outerRadius cover it "
        "once, facing +Z; innerRadius 0 fills the disc."),
    "ring-line": Rule(
        "14.3.4", "innerRadius equal to outerRadius draws the circle of that radius as lines."),
    "face-texcoord": Rule(
        "14.3.4", "A vertex has the point of the texture square under it: the image fills the "
        "square round the outer circle, upright seen from +Z"
        " (finding G2D-ARC-TEXTURE-BOX).", "reading"),
})
DISK_RULES["undefined"] = Rule(
    "14.3.4", "outerRadius of zero or less, or innerRadius below zero or above outerRadius, "
    "is an error.", "open")


class Disk2D(MeshModel):
    node = "Disk2D"
    rules = DISK_RULES
    covers = ("innerRadius", "outerRadius", "solid")

    def configure(self, rng: random.Random) -> None:
        self.outer = rng.choice(SIZES) if rng.random() > 0.03 else 0.0
        pick = rng.random()
        self.inner = (0.0 if pick < 0.4 else self.outer if pick < 0.55
                      else self.outer * rng.choice([0.25, 0.5, 0.75]) if pick < 0.97
                      else self.outer + 0.5)
        self.solid = rng.random() < 0.3
        self.position_tol = 1e-4 * max(1.0, self.outer)

    def geometry_xml(self) -> str:
        return (f'<Disk2D innerRadius="{_f(self.inner)}" outerRadius="{_f(self.outer)}"'
                f' solid="{str(self.solid).lower()}"/>')

    def predict(self) -> MeshPrediction:
        if self.outer <= 0 or self.inner < 0 or self.inner > self.outer:
            p = MeshPrediction()
            p.open_rule = "undefined"
            return p
        tol, r0, r1 = self.position_tol, self.inner, self.outer
        if r0 == r1:
            p = MeshPrediction(topology="LINES", extra_rule="ring-line")
            _start(p, None, True)
            p.curve = CurvePart("circle", "ring-line", _arc_param(r1, 0.0, TAU, tol), True)
            return p
        p = MeshPrediction(topology="TRIANGLES", extra_rule="disk")
        _start(p, self.solid, False)

        def on_circle(q, r):
            return abs(math.hypot(q[0], q[1]) - r) < tol

        p.surface.append(_plane_part(
            "disk", "disk",
            inside=lambda q: r0 - tol <= math.hypot(q[0], q[1]) <= r1 + tol,
            rim=lambda a, b: (on_circle(a, r1) and on_circle(b, r1)) or
                             (r0 > 0 and on_circle(a, r0) and on_circle(b, r0)),
            texcoord=_disc_texcoord(r1), tol=tol))
        return p


ARC_CLOSE_RULES = _rules(("no-color", "solid", "front-normal"), **{
    "pie": Rule(
        "14.3.2", "closureType PIE: the triangles on the wedge from startAngle counter-"
        "clockwise to endAngle, closed by the two radii, cover it once facing +Z."),
    "chord": Rule(
        "14.3.2", "closureType CHORD: the triangles on the part of the disc between the arc and "
        "the chord joining its ends cover it once facing +Z."),
    "full": Rule(
        "14.3.2", "Equal angles, or angles 2pi or more apart, give the whole disc, whatever "
        "closureType says."),
    "face-texcoord": Rule(
        "14.3.2", "The image lies upright seen from +Z, filling the square round the whole "
        "circle or stretched to the shape's bounding box"
        " (finding G2D-ARC-TEXTURE-BOX).", "reading"),
})
ARC_CLOSE_RULES["undefined"] = Rule("14.3.2", "A radius of zero or less is an error.", "open")


class ArcClose2D(MeshModel):
    node = "ArcClose2D"
    rules = ARC_CLOSE_RULES
    covers = ("radius", "startAngle", "endAngle", "closureType", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(SIZES) if rng.random() > 0.03 else 0.0
        self.start = rng.choice(ANGLES)
        self.end = self.start if rng.random() < 0.1 else rng.choice(ANGLES)
        self.closure = rng.choice(["PIE", "CHORD"])
        self.default_closure = self.closure == "PIE" and rng.random() < 0.3
        self.solid = rng.random() < 0.3
        self.position_tol = 1e-4 * max(1.0, self.radius)

    def geometry_xml(self) -> str:
        closure = "" if self.default_closure else f' closureType="{self.closure}"'
        return (f'<ArcClose2D radius="{_f(self.radius)}" startAngle="{_f(self.start)}"'
                f' endAngle="{_f(self.end)}"{closure} solid="{str(self.solid).lower()}"/>')

    def predict(self) -> MeshPrediction:
        if self.radius <= 0:
            p = MeshPrediction()
            p.open_rule = "undefined"
            return p
        R, tol = self.radius, self.position_tol
        diff = abs(self.end - self.start)
        full = diff < 1e-6 or diff >= TAU - 1e-6
        rule = "full" if full else self.closure.lower()
        p = MeshPrediction(topology="TRIANGLES", extra_rule=rule)
        _start(p, self.solid, False)

        def on_circle(q):
            return abs(math.hypot(q[0], q[1]) - R) < tol

        if full:
            inside = lambda q: math.hypot(q[0], q[1]) <= R + tol
            rim = lambda a, b: on_circle(a) and on_circle(b)
        else:
            sweep = _sweep(self.start, self.end)
            on_arc = _arc_param(R, self.start, sweep, tol)
            s, e = self.start, self.start + sweep
            A = (R * math.cos(s), R * math.sin(s))
            B = (R * math.cos(e), R * math.sin(e))
            if self.closure == "PIE":
                def inside(q):
                    r = math.hypot(q[0], q[1])
                    if r > R + tol:
                        return False
                    if r < tol:
                        return True
                    phi = (math.atan2(q[1], q[0]) - s) % TAU
                    eps = tol / r
                    return phi <= sweep + eps or TAU - phi <= eps

                def on_ray(q, end):
                    # on the segment from the centre to `end`
                    cross = end[0] * q[1] - end[1] * q[0]
                    dot = end[0] * q[0] + end[1] * q[1]
                    return abs(cross) / R < tol and -tol * R <= dot <= R * R + tol * R

                rim = lambda a, b: ((on_arc(a) is not None and on_arc(b) is not None) or
                                    (on_ray(a, A) and on_ray(b, A)) or
                                    (on_ray(a, B) and on_ray(b, B)))
            else:
                mid = (R * math.cos(s + sweep / 2), R * math.sin(s + sweep / 2))
                nx, ny = B[1] - A[1], A[0] - B[0]        # normal of the chord line
                ln = math.hypot(nx, ny)
                nx, ny = nx / ln, ny / ln
                if nx * (mid[0] - A[0]) + ny * (mid[1] - A[1]) < 0:
                    nx, ny = -nx, -ny

                def side(q):
                    return nx * (q[0] - A[0]) + ny * (q[1] - A[1])

                inside = lambda q: math.hypot(q[0], q[1]) <= R + tol and side(q) >= -tol
                rim = lambda a, b: ((on_arc(a) is not None and on_arc(b) is not None) or
                                    (abs(side(a)) < tol and abs(side(b)) < tol))
        box = self.box(full)
        square = lambda q: (q[0] / (2 * R) + 0.5, q[1] / (2 * R) + 0.5)
        stretched = lambda q: ((q[0] - box[0]) / (box[2] - box[0]),
                               (q[1] - box[1]) / (box[3] - box[1]))
        texcoord = lambda q: (one_of(square(q), stretched(q), tol=1e-4), "face-texcoord", ())
        p.surface.append(_plane_part(rule, rule, inside, rim, texcoord, tol))
        return p

    def box(self, full: bool) -> tuple:
        """The shape's bounding box (xmin, ymin, xmax, ymax)."""
        R = self.radius
        if full:
            return (-R, -R, R, R)
        sweep = _sweep(self.start, self.end)
        angles = [self.start, self.start + sweep]
        angles += [k * math.pi / 2 for k in range(-8, 9)
                   if 0 < (k * math.pi / 2 - self.start) % TAU < sweep]
        pts = [(R * math.cos(a), R * math.sin(a)) for a in angles]
        if self.closure == "PIE":
            pts.append((0.0, 0.0))
        xs, ys = [q[0] for q in pts], [q[1] for q in pts]
        return (min(xs), min(ys), max(xs), max(ys))


# ------------------------------------------------- straight-sided 2D nodes

RECT_RULES = _rules(("no-color", "solid", "front-normal"), **{
    "faces": Rule("14.3.7", "The rectangle from -size/2 to size/2 in x and y, facing +Z."),
    "face-texcoord": Rule(
        "14.3.7", "The image fills the rectangle upright seen from +Z: (x/width + 1/2, "
        "y/height + 1/2) (finding G2D-ARC-TEXTURE-BOX).", "reading"),
})
RECT_RULES["undefined"] = Rule("14.3.7", "A size component of zero or less is an error.",
                               "open")


class Rectangle2D(MeshModel):
    node = "Rectangle2D"
    rules = RECT_RULES
    covers = ("size", "solid")

    def configure(self, rng: random.Random) -> None:
        self.size = (rng.choice(SIZES), rng.choice(SIZES))
        if rng.random() < 0.03:
            self.size = (0.0, self.size[1])
        self.default_size = rng.random() < 0.1
        if self.default_size:
            self.size = (2.0, 2.0)
        self.solid = rng.random() < 0.3

    def geometry_xml(self) -> str:
        size = "" if self.default_size else f' size="{encode("SFVec2f", self.size)}"'
        return f'<Rectangle2D{size} solid="{str(self.solid).lower()}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="faces")
        if min(self.size) <= 0:
            p.open_rule = "undefined"
            return p
        _start(p, self.solid, False)
        w, h = self.size
        corners = []
        for s, t in ((0, 0), (1, 0), (1, 1), (0, 1)):
            pos = ((s - 0.5) * w, (t - 0.5) * h, 0.0)
            corners.append(Corner(pos, {
                "normal": (exact(UP, tol=1e-5), "front-normal", ()),
                "texcoord": (exact((float(s), float(t)), tol=1e-5), "face-texcoord", ())}))
        p.primitives.append(Primitive(corners, "faces", MUST))
        return p


TRI2D_RULES = _rules(("no-color", "solid", "front-normal"), **{
    "triangles": Rule(
        "14.3.8", "Each three vertices form a triangle; vertices past a multiple of three are "
        "ignored."),
    "front-z": Rule(
        "14.2.1", "Every triangle faces +Z, whatever order its vertices go round in: a 2D "
        "face's front is the positive side of z = 0."),
    "face-texcoord": Rule(
        "14.3.8", "The image lies upright seen from +Z over the vertices' bounding box, "
        "stretched to it or scaled by its longer side as 13.3.6 does for IndexedFaceSet.",
        "reading"),
    "degenerate": Rule("14.3.8", "A triangle of no area may be drawn or dropped.", "open"),
})


def _grid2(rng: random.Random) -> tuple:
    return (rng.randint(-12, 12) / 4, rng.randint(-12, 12) / 4)


class TriangleSet2D(MeshModel):
    node = "TriangleSet2D"
    rules = TRI2D_RULES
    covers = ("vertices", "solid")

    def configure(self, rng: random.Random) -> None:
        n = 3 * rng.randint(1, 5) + (rng.randint(1, 2) if rng.random() < 0.2 else 0)
        self.vertices = [_grid2(rng) for _ in range(n)]
        self.solid = rng.random() < 0.3

    def geometry_xml(self) -> str:
        return (f'<TriangleSet2D vertices="{encode("MFVec2f", self.vertices)}"'
                f' solid="{str(self.solid).lower()}"/>')

    def texcoords(self, used):
        xs = [v[0] for v in used]
        ys = [v[1] for v in used]
        x0, y0, w, h = min(xs), min(ys), max(xs) - min(xs), max(ys) - min(ys)
        big = max(w, h)

        def at(v):
            options = []
            if w > 0 and h > 0:
                options.append(((v[0] - x0) / w, (v[1] - y0) / h))
            if big > 0:
                if w >= h:
                    options.append(((v[0] - x0) / big, (v[1] - y0) / big))
                if h >= w:
                    options.append(((v[1] - y0) / big, (v[0] - x0) / big))
            return (one_of(*options, tol=1e-5), "face-texcoord", ()) if options else None
        return at

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="triangles")
        _start(p, self.solid, False)
        count = len(self.vertices) // 3 * 3
        used = self.vertices[:count]
        tex = self.texcoords(used)
        for k in range(0, count, 3):
            tri = used[k:k + 3]
            area = ((tri[1][0] - tri[0][0]) * (tri[2][1] - tri[0][1]) -
                    (tri[1][1] - tri[0][1]) * (tri[2][0] - tri[0][0]))
            if area < 0:
                tri = [tri[0], tri[2], tri[1]]
            degenerate = area == 0
            corners = [Corner((v[0], v[1], 0.0),
                              {} if degenerate else {
                                  "normal": (exact(UP, tol=1e-5), "front-normal", ()),
                                  "texcoord": tex(v)}) for v in tri]
            if degenerate:
                p.primitives.append(Primitive(corners, "degenerate", MAY))
            else:
                p.primitives.append(Primitive(corners, "triangles", MUST,
                                              ("front-z",) if area < 0 else ()))
        return p


POLYLINE_RULES = _rules(
    ("no-color", "unlit"),
    segments=Rule("14.3.5", "The segments join consecutive lineSegments vertices."),
    **{"zero-length": Rule("14.3.5", "A segment between two equal vertices, or one drawn "
                           "twice, may be drawn or dropped.", "open")})
POLYPOINT_RULES = _rules(
    ("no-color", "unlit"),
    points=Rule("14.3.6", "The mesh holds one point at each vertex of `point`."),
    **{"zero-length": Rule("14.3.6", "Two points at one place cannot be told apart.", "open")})


class Polyline2D(MeshModel):
    node = "Polyline2D"
    rules = POLYLINE_RULES
    covers = ("lineSegments",)
    texture = False

    def configure(self, rng: random.Random) -> None:
        self.points = [_grid2(rng) for _ in range(rng.choice([0, 1, 2, 3, 4, 5, 6, 8]))]

    def geometry_xml(self) -> str:
        return f'<Polyline2D lineSegments="{encode("MFVec2f", self.points)}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="LINES", extra_rule="segments")
        _start(p, None, True)
        seen: dict[tuple, Primitive] = {}
        for a, b in zip(self.points, self.points[1:]):
            corners = [Corner((a[0], a[1], 0.0)), Corner((b[0], b[1], 0.0))]
            prim = (Primitive(corners, "zero-length", MAY) if a == b
                    else Primitive(corners, "segments", MUST))
            key = tuple(sorted((a, b)))
            if key in seen:
                prim.presence = seen[key].presence = MAY
            seen[key] = prim
            p.primitives.append(prim)
        return p


class Polypoint2D(MeshModel):
    node = "Polypoint2D"
    rules = POLYPOINT_RULES
    covers = ("point",)
    texture = False

    def configure(self, rng: random.Random) -> None:
        self.points = [_grid2(rng) for _ in range(rng.randint(0, 8))]

    def geometry_xml(self) -> str:
        return f'<Polypoint2D point="{encode("MFVec2f", self.points)}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="POINTS", extra_rule="points")
        _start(p, None, True)
        counts: dict[tuple, int] = {}
        for v in self.points:
            counts[v] = counts.get(v, 0) + 1
        for v in self.points:
            p.primitives.append(Primitive([Corner((v[0], v[1], 0.0))],
                                          "points" if counts[v] == 1 else "zero-length",
                                          MUST if counts[v] == 1 else MAY))
        return p


MODELS = [Arc2D, ArcClose2D, Circle2D, Disk2D, Polyline2D, Polypoint2D, Rectangle2D,
          TriangleSet2D]

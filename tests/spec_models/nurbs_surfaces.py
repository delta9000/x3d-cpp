"""NURBS mesh predictions for selected curves and surfaces in clause 27.

The cases have invertible coordinates, so the model can find the parameter of
an observed point without assuming a particular triangulation or sample grid.
"""

from __future__ import annotations

import random
from dataclasses import dataclass, replace
from functools import cache

from . import x3dmath as xm
from .framework import Rule, encode, exact
from .geometry import Check, CurvePart, MeshModel, MeshPrediction, SurfacePart
from .nurbs import cross, curve_at, grid


EPS = 3e-5


def flag(value):
    return encode("SFBool", value)


def near(a, b):
    return abs(a - b) <= EPS


def in_unit(t):
    return -EPS <= t <= 1 + EPS


def in_rect(u, v, bounds):
    u0, v0, u1, v1 = bounds
    return u0 - EPS <= u <= u1 + EPS and v0 - EPS <= v <= v1 + EPS


def same_edge(a, b, bounds):
    if not in_rect(*a, bounds) or not in_rect(*b, bounds):
        return False
    u0, v0, u1, v1 = bounds
    return any(near(a[k], v) and near(b[k], v)
               for k, v in ((0, u0), (0, u1), (1, v0), (1, v1)))


@dataclass(frozen=True)
class Graph:
    """A rational spline P(t) whose first Cartesian coordinate is t.

    In the unweighted case the Greville abscissae reproduce the identity
    coordinate at arbitrary knots. In the weighted case Bernstein coefficients
    represent W(t)=1+a*t and X(t)=t+a*t², making X/W the identity again.
    """

    points: tuple
    weights: tuple
    knots: tuple
    order: int

    @classmethod
    def draw(cls, rng):
        order = rng.choice((3, 4))
        lo = grid(rng, -4, 1, 2)
        duration = grid(rng, 2, 8, 2)
        hi = lo + duration
        degree = order - 1
        if rng.random() < 0.5:
            a = rng.choice((-0.5, 0.5, 1.0))
            knots = (lo,) * order + (hi,) * order
            weights = tuple(1 + a * i / degree for i in range(order))
            first = tuple(i / degree + a * i * (i - 1) / (degree * (degree - 1))
                          for i in range(order))
        else:
            inner = rng.choice((0.25, 0.375, 0.625, 0.75))
            knots = (lo,) * order + (lo + duration * inner,) + (hi,) * order
            weights = ()
            first = tuple((sum(knots[i + 1:i + order]) / degree - lo) / duration
                          for i in range(order + 1))
        points = tuple((x, grid(rng, -4, 4, 16), grid(rng, -8, 8, 16)) for x in first)
        # Coordinate points are SFVec3f in the document.
        points = tuple(tuple(xm.f32(c) for c in p) for p in points)
        return cls(points, weights, knots, order)

    def at(self, t):
        u0, u1 = self.knots[0], self.knots[-1]
        u = u0 + (u1 - u0) * min(1, max(0, t))
        values = self.weights or (1.0,) * len(self.points)
        point, derivative = curve_at(self.points, values, self.knots, self.order, u)
        return point, xm.scale(derivative, u1 - u0)

    def weight_attributes(self):
        if not self.weights:
            return ""
        return f' weight="{encode("MFDouble", self.weights)}"'

    def xml(self, steps, container="geometry"):
        return (
            f'<NurbsCurve containerField="{container}" order="{self.order}" tessellation="{steps}"'
            f' knot="{encode("MFDouble", self.knots)}"{self.weight_attributes()}>'
            f'<Coordinate containerField="controlPoint" point="{encode("MFVec3f", self.points)}"/>'
            '</NurbsCurve>'
        )


def straight_path(start, end, container, steps):
    return Graph((start, end), (), (0, 0, 1, 1), 2).xml(steps, container)


def polyline(points, container):
    coords = encode("MFDouble", [c for point in points for c in point])
    return f'<ContourPolyline2D containerField="{container}" controlPoint="{coords}"/>'


class NurbsCurve(MeshModel):
    node = "NurbsCurve"
    covers = ("controlPoint", "weight", "knot", "order", "tessellation")
    rules = {
        "spline": Rule("27.4.3", "The displayed curve follows the spline and covers its knot domain."),
        "homogeneous": Rule("27.2.3", "The displayed rational curve treats weighted control points as homogeneous.", "reading"),
    }
    position_tol = EPS
    texture = False

    def configure(self, rng: random.Random):
        self.graph = Graph.draw(rng)
        self.steps = rng.choice((0, self.graph.order + 1, -2))

    def geometry_xml(self):
        return self.graph.xml(self.steps)

    def predict(self):
        @cache
        def param(q):
            t = q[0]
            if in_unit(t) and xm.norm(xm.sub(q, self.graph.at(t)[0])) <= EPS:
                return min(1.0, max(0.0, t))
            return None

        rule = "homogeneous" if self.graph.weights else "spline"
        return MeshPrediction(topology="LINES", extra_rule=rule,
                              curve=CurvePart("NURBS curve", rule, param, False))


PATCH_RULES = {
    "spline": Rule("27.3.2", "The triangles cover the surface defined by the control grid and knot vectors."),
    "homogeneous": Rule("27.2.3", "The displayed rational surface treats weighted control points as homogeneous.", "reading"),
    "normals": Rule("27.3.2", "A regular surface's normal follows the cross product of its parameter derivatives.", "reading"),
    "uv": Rule("27.3.2", "Default texture coordinates subdivide the parametric domain into the unit square."),
    "solid": Rule("27.3.2", "The solid field determines whether the reverse side of the surface is visible."),
    "nurbs-uv": Rule("27.4.12", "A NurbsTextureCoordinate gives the texture coordinate of a surface "
                     "point as its own 2D surface at the point's u and v."),
    "point-uv": Rule("27.3.2", "A TextureCoordinate with a point per control point is blended over "
                     "the surface as the control points are.", "reading"),
    "open": Rule("27.3.2", "A closed flag is ignored when the first and last control points of "
                 "its direction differ."),
}


class NurbsPatchSurface(MeshModel):
    node = "NurbsPatchSurface"
    covers = ("controlPoint", "weight", "uKnot", "vKnot", "uDimension", "vDimension",
              "uOrder", "vOrder", "uTessellation", "vTessellation", "solid", "texCoord",
              "uClosed", "vClosed")
    also_covers = {"NurbsTextureCoordinate": ("controlPoint", "uDimension", "uKnot", "uOrder",
                                              "vDimension", "vKnot", "vOrder", "weight")}
    rules = PATCH_RULES
    position_tol = EPS

    def configure(self, rng: random.Random):
        self.graph = Graph.draw(rng)
        self.depth = grid(rng, 4, 12, 8)
        self.slope = grid(rng, -4, 4, 8)
        self.steps = rng.choice((0, 4, 6, -2)), rng.choice((0, 4, -2))
        self.solid = rng.choice((False, True))
        self.vlo = grid(rng, -4, 0, 2)
        self.vhi = self.vlo + grid(rng, 1, 8, 2)
        # The surface is a graph over the unit square, so its ends never meet.
        self.closed = rng.choice(((), (), ("uClosed",), ("vClosed",), ("uClosed", "vClosed")))
        self.mapping = rng.choice(("", "nurbs", "nurbs" if self.graph.weights else "points"))
        # Texture coordinates at the corners (0,0), (1,0), (0,1), (1,1) of the domain.
        self.corners = tuple((grid(rng, -8, 8, 4), grid(rng, -8, 8, 4)) for _ in range(4))
        self.corner_weights = (tuple(rng.choice((0.5, 1.0, 2.0)) for _ in range(4))
                               if self.mapping == "nurbs" and rng.random() < 0.5 else (1.0,) * 4)

    def geometry_xml(self):
        graph = self.graph
        weights = graph.weights or (1.0,) * len(graph.points)
        # Tensor product of the rational u curve with a linear v basis.
        points = [(p[0], v * self.depth * w, p[2] + v * self.slope * w)
                  for v in (0, 1) for p, w in zip(graph.points, weights)]
        return (
            f'<{self.node} solid="{flag(self.solid)}"'
            f'{"".join(f" {name}={chr(34)}true{chr(34)}" for name in self.closed)} uOrder="{graph.order}" vOrder="2"'
            f' uDimension="{len(graph.points)}" vDimension="2"'
            f' uTessellation="{self.steps[0]}" vTessellation="{self.steps[1]}"'
            f' uKnot="{encode("MFDouble", graph.knots)}" vKnot="{self.vlo} {self.vlo} {self.vhi} {self.vhi}"'
            f' weight="{encode("MFDouble", graph.weights * 2)}">'
            f'<Coordinate containerField="controlPoint" point="{encode("MFVec3f", points)}"/>'
            f'{self.mapping_xml()}{self.trim_xml()}</{self.node}>'
        )

    def mapped(self, u, v):
        """The blend of `corners`, bilinear where their weights are equal."""
        shares = [w * b for w, b in zip(self.corner_weights, ((1 - v) * (1 - u), (1 - v) * u,
                                                              v * (1 - u), v * u))]
        return tuple(sum(s * c[k] for s, c in zip(shares, self.corners)) / sum(shares)
                     for k in range(2))

    def mapping_xml(self):
        if self.mapping == "nurbs":
            ulo, uhi = self.graph.knots[0], self.graph.knots[-1]
            weighted = self.corner_weights != (1.0,) * 4
            # Homogeneous, as the surface's own weighted control points are.
            points = [tuple(c * w for c in p) for p, w in zip(self.corners, self.corner_weights)]
            weight = f' weight="{encode("MFDouble", self.corner_weights)}"' if weighted else ""
            return ('<NurbsTextureCoordinate containerField="texCoord" uDimension="2" vDimension="2"'
                    f' uOrder="2" vOrder="2" uKnot="{ulo} {ulo} {uhi} {uhi}"'
                    f' vKnot="{self.vlo} {self.vlo} {self.vhi} {self.vhi}"'
                    f' controlPoint="{encode("MFVec2f", points)}"{weight}/>')
        if self.mapping == "points":
            # The basis that turns the control points' x into u turns these into mapped(u, v).
            points = [self.mapped(p[0], v) for v in (0, 1) for p in self.graph.points]
            return f'<TextureCoordinate point="{encode("MFVec2f", points)}"/>'
        return ""

    def trim_xml(self):
        return ""

    def at(self, u, v):
        (_, _, z), (_, _, dz) = self.graph.at(u)
        return (u, v * self.depth, z + v * self.slope), xm.normalize((-dz * self.depth, -self.slope, self.depth))

    def domain(self, u, v):
        return in_unit(u) and in_unit(v)

    def edges(self):
        return ((0.0, 0.0, 1.0, 1.0),)

    def contains_triangle(self, uv):
        # The patch domain is convex, so checking the corners suffices.
        return True

    def predict(self):
        @cache
        def at(u, v):
            return self.at(u, v)

        def param(q):
            return q[0], q[1] / self.depth

        def on(q):
            u, v = param(q)
            return self.domain(u, v) and near(q[2], at(u, v)[0][2])

        def rim(a, b):
            return any(same_edge(param(a), param(b), edge) for edge in self.edges())

        def outward(q):
            # The graph's projection onto XY preserves parameter winding.
            # A coarse chord can tilt away from the local tangent normal.
            return (0, 0, 1)

        weights = ("homogeneous",) if self.graph.weights else ()
        uv_weights = ("homogeneous",) if self.corner_weights != (1.0,) * 4 else ()
        uv_rule = {"": "uv", "nurbs": "nurbs-uv", "points": "point-uv"}[self.mapping]
        # The tolerance follows the steepest slope of the mapping.
        steep = 1 if not self.mapping else 1 + 2 * max(abs(c) for p in self.corners for c in p)
        steep *= max(self.corner_weights) / min(self.corner_weights)

        def values(q):
            u, v = param(q)
            expected = self.mapped(u, v) if self.mapping else (u, v)
            return {
                "normal": (exact(at(u, v)[1], atol=2e-4), "normals", weights),
                "texcoord": (exact(expected, atol=EPS * steep), uv_rule,
                             weights or uv_weights),
            }

        rule = "trim" if len(self.edges()) > 1 else "spline"
        def triangle(points):
            return self.contains_triangle([param(q) for q in points])

        part = SurfacePart(self.node, rule, on, rim, outward, values,
                           ("normals", uv_rule, *weights), triangle,
                           (*weights, *(("open",) if self.closed else ())))
        return MeshPrediction(extra_rule="homogeneous" if weights else "spline", surface=[part],
                              checks=[Check("solid", "SFBool", exact(self.solid), "solid")])


class NurbsTrimmedSurface(NurbsPatchSurface):
    node = "NurbsTrimmedSurface"
    covers = NurbsPatchSurface.covers + ("trimmingContour",)
    also_covers = {**NurbsPatchSurface.also_covers, "Contour2D": ("children",),
                   "ContourPolyline2D": ("controlPoint",)}
    rules = dict(PATCH_RULES, trim=Rule("27.2.5", "A counterclockwise loop retains its inside and a nested clockwise loop cuts a hole."))

    def configure(self, rng: random.Random):
        super().configure(rng)
        self.trim = rng.random() < 0.8
        self.outer = (0.125, 0.125, 0.875, 0.875)
        self.hole = (0.375, 0.25, 0.625, 0.75) if rng.random() < 0.5 else (0.25, 0.375, 0.75, 0.625)
        if self.trim:
            self.configure_unit_domain()

    def trim_xml(self):
        if not self.trim:
            return ""
        loops = []
        for index, (u0, v0, u1, v1) in enumerate(self.edges()):
            points = [(u0, v0), (u1, v0), (u1, v1), (u0, v1), (u0, v0)]
            if index:
                points.reverse()
            # Contours name the actual surface parameters, not screen positions.
            # Keep the trimming region in a unit knot domain.
            loops.append('<Contour2D containerField="trimmingContour">'
                         f'{polyline(points, "children")}</Contour2D>')
        return "".join(loops)

    def configure_unit_domain(self):
        lo, hi = self.graph.knots[0], self.graph.knots[-1]
        self.graph = replace(self.graph, knots=tuple((k - lo) / (hi - lo) for k in self.graph.knots))
        self.vlo, self.vhi = 0, 1

    def domain(self, u, v):
        if not self.trim:
            return super().domain(u, v)
        u0, v0, u1, v1 = self.hole
        in_hole = u0 + EPS < u < u1 - EPS and v0 + EPS < v < v1 - EPS
        return in_rect(u, v, self.outer) and not in_hole

    def edges(self):
        return (self.outer, self.hole) if self.trim else super().edges()

    def contains_triangle(self, uv):
        if not self.trim:
            return True
        # Check the edges as well as the corners: a triangle can bridge the
        # hole with all its vertices outside. A separating axis exists iff a
        # triangle and the interior of this rectangle do not overlap.
        u0, v0, u1, v1 = self.hole
        rect = [(u, v) for u in (u0 + EPS, u1 - EPS) for v in (v0 + EPS, v1 - EPS)]
        axes = [(1, 0), (0, 1)]
        axes += [(a[1] - b[1], b[0] - a[0]) for a, b in zip(uv, uv[1:] + uv[:1])]
        for axis in axes:
            tri_project = [xm.dot(axis, p) for p in uv]
            rect_project = [xm.dot(axis, p) for p in rect]
            if max(tri_project) <= min(rect_project) or max(rect_project) <= min(tri_project):
                return True
        return False


class Swept(MeshModel):
    """A straight trajectory and a line profile, in the stated coordinate planes."""

    covers = ("trajectoryCurve", "ccw", "solid")
    position_tol = EPS
    texture = False

    def configure(self, rng: random.Random):
        self.width = grid(rng, 4, 12, 8)
        self.height = grid(rng, 4, 12, 8)
        self.slope = grid(rng, -4, 4, 8)
        self.ccw = rng.choice((True, False))
        self.solid = rng.choice((True, False))

    def predict(self):
        def position(u, v):
            return self.at(u, v)[0]

        def on(q):
            u, v = self.param(q)
            return in_unit(u) and in_unit(v) and xm.norm(xm.sub(q, position(u, v))) < EPS

        def rim(a, b):
            return same_edge(self.param(a), self.param(b), (0, 0, 1, 1))

        def outward(q):
            _, du, dv = self.at(*self.param(q))
            return xm.scale(xm.normalize(cross(du, dv)), 1 if self.ccw else -1)

        def values(q):
            return {"normal": (exact(outward(q), atol=2e-4), "normal", ())}

        return MeshPrediction(
            extra_rule="surface",
            checks=[Check("solid", "SFBool", exact(self.solid), "solid")],
            surface=[SurfacePart(self.node, "surface", on, rim, outward, values, ("normal",))],
        )


def swept_rules(clause):
    return {
        "surface": Rule(clause, "The profile traces the surface along the trajectory in its specified plane.", "reading"),
        "normal": Rule(clause, "The surface normal follows the oriented profile and trajectory tangents.", "reading"),
        "solid": Rule("11.2.3", "The solid field determines whether the reverse side of the surface is visible."),
    }


class NurbsSweptSurface(Swept):
    node = "NurbsSweptSurface"
    covers = Swept.covers + ("crossSectionCurve",)
    rules = swept_rules("27.4.10")

    def geometry_xml(self):
        section = polyline([(0, 0), (self.height, self.slope)], "crossSectionCurve")
        trajectory = straight_path((0, 0, 0), (self.width, 0, 0), "trajectoryCurve", 4)
        return (f'<{self.node} ccw="{flag(self.ccw)}" solid="{flag(self.solid)}">'
                f'{section}{trajectory}</{self.node}>')

    def param(self, q):
        # §27.4.10 calls the node the NURBS equivalent of Extrusion: the section
        # lies in the Extrusion SCP (§13.3.5). A collinear +X spine rotates +Y
        # onto +X, so the section's x runs along -Y and its y (the SCP z)
        # along +Z. Recover the profile parameter by projection.
        profile = (0, -self.height, self.slope)
        return q[0] / self.width, xm.dot(q, profile) / xm.dot(profile, profile)

    def at(self, u, v):
        return ((u * self.width, -v * self.height, v * self.slope),
                (0, -self.height, self.slope), (self.width, 0, 0))


class NurbsSwungSurface(Swept):
    node = "NurbsSwungSurface"
    covers = Swept.covers + ("profileCurve",)
    rules = swept_rules("27.4.11")

    def geometry_xml(self):
        section = polyline([(1, 0), (1 + self.slope, self.height)], "profileCurve")
        trajectory = polyline([(1, self.width), (1, 0)], "trajectoryCurve")
        return (f'<{self.node} ccw="{flag(self.ccw)}" solid="{flag(self.solid)}">'
                f'{section}{trajectory}</{self.node}>')

    def param(self, q):
        v = q[1] / self.height
        radial = 1 + v * self.slope
        u = 1 - q[2] / (self.width * radial) if radial else -1
        return u, v

    def at(self, u, v):
        radial = 1 + v * self.slope
        z = (1 - u) * self.width
        return ((radial, v * self.height, radial * z), (0, 0, -radial * self.width),
                (self.slope, self.height, self.slope * z))


MODELS = [NurbsCurve, NurbsPatchSurface, NurbsTrimmedSurface, NurbsSweptSurface, NurbsSwungSurface]

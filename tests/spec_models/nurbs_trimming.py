"""Trimming loops made of NurbsCurve2D pieces, and loops that events add and remove (clause 27).

A curve of order 2 is the polyline through its control points whatever its weights and
knots are, so the loops are those of NurbsTrimmedSurface and its prediction holds.
"""

from __future__ import annotations

import random

from .framework import Rule, encode
from .nurbs_surfaces import NurbsTrimmedSurface, polyline


class NurbsTrimmingCurves(NurbsTrimmedSurface):
    """A patch whose loops arrive by events, some of them drawn by NURBS curves."""

    further = True
    covers = ("trimmingContour", "addTrimmingContour", "removeTrimmingContour")
    also_covers = {"Contour2D": ("children", "addChildren", "removeChildren"),
                   "NurbsCurve2D": ("controlPoint", "order", "knot", "weight", "tessellation", "closed")}
    rules = dict(
        NurbsTrimmedSurface.rules,
        curve=Rule("27.4.4", "A NurbsCurve2D of order 2 runs straight from each control point to the next; "
                   "its weighted points are homogeneous, as those of the surface.", "reading"),
        event=Rule("27.4.13", "addTrimmingContour and removeTrimmingContour, and addChildren and removeChildren "
                   "of a Contour2D, change the loops at once."))

    def configure(self, rng: random.Random):
        super().configure(rng)
        while not self.trim:
            super().configure(rng)
        self.curves = [rng.random() < 0.7 for _ in range(2)]
        self.weights = [[rng.choice((0.5, 1.0, 2.0)) for _ in range(5)] if rng.random() < 0.5 else []
                        for _ in range(2)]
        self.gaps = [[rng.choice((1, 2, 3)) for _ in range(4)] if rng.random() < 0.5 else [] for _ in range(2)]
        self.tessellation = rng.choice((0, 4, 8))
        # How each loop comes: in the file, as a new contour, or as a new child of its contour.
        self.arrival = [rng.choice(("file", "contour", "child")) for _ in range(2)]
        self.stray = rng.choice((None, "contour", "child"))         # a loop that an event takes away

    def piece(self, index, name):
        u0, v0, u1, v1 = self.edges()[index]
        points = [(u0, v0), (u1, v0), (u1, v1), (u0, v1), (u0, v0)]
        if index:
            points.reverse()
        if not self.curves[index]:
            return polyline(points, "children").replace("<ContourPolyline2D ", f'<ContourPolyline2D DEF="{name}" ')
        # As on the displayed surfaces, a weighted control point holds the point times its weight.
        coords = encode("MFDouble", [c * w for point, w in zip(points, self.weights[index] or [1.0] * 5) for c in point])
        extra = f' weight="{" ".join(map(str, self.weights[index]))}"' if self.weights[index] else ""
        if self.gaps[index]:
            at = [0]
            for gap in self.gaps[index]:
                at.append(at[-1] + gap)
            extra += f' knot="{" ".join(map(str, [at[0], *at, at[-1]]))}"'
        return (f'<NurbsCurve2D DEF="{name}" containerField="children" order="2" closed="{str(index == 0).lower()}" '
                f'tessellation="{self.tessellation}" controlPoint="{coords}"{extra}/>')

    def contour(self, name, inside):
        return f'<Contour2D DEF="{name}" containerField="trimmingContour">{inside}</Contour2D>'

    def island(self, name):
        """A third loop inside the hole, which would leave an island there."""
        u0, v0, u1, v1 = self.hole
        a, b, c, d = u0 + (u1 - u0) / 4, v0 + (v1 - v0) / 4, u1 - (u1 - u0) / 4, v1 - (v1 - v0) / 4
        loop = polyline([(a, b), (c, b), (c, d), (a, d), (a, b)], "children")
        return loop.replace("<ContourPolyline2D ", f'<ContourPolyline2D DEF="{name}" ')

    def parts(self, name):
        """Contours in the node, contours and loops kept beside it."""
        inside, spare = [], []
        for i, how in enumerate(self.arrival):
            loop = self.piece(i, f"{name}_L{i}")
            if how == "child":
                inside.append(self.contour(f"{name}_C{i}", ""))
                spare.append(self.contour(f"{name}_K{i}", loop))
            else:
                (inside if how == "file" else spare).append(self.contour(f"{name}_C{i}", loop))
        if self.stray:
            inside.append(self.contour(f"{name}_C2", self.island(f"{name}_L2")))
        return inside, spare

    def xml(self, name):
        self.name = name
        inside, spare = self.parts(name)
        shape = super().xml(name).replace("<" + self.node + " ", f'<{self.node} DEF="{name}_G" ', 1)
        kept = (f"<Shape><NurbsTrimmedSurface>{''.join(spare)}</NurbsTrimmedSurface></Shape>")
        return f'<Switch whichChoice="-1">{kept}</Switch>{shape}' if spare else shape

    def trim_xml(self):
        return "".join(self.parts(self.name)[0])

    def events(self, name):
        out = []
        for i, how in enumerate(self.arrival):
            if how == "contour":
                out.append((1 + i, f"send {name}_G.addTrimmingContour {name}_C{i}"))
            elif how == "child":
                out.append((1 + i, f"send {name}_C{i}.addChildren {name}_L{i}"))
        if self.stray == "contour":
            out.append((3, f"send {name}_G.removeTrimmingContour {name}_C2"))
        elif self.stray == "child":
            out.append((3, f"send {name}_C2.removeChildren {name}_L2"))
        return sorted(out)

    def predict(self):
        p = super().predict()
        extra = ("curve",) if any(self.curves) else ()
        if self.stray or set(self.arrival) != {"file"}:
            extra += ("event",)
        for part in p.surface:
            part.also = (*part.also, *extra)
        return p


MODELS = [NurbsTrimmingCurves]

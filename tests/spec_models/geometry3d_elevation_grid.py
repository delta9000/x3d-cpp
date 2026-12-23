"""ElevationGrid meshes (ISO/IEC 19775-1 §13.3.4), read from the clause.

Flat and uneven grids from 0 to 5 vertices a side, with generated and authored
normals, colours and texture coordinates (§11.2.3).
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from ._geometry3d_detail import _clusters_mean
from .framework import MUST, Rule, encode, exact, one_of
from .geometry import (
    Check,
    Corner,
    MeshModel,
    MeshPrediction,
    Primitive,
    angle_at,
    grid,
    newell_normal,
    random_unit,
)


GRID_RULES = {
    "triangles": Rule(
        "13.3.4", "Each quadrilateral of the grid is two triangles split along the seam from its "
        "initial vertex P[i,j] to the opposite one, facing +Y with ccw TRUE and -Y with ccw "
        "FALSE; P[i,j] = (xSpacing i, height[i + j xDimension], zSpacing j)."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "flat-normal": Rule(
        "13.3.4", "With creaseAngle 0 a generated normal is its triangle's front normal, or its "
        "quadrilateral's where the quadrilateral is not planar"
        " (finding GENERATED-NORMALS-PER-FACE).", "reading"),
    "face-normal": Rule(
        "13.3.4", "With normalPerVertex FALSE and no normal node, a generated normal is its "
        "triangle's or its quadrilateral's front normal"
        " (finding GENERATED-NORMALS-PER-FACE).", "reading"),
    "crease-normal": Rule(
        "11.2.3", "A smoothed normal averages the front normals of the faces at the vertex within "
        "creaseAngle of the corner's face, the faces being the triangles or the "
        "quadrilaterals, by unit, area or angle weight.", "reading"),
    "normal-vertex": Rule(
        "13.3.4", "With normalPerVertex TRUE a Normal node's vector i + j xDimension goes to "
        "vertex P[i,j]."),
    "normal-quad": Rule(
        "13.3.4", "With normalPerVertex FALSE a Normal node's vector i + j (xDimension-1) goes to "
        "quadrilateral [i,j]."),
    "color-vertex": Rule(
        "13.3.4", "With colorPerVertex TRUE colour i + j xDimension goes to vertex P[i,j]; a "
        "Color colour is opaque."),
    "color-quad": Rule(
        "13.3.4", "With colorPerVertex FALSE colour i + j (xDimension-1) goes to quadrilateral "
        "[i,j]; a Color colour is opaque."),
    "no-color": Rule("13.3.4", "Without a color node the mesh carries no colours."),
    "texcoord-node": Rule(
        "13.3.4", "Texture coordinate i + j xDimension goes to vertex P[i,j]."),
    "default-texcoord": Rule(
        "13.3.4", "Without texCoord, vertex P[i,j] has texture coordinate "
        "(i / (xDimension-1), j / (zDimension-1))."),
    "undefined": Rule(
        "13.3.4", "Fewer heights than xDimension x zDimension, too few colours, normals or "
        "texture coordinates, an authored normal facing against ccw, and a vertex where "
        "creaseAngle does not split the faces cleanly leave the result undefined.", "open"),
}

SPACINGS = [0.5, 1.0, 1.5, 2.0]


class ElevationGrid(MeshModel):
    node = "ElevationGrid"
    rules = GRID_RULES
    covers = ("height", "xDimension", "zDimension", "xSpacing", "zSpacing", "ccw", "solid",
              "creaseAngle", "color", "colorPerVertex", "normal", "normalPerVertex", "texCoord")
    normal_tol = 1e-4
    position_rules: tuple[str, ...] = ()    # further rules every vertex position depends on

    def configure(self, rng: random.Random) -> None:
        self.x_dim = rng.choice([0, 1, 2, 2, 3, 3, 4, 5])
        self.z_dim = rng.choice([0, 1, 2, 2, 3, 3, 4, 5])
        if rng.random() < 0.8:
            self.x_dim, self.z_dim = max(self.x_dim, 2), max(self.z_dim, 2)
        self.x_spacing, self.z_spacing = rng.choice(SPACINGS), rng.choice(SPACINGS)
        n = self.x_dim * self.z_dim
        count = n + (rng.randint(1, 2) if rng.random() < 0.1 else 0)
        if rng.random() < 0.04 and count:
            count -= 1
        flat = rng.random() < 0.2                     # a flat grid: every quad planar
        self.heights = [0.0 if flat else grid(rng, -6, 6, 4) for _ in range(count)]
        self.ccw = rng.random() < 0.7
        self.solid = rng.random() < 0.6
        self.crease = rng.choice([0.0, 0.0, 0.3, 0.6, 1.0, 1.5, 2.2, 3.2])
        self.cpv = rng.random() < 0.6
        self.npv = rng.random() < 0.7
        quads = max(self.x_dim - 1, 0) * max(self.z_dim - 1, 0)
        pick = rng.random()
        self.color_kind = "none" if pick < 0.35 else ("Color" if pick < 0.7 else "ColorRGBA")
        count = n if self.cpv else quads
        if rng.random() < 0.05:
            count = max(0, count - 1)
        alpha = self.color_kind == "ColorRGBA"
        self.colors = [tuple(grid(rng, 0, 8, 8) for _ in range(4 if alpha else 3))
                       for _ in range(count)]
        self.normals = None
        if rng.random() < 0.25:
            count = n if self.npv else quads
            self.normals = [random_unit(rng) for _ in range(count)]
            sign = 1.0 if self.ccw else -1.0
            # Mostly facing the front side, +Y for ccw TRUE.
            self.normals = [v if v[1] * sign > 0 or rng.random() < 0.05 else
                            tuple(-x for x in v) for v in self.normals]
        self.texcoords = None
        if rng.random() < 0.35:
            count = n if rng.random() < 0.95 else max(0, n - 1)
            self.texcoords = [(grid(rng, -8, 16, 8), grid(rng, -8, 16, 8)) for _ in range(count)]

    def size_attrs(self) -> str:
        return (f' xDimension="{self.x_dim}" zDimension="{self.z_dim}"'
                f' xSpacing="{self.x_spacing!r}" zSpacing="{self.z_spacing!r}"'
                f' height="{encode("MFFloat", self.heights)}"')

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        attrs = (f'{self.size_attrs()} ccw="{b(self.ccw)}"'
                 f' solid="{b(self.solid)}" creaseAngle="{self.crease!r}"'
                 f' colorPerVertex="{b(self.cpv)}" normalPerVertex="{b(self.npv)}"')
        inner = ""
        if self.color_kind == "Color":
            inner += f'<Color color="{encode("MFColor", self.colors)}"/>'
        elif self.color_kind == "ColorRGBA":
            inner += f'<ColorRGBA color="{encode("MFColorRGBA", self.colors)}"/>'
        if self.normals is not None:
            inner += f'<Normal vector="{encode("MFVec3f", self.normals)}"/>'
        if self.texcoords is not None:
            inner += f'<TextureCoordinate point="{encode("MFVec2f", self.texcoords)}"/>'
        return f"<{self.node}{attrs}>{inner}{self.extra_xml()}</{self.node}>"

    def extra_xml(self) -> str:
        """Further child nodes a derived grid writes."""
        return ""

    def upward(self, ids: list[int]) -> list[int]:
        """A face's vertex ids in the order that faces up, from the order row j, row j+1."""
        return ids

    def placed_normal(self, vector: tuple, vertex: int) -> tuple:
        """A Normal node's vector for `vertex`, in the coordinates of the mesh."""
        return vector

    def point(self, i: int, j: int) -> tuple:
        return (self.x_spacing * i, self.heights[i + j * self.x_dim], self.z_spacing * j)

    def front(self, rh):
        n = xm.normalize(rh)
        return n if self.ccw else tuple(-x for x in n)

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="triangles")
        xd, zd = self.x_dim, self.z_dim
        if len(self.heights) < xd * zd:
            p.open_rule = "undefined"
            return p
        if xd < 2 or zd < 2:
            return p                                    # no quadrilaterals
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        if self.color_kind == "none":
            p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        v = lambda i, j: i + j * xd
        quads, tris = [], []                            # vertex ids, authored (ccw TRUE) order
        quad_corner = []                                # the initial vertex of each
        for j in range(zd - 1):
            for i in range(xd - 1):
                q = len(quads)
                quad_corner.append(v(i, j))
                quads.append(self.upward([v(i, j), v(i, j + 1), v(i + 1, j + 1), v(i + 1, j)]))
                tris.append((self.upward([v(i, j), v(i, j + 1), v(i + 1, j + 1)]), q))
                tris.append((self.upward([v(i, j), v(i + 1, j + 1), v(i + 1, j)]), q))
        pos = {v(i, j): self.point(i, j) for j in range(zd) for i in range(xd)}
        tri_n = [self.front(newell_normal([pos[k] for k in t])) for t, _ in tris]
        quad_n = [self.front(newell_normal([pos[k] for k in q])) for q in quads]
        tri_area = [xm.norm(newell_normal([pos[k] for k in t])) / 2 for t, _ in tris]
        quad_area = [xm.norm(newell_normal([pos[k] for k in q])) / 2 for q in quads]
        at_tri: dict[int, list[int]] = {}
        at_quad: dict[int, list[int]] = {}
        for t, (ids, _) in enumerate(tris):
            for k in ids:
                at_tri.setdefault(k, []).append(t)
        for q, ids in enumerate(quads):
            for k in ids:
                at_quad.setdefault(k, []).append(q)

        def corner_angle(ids, k):
            j = ids.index(k)
            return angle_at(pos[k], pos[ids[j - 1]], pos[ids[(j + 1) % len(ids)]])

        def normal_at(k, t, q):
            if self.normals is not None:
                slot, rule = (k, "normal-vertex") if self.npv else (q, "normal-quad")
                if slot >= len(self.normals):
                    return None
                vector = self.placed_normal(self.normals[slot], k if self.npv else quad_corner[q])
                if xm.dot(vector, tri_n[t]) <= 0:
                    return None
                return exact(vector, tol=self.normal_tol), rule, ()
            if not self.npv:
                return one_of(tri_n[t], quad_n[q], tol=self.normal_tol), "face-normal", ()
            if self.crease == 0.0:
                return one_of(tri_n[t], quad_n[q], tol=self.normal_tol), "flat-normal", ()
            by_tri = _clusters_mean(
                tri_n, [lambda g: 1.0, lambda g: tri_area[g],
                        lambda g: corner_angle(tris[g][0], k)], at_tri[k], t, self.crease)
            by_quad = _clusters_mean(
                quad_n, [lambda g: 1.0, lambda g: quad_area[g],
                         lambda g: corner_angle(quads[g], k)], at_quad[k], q, self.crease)
            if by_tri is None or by_quad is None:
                return None
            return one_of(*by_tri, *by_quad, tol=self.normal_tol), "crease-normal", ()

        for t, (ids, q) in enumerate(tris):
            order = ids if self.ccw else list(reversed(ids))
            corners = []
            for k in order:
                i, j = k % xd, k // xd
                values = {"normal": normal_at(k, t, q)}
                if self.color_kind != "none":
                    slot, rule = (k, "color-vertex") if self.cpv else (q, "color-quad")
                    if slot < len(self.colors):
                        c = self.colors[slot]
                        rgba = (*c, 1.0) if self.color_kind == "Color" else c
                        values["color"] = (exact(rgba, tol=1e-5), rule, ())
                    else:
                        values["color"] = None
                if self.texcoords is not None:
                    values["texcoord"] = (None if len(self.texcoords) < xd * zd else
                                          (exact(self.texcoords[k], tol=1e-5, scale=2.0),
                                           "texcoord-node", ()))
                else:
                    values["texcoord"] = (exact((i / (xd - 1), j / (zd - 1)), tol=1e-5),
                                          "default-texcoord", ())
                corners.append(Corner(pos[k], values))
            p.primitives.append(Primitive(corners, "triangles", MUST, self.position_rules))
        return p


MODELS = [ElevationGrid]

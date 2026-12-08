"""Geometry3D component (ISO/IEC 19775-1 clause 13): IndexedFaceSet, read from
the clause.

13.3.6 forms faces from coordIndex and applies colours, normals and texture
coordinates through their index fields; 11.2.3 gives ccw, solid, convex and
creaseAngle. Faces are drawn from prisms, pyramids and folded strips under a
random affine map, which keeps every face planar and, for a convex profile,
convex.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import MAY, MUST, Rule, encode, exact, one_of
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

IFS_RULES = {
    "faces": Rule(
        "13.3.6", "The mesh draws exactly the faces coordIndex lists, each as triangles on its "
        "own vertices facing the side its vertex order and ccw give (11.2.3)."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "flat-normal": Rule(
        "11.2.3", "With creaseAngle 0 no edge is smooth, so a generated normal is its face's "
        "unit normal on the front side."),
    "face-normal": Rule(
        "11.3.2", "With normalPerVertex FALSE and no normal node, each face takes its own unit "
        "front normal.", "reading"),
    "crease-normal": Rule(
        "11.2.3", "A generated normal at a vertex averages the front normals of the faces "
        "sharing the vertex whose normals lie within creaseAngle of the corner's face (mean of "
        "unit normals, or area- or angle-weighted); faces beyond it keep a discontinuity.",
        "reading"),
    "normal-vertex": Rule(
        "13.3.6", "With normalPerVertex TRUE a Normal node's vectors are chosen per vertex by "
        "normalIndex, or by coordIndex when normalIndex is empty."),
    "normal-face": Rule(
        "13.3.6", "With normalPerVertex FALSE a Normal node's vectors are chosen per face by "
        "normalIndex, or in face order when normalIndex is empty."),
    "color-vertex": Rule(
        "13.3.6", "With colorPerVertex TRUE colours are chosen per vertex by colorIndex, or by "
        "coordIndex when colorIndex is empty; a Color colour is opaque."),
    "color-face": Rule(
        "13.3.6", "With colorPerVertex FALSE colours are chosen per face by colorIndex, or in "
        "face order when colorIndex is empty; a Color colour is opaque."),
    "no-color": Rule("13.3.6", "Without a color node the mesh carries no colours."),
    "texcoord-node": Rule(
        "13.3.6", "Texture coordinates are chosen per vertex by texCoordIndex, or by coordIndex "
        "when texCoordIndex is empty."),
    "default-texcoord": Rule(
        "13.3.6", "Without texCoord, S runs from 0 to 1 along the longest side of the shape's "
        "bounding box and T from 0 along the next longest, at the same scale, ties taken X, Y, "
        "Z; the box is that of the coordinates the faces use or of all of them.", "reading"),
    "undefined": Rule(
        "13.3.6", "A face with fewer than three distinct vertices, an index out of range, a "
        "concave face under convex TRUE, two faces sharing three vertices, index lists without "
        "the -1 markers of coordIndex, too few colours, normals or texture coordinates, an "
        "authored normal facing against ccw, and a vertex where creaseAngle does not split "
        "the faces cleanly leave the result undefined.", "open"),
}

# 2D profiles, counter-clockwise. The last two are concave.
PROFILES = {
    "triangle": [(0, 0), (2, 0), (0, 2)],
    "square": [(0, 0), (2, 0), (2, 2), (0, 2)],
    "pentagon": [(0, 0), (2, 0), (3, 2), (1, 3), (-1, 2)],
    "L": [(0, 0), (2, 0), (2, 1), (1, 1), (1, 2), (0, 2)],
    "arrow": [(0, 0), (2, 1), (4, 0), (2, 3)],
}
CONCAVE = {"L", "arrow"}


def prism(profile, height=2.0):
    n = len(profile)
    points = [(float(x), float(y), 0.0) for x, y in profile] + \
             [(float(x), float(y), height) for x, y in profile]
    faces = [list(range(n - 1, -1, -1)), list(range(n, 2 * n))]
    faces += [[i, (i + 1) % n, n + (i + 1) % n, n + i] for i in range(n)]
    return points, faces


def pyramid(profile, apex=(1.0, 1.0, 2.0)):
    n = len(profile)
    points = [(float(x), float(y), 0.0) for x, y in profile] + [apex]
    faces = [list(range(n - 1, -1, -1))] + [[i, (i + 1) % n, n] for i in range(n)]
    return points, faces


def folded_strip(rng: random.Random):
    """Rows of quads whose rows sit at random heights: planar quads with varied folds."""
    rows = rng.randint(2, 4)
    heights = [grid(rng, -4, 4, 2) for _ in range(rows + 1)]
    points = []
    for j, z in enumerate(heights):
        points += [(0.0, float(j), z), (2.0, float(j), z)]
    faces = [[2 * j, 2 * j + 1, 2 * j + 3, 2 * j + 2] for j in range(rows)]
    return points, faces


def terrain(rng: random.Random):
    """A 3 x 3 height grid cut into triangles, each cell along a random diagonal."""
    points = [(float(i), float(j), grid(rng, -4, 4, 4)) for j in range(3) for i in range(3)]
    faces = []
    for j in range(2):
        for i in range(2):
            a, b, c, d = 3 * j + i, 3 * j + i + 1, 3 * (j + 1) + i + 1, 3 * (j + 1) + i
            faces += [[a, b, c], [a, c, d]] if rng.random() < 0.5 else [[a, b, d], [b, c, d]]
    return points, faces


AFFINE = [-1.0, -0.5, 0.0, 0.5, 1.0, 1.5]


def random_affine(rng: random.Random):
    while True:
        m = [[rng.choice(AFFINE) for _ in range(3)] for _ in range(3)]
        det = (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1])
               - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0])
               + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]))
        if abs(det) >= 0.25:
            t = [grid(rng, -4, 4, 4) for _ in range(3)]
            return lambda p: tuple(sum(m[r][k] * p[k] for k in range(3)) + t[r] for r in range(3))


def polygon_concave(points: list[tuple]) -> bool:
    n = newell_normal(points)
    for i in range(len(points)):
        a, b, c = points[i - 1], points[i], points[(i + 1) % len(points)]
        turn = xm.dot(n, _cross(xm.sub(b, a), xm.sub(c, b)))
        if turn < -1e-9:
            return True
    return False


def _cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def bounding_box_texcoords(points: list[tuple]) -> dict[tuple, tuple] | None:
    if not points:
        return None
    lo = [min(p[k] for p in points) for k in range(3)]
    hi = [max(p[k] for p in points) for k in range(3)]
    size = [h - l for h, l in zip(hi, lo)]
    order = sorted(range(3), key=lambda k: (-size[k], k))
    s, t = order[0], order[1]
    if size[s] <= 0:
        return None
    return {p: ((p[s] - lo[s]) / size[s], (p[t] - lo[t]) / size[s]) for p in points}


def faces_of(index: list[int]) -> list[list[int]]:
    faces, current = [], []
    for i in index:
        if i < 0:
            faces.append(current)
            current = []
        else:
            current.append(i)
    if current:
        faces.append(current)
    return faces


def matches_markers(index: list[int], coord_index: list[int]) -> bool:
    """An index list with -1 where coordIndex has one and at least as many entries."""
    if len(index) < len(coord_index):
        return False
    return all((a < 0) == (b < 0) for a, b in zip(index, coord_index))


class IndexedFaceSet(MeshModel):
    node = "IndexedFaceSet"
    rules = IFS_RULES
    covers = ("coord", "coordIndex", "color", "colorIndex", "colorPerVertex", "normal",
              "normalIndex", "normalPerVertex", "texCoord", "texCoordIndex", "ccw", "solid",
              "convex", "creaseAngle")

    def configure(self, rng: random.Random) -> None:
        kind = rng.choice(["prism", "prism", "pyramid", "strip", "terrain"])
        profile = rng.choice(list(PROFILES))
        if kind == "prism":
            points, faces = prism(PROFILES[profile])
        elif kind == "pyramid":
            points, faces = pyramid(PROFILES[profile])
        elif kind == "strip":
            points, faces = folded_strip(rng)
        else:
            points, faces = terrain(rng)
        if kind not in ("prism", "pyramid"):
            profile = ""
        move = random_affine(rng)
        points = [move(p) for p in points]
        # Relabel the points, drop and reverse faces, rotate their first vertex.
        order = list(range(len(points)))
        rng.shuffle(order)
        relabel = {old: new for new, old in enumerate(order)}
        self.points = [points[old] for old in order]
        kept = [f for f in faces if rng.random() > 0.15] or faces[:1]
        out = []
        for f in kept:
            f = [relabel[i] for i in f]
            if rng.random() < 0.1:
                f.reverse()
            k = rng.randrange(len(f))
            out.append(f[k:] + f[:k])
        rng.shuffle(out)
        if rng.random() < 0.2:                        # an unused point stretches the box
            extra = (grid(rng, -12, 12, 2), grid(rng, -12, 12, 2), grid(rng, -12, 12, 2))
            if extra not in self.points:
                self.points.append(extra)
        roll = rng.random()
        if roll < 0.03:
            out.append(rng.sample(range(len(self.points)), 2))         # too few vertices
        elif roll < 0.05:
            out[0] = out[0] + [out[0][0]]                               # a repeated vertex
        elif roll < 0.07:
            out[0] = out[0][:-1] + [len(self.points)]                   # out of range
        self.faces = out
        self.coord_index = []
        for f in out:
            self.coord_index += f + [-1]
        if rng.random() < 0.5:
            self.coord_index.pop()                    # the last -1 is optional
        concave = profile in CONCAVE
        self.convex = (rng.random() < 0.1) if concave else (rng.random() < 0.9)
        self.ccw = rng.random() < 0.7
        self.solid = rng.random() < 0.6
        self.crease = rng.choice([0.0, 0.0, 0.25, 0.5, 0.8, 1.0, 1.3, 1.6, 2.0, 2.6, 3.2, 5.0])
        nf, nc, npts = len(out), len(self.coord_index), len(self.points)
        corners = [i for i in self.coord_index]      # positions of the -1 markers too

        def index_list(count: int, per_vertex: bool) -> list[int]:
            if per_vertex:
                return [-1 if c < 0 else rng.randrange(count) for c in corners]
            return [rng.randrange(count) for _ in range(nf)]

        # Colours.
        pick = rng.random()
        self.color_kind = "none" if pick < 0.35 else ("Color" if pick < 0.7 else "ColorRGBA")
        self.cpv = rng.random() < 0.6
        self.color_index: list[int] = []
        alpha = self.color_kind == "ColorRGBA"
        if rng.random() < 0.5:
            count = rng.randint(2, 6)
            self.color_index = index_list(count, self.cpv)
        else:
            count = npts if self.cpv else nf
        if rng.random() < 0.05:
            count = max(0, count - 1)
        self.colors = [tuple(grid(rng, 0, 8, 8) for _ in range(4 if alpha else 3))
                       for _ in range(count)]
        # Normals.
        self.normals = None
        self.npv = rng.random() < 0.7
        self.normal_index: list[int] = []
        if rng.random() < 0.3:
            if rng.random() < 0.5:
                count = rng.randint(2, 6)
                self.normal_index = index_list(count, self.npv)
            else:
                count = npts if self.npv else nf
            self.normals = [random_unit(rng) for _ in range(count)]
            self.orient_normals(rng)
        # Texture coordinates.
        self.texcoords = None
        self.tex_index: list[int] = []
        if rng.random() < 0.4:
            if rng.random() < 0.5:
                count = rng.randint(2, 6)
                self.tex_index = index_list(count, True)
            else:
                count = npts
            if rng.random() < 0.05:
                count = max(0, count - 1)
            self.texcoords = [(grid(rng, -8, 16, 8), grid(rng, -8, 16, 8)) for _ in range(count)]

    def orient_normals(self, rng: random.Random) -> None:
        """Turn most authored normals toward the front of the first face using them."""
        faces = faces_of(self.coord_index)
        done: set[int] = set()
        k = 0
        for f, face in enumerate(faces):
            front = self.front_normal(face)
            slots = []
            if self.npv:
                for i in face:
                    slots.append(self.normal_index[k] if self.normal_index else i)
                    k += 1
                k += 1
            else:
                slots.append(self.normal_index[f] if self.normal_index and f < len(
                    self.normal_index) else f)
            for s in slots:
                if s in done or not (0 <= s < len(self.normals)) or front is None:
                    continue
                done.add(s)
                if xm.dot(self.normals[s], front) < 0 and rng.random() < 0.95:
                    self.normals[s] = tuple(-x for x in self.normals[s])

    def front_normal(self, face: list[int]):
        if len(face) < 3 or any(not (0 <= i < len(self.points)) for i in face):
            return None
        rh = newell_normal([self.points[i] for i in face])
        if xm.norm(rh) < 1e-9:
            return None
        rh = xm.normalize(rh)
        return rh if self.ccw else tuple(-x for x in rh)

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        attrs = (f' ccw="{b(self.ccw)}" solid="{b(self.solid)}" convex="{b(self.convex)}"'
                 f' creaseAngle="{self.crease!r}" colorPerVertex="{b(self.cpv)}"'
                 f' normalPerVertex="{b(self.npv)}"'
                 f' coordIndex="{encode("MFInt32", self.coord_index)}"')
        if self.color_index:
            attrs += f' colorIndex="{encode("MFInt32", self.color_index)}"'
        if self.normal_index:
            attrs += f' normalIndex="{encode("MFInt32", self.normal_index)}"'
        if self.tex_index:
            attrs += f' texCoordIndex="{encode("MFInt32", self.tex_index)}"'
        inner = f'<Coordinate point="{encode("MFVec3f", self.points)}"/>'
        if self.color_kind == "Color":
            inner += f'<Color color="{encode("MFColor", self.colors)}"/>'
        elif self.color_kind == "ColorRGBA":
            inner += f'<ColorRGBA color="{encode("MFColorRGBA", self.colors)}"/>'
        if self.normals is not None:
            inner += f'<Normal vector="{encode("MFVec3f", self.normals)}"/>'
        if self.texcoords is not None:
            inner += f'<TextureCoordinate point="{encode("MFVec2f", self.texcoords)}"/>'
        return f"<IndexedFaceSet{attrs}>{inner}</IndexedFaceSet>"

    # ---- prediction

    def valid_faces(self) -> bool:
        faces = faces_of(self.coord_index)
        n = len(self.points)
        for face in faces:
            if len(face) < 3 or len(set(face)) != len(face) or any(i >= n for i in face):
                return False
            pts = [self.points[i] for i in face]
            if self.front_normal(face) is None:
                return False
            if self.convex and polygon_concave(pts):
                return False
        for a in range(len(faces)):
            for b in range(a + 1, len(faces)):
                if len(set(faces[a]) & set(faces[b])) >= 3:
                    return False
        return True

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="faces")
        if not self.valid_faces():
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        if self.color_kind == "none":
            p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        faces = faces_of(self.coord_index)
        fronts = [self.front_normal(f) for f in faces]
        areas = [xm.norm(newell_normal([self.points[i] for i in f])) / 2 for f in faces]
        sharing: dict[int, list[int]] = {}
        for f, face in enumerate(faces):
            for i in face:
                sharing.setdefault(i, []).append(f)
        used = sorted({i for f in faces for i in f})
        boxes = [bounding_box_texcoords([self.points[i] for i in used]),
                 bounding_box_texcoords(self.points)]
        k = 0
        for f, face in enumerate(faces):
            front_order = face if self.ccw else list(reversed(face))
            values_at = {}
            for i in face:
                values = {"normal": self.normal_at(f, i, k, faces, fronts, areas, sharing)}
                if self.color_kind != "none":
                    values["color"] = self.color_at(f, i, k)
                values["texcoord"] = self.texcoord_at(i, k, boxes)
                values_at[i] = values
                k += 1
            k += 1
            p.primitives.append(Primitive(
                [Corner(self.points[i], values_at[i]) for i in front_order], "faces", MUST))
        return p

    def normal_at(self, f, i, k, faces, fronts, areas, sharing):
        front = fronts[f]
        if self.normals is not None:
            if self.npv:
                if self.normal_index and not matches_markers(self.normal_index, self.coord_index):
                    return None
                slot, rule = (self.normal_index[k] if self.normal_index else i), "normal-vertex"
            else:
                if self.normal_index and len(self.normal_index) < len(faces):
                    return None
                slot, rule = (self.normal_index[f] if self.normal_index else f), "normal-face"
            if not (0 <= slot < len(self.normals)) or xm.dot(self.normals[slot], front) <= 0:
                return None
            return exact(self.normals[slot], tol=1e-4), rule, ()
        if not self.npv:
            return exact(front, tol=1e-4), "face-normal", ()
        if self.crease == 0.0:
            return exact(front, tol=1e-4), "flat-normal", ()
        around = sharing[i]

        def angle(a, b):
            return math.acos(max(-1.0, min(1.0, xm.dot(fronts[a], fronts[b]))))

        near = lambda a, b: angle(a, b) < self.crease
        for a in around:
            for b in around:
                if a < b and abs(angle(a, b) - self.crease) < 1e-3:
                    return None
        group = [g for g in around if near(f, g)]
        rest = [g for g in around if g not in group]
        if any(not near(a, b) for a in group for b in group) or \
                any(near(a, b) for a in group for b in rest):
            return None                               # creaseAngle does not split cleanly
        if len(group) == 1:
            return exact(front, tol=1e-4), "flat-normal", ()
        means = []
        for weight in ("unit", "area", "angle"):
            total = (0.0, 0.0, 0.0)
            for g in group:
                w = 1.0
                if weight == "area":
                    w = areas[g]
                elif weight == "angle":
                    face = faces[g]
                    j = face.index(i)
                    w = angle_at(self.points[i], self.points[face[j - 1]],
                                 self.points[face[(j + 1) % len(face)]])
                total = xm.add(total, xm.scale(fronts[g], w))
            if xm.norm(total) < 1e-6:
                return None
            means.append(xm.normalize(total))
        return one_of(*means, tol=1e-4), "crease-normal", ()

    def color_at(self, f, i, k):
        if self.cpv:
            if self.color_index and not matches_markers(self.color_index, self.coord_index):
                return None
            slot = self.color_index[k] if self.color_index else i
            rule = "color-vertex"
        else:
            if self.color_index and len(self.color_index) < len(faces_of(self.coord_index)):
                return None
            slot = self.color_index[f] if self.color_index else f
            rule = "color-face"
        if not (0 <= slot < len(self.colors)):
            return None
        c = self.colors[slot]
        rgba = (*c, 1.0) if self.color_kind == "Color" else c
        return exact(rgba, tol=1e-5), rule, ()

    def texcoord_at(self, i, k, boxes):
        if self.texcoords is not None:
            if self.tex_index and not matches_markers(self.tex_index, self.coord_index):
                return None
            slot = self.tex_index[k] if self.tex_index else i
            if not (0 <= slot < len(self.texcoords)):
                return None
            return exact(self.texcoords[slot], tol=1e-5, scale=2.0), "texcoord-node", ()
        values = [box[self.points[i]] for box in boxes if box and self.points[i] in box]
        if not values:
            return None
        return one_of(*values, tol=1e-5), "default-texcoord", ()


MODELS = [IndexedFaceSet]

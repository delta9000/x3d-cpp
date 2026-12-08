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
    SurfacePart,
    angle_at,
    face_normal,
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


# ------------------------------------------------------------ ElevationGrid

GRID_RULES = {
    "triangles": Rule(
        "13.3.4", "Each quadrilateral of the grid is two triangles split along the seam from its "
        "initial vertex P[i,j] to the opposite one, facing +Y with ccw TRUE and -Y with ccw "
        "FALSE; P[i,j] = (xSpacing i, height[i + j xDimension], zSpacing j)."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "flat-normal": Rule(
        "13.3.4", "With creaseAngle 0 a generated normal is its triangle's front normal, or its "
        "quadrilateral's where the quadrilateral is not planar.", "reading"),
    "face-normal": Rule(
        "13.3.4", "With normalPerVertex FALSE and no normal node, a generated normal is its "
        "triangle's or its quadrilateral's front normal.", "reading"),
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


def _clusters_mean(normals, weights, members, focus, crease):
    """The mean of the members' normals within crease of focus, or None when the
    crease does not split them into a clean group."""
    def angle(a, b):
        return math.acos(max(-1.0, min(1.0, xm.dot(normals[a], normals[b]))))
    for a in members:
        for b in members:
            if a < b and abs(angle(a, b) - crease) < 1e-3:
                return None
    group = [g for g in members if angle(focus, g) < crease]
    rest = [g for g in members if g not in group]
    if any(angle(a, b) >= crease for a in group for b in group) or \
            any(angle(a, b) < crease for a in group for b in rest):
        return None
    out = []
    for w in weights:
        total = (0.0, 0.0, 0.0)
        for g in group:
            total = xm.add(total, xm.scale(normals[g], w(g)))
        if xm.norm(total) < 1e-9:
            return None
        out.append(xm.normalize(total))
    return out


class ElevationGrid(MeshModel):
    node = "ElevationGrid"
    rules = GRID_RULES
    covers = ("height", "xDimension", "zDimension", "xSpacing", "zSpacing", "ccw", "solid",
              "creaseAngle", "color", "colorPerVertex", "normal", "normalPerVertex", "texCoord")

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

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        attrs = (f' xDimension="{self.x_dim}" zDimension="{self.z_dim}"'
                 f' xSpacing="{self.x_spacing!r}" zSpacing="{self.z_spacing!r}"'
                 f' height="{encode("MFFloat", self.heights)}" ccw="{b(self.ccw)}"'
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
        return f"<ElevationGrid{attrs}>{inner}</ElevationGrid>"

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
        for j in range(zd - 1):
            for i in range(xd - 1):
                q = len(quads)
                quads.append([v(i, j), v(i, j + 1), v(i + 1, j + 1), v(i + 1, j)])
                tris.append(([v(i, j), v(i, j + 1), v(i + 1, j + 1)], q))
                tris.append(([v(i, j), v(i + 1, j + 1), v(i + 1, j)], q))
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
                if slot >= len(self.normals) or xm.dot(self.normals[slot], tri_n[t]) <= 0:
                    return None
                return exact(self.normals[slot], tol=1e-4), rule, ()
            if not self.npv:
                return one_of(tri_n[t], quad_n[q], tol=1e-4), "face-normal", ()
            if self.crease == 0.0:
                return one_of(tri_n[t], quad_n[q], tol=1e-4), "flat-normal", ()
            by_tri = _clusters_mean(
                tri_n, [lambda g: 1.0, lambda g: tri_area[g],
                        lambda g: corner_angle(tris[g][0], k)], at_tri[k], t, self.crease)
            by_quad = _clusters_mean(
                quad_n, [lambda g: 1.0, lambda g: quad_area[g],
                         lambda g: corner_angle(quads[g], k)], at_quad[k], q, self.crease)
            if by_tri is None or by_quad is None:
                return None
            return one_of(*by_tri, *by_quad, tol=1e-4), "crease-normal", ()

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
            p.primitives.append(Primitive(corners, "triangles", MUST))
        return p


MODELS.append(ElevationGrid)


# ---------------------------------------------------------------- Extrusion

EXTRUSION_RULES = {
    "sides": Rule(
        "13.3.5.3", "Consecutive spine points join corresponding crossSection vertices by the "
        "quadrilateral spine[i](cs[j], cs[j+1]), spine[i+1](cs[j+1], cs[j]), facing by that "
        "order and ccw (13.3.5.6). A crossSection vertex is scaled, rotated by its "
        "orientation value within its spine-aligned cross-section plane (SCP) and placed at "
        "its spine point; the SCP's Y axis runs from the previous to the next spine point, "
        "its Z axis is the cross product of the two spine segments, flipped when it opposes "
        "the previous Z axis, and X = Y x Z."),
    "spine-closed": Rule(
        "13.3.5.3", "On a closed spine the first and last points share one SCP, with Y along "
        "spine[1] - spine[n-2] and Z = (spine[1] - spine[0]) x (spine[n-2] - spine[0])."),
    "spine-straight-run": Rule(
        "13.3.5.4.3", "Where the three points of a Z axis are collinear the previous point's Z "
        "axis is used; before the first defined Z axis, that one."),
    "spine-collinear": Rule(
        "13.3.5.4.3", "On a wholly collinear spine every SCP is the rotation taking +Y to the "
        "first segment, or 180 degrees about Z when that points along -Y."),
    "spine-coincident": Rule(
        "13.3.5.4.4", "Coincident consecutive spine points count as one point for their SCPs "
        "and are joined by quadrilaterals as usual."),
    "value-count": Rule(
        "13.3.5.4.2", "A single scale or orientation value applies at every spine point; "
        "values beyond the number of spine points are ignored."),
    "begin-cap": Rule(
        "13.3.5.6", "With beginCap TRUE the crossSection placed at the first spine point, "
        "closed when it is open, is a planar polygon facing -Y of its SCP when the "
        "crossSection runs counter-clockwise seen from +Y and ccw is TRUE."),
    "end-cap": Rule(
        "13.3.5.6", "With endCap TRUE the crossSection placed at the last spine point, closed "
        "when it is open, is a planar polygon facing +Y of its SCP when the crossSection runs "
        "counter-clockwise seen from +Y and ccw is TRUE."),
    "sides-nonplanar": Rule(
        "13.2.2", "A side quadrilateral that is not planar is drawn as two triangles on its "
        "corners, split along either diagonal (13.2.2 leaves non-planar polygons "
        "undefined); its normals are left open.", "reading"),
    "no-result": Rule(
        "13.3.5.4.5", "With fewer than two distinct spine points nothing is drawn."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "no-color": Rule("13.3.5.1", "Extrusion has no color field, so the mesh carries no colours."),
    "flat-normal": Rule(
        "11.2.3", "With creaseAngle 0 a side's generated normal is its quadrilateral's unit "
        "front normal."),
    "crease-normal": Rule(
        "11.2.3", "A smoothed side normal averages the front normals of the side faces at the "
        "vertex's position (across a closed seam too) within creaseAngle of the corner's "
        "face, by unit, area or angle weight; a cap within creaseAngle may join the "
        "average.", "reading"),
    "cap-normal": Rule(
        "13.3.5.6", "A cap's normals are its unit front normal, the Y axis of its SCP as "
        "rotated by the orientation value."),
    "side-texcoord": Rule(
        "13.3.5.6", "A side vertex has (u, v): u from 0 at the first crossSection point to 1 at "
        "the last, v from 0 at the first spine point to 1 at the last, each in proportion to "
        "length along the curve or to the point's index.", "reading"),
    "cap-texcoord": Rule(
        "13.3.5.6", "A cap vertex has ((x - xmin) / d, (z - zmin) / d) from its crossSection "
        "point, d the larger of the crossSection's X and Z extents.", "reading"),
    "undefined": Rule(
        "13.3.5.4.2", "More than one but fewer scale or orientation values than spine points, "
        "an SCP axis the clause does not settle (a spine doubling back, a Z axis "
        "perpendicular to the previous one, a closed spine whose ends disagree), a "
        "self-intersecting, zero-area or (under convex TRUE) concave polygon, and vertices "
        "too close to tell apart leave the result undefined.", "open"),
}


def _circle(n, r=1.5):
    return [(r * math.cos(2 * math.pi * k / n), r * math.sin(2 * math.pi * k / n))
            for k in range(n + 1)]


# (x, z) curves. Closed ones repeat their first point.
CROSS_SECTIONS = {
    "square": [(1, 1), (1, -1), (-1, -1), (-1, 1), (1, 1)],
    "triangle": [(0, 2), (2, -1), (-2, -1), (0, 2)],
    "hexagon": _circle(6),
    "octagon": _circle(8),
    "L": [(0, 0), (2, 0), (2, 1), (1, 1), (1, 2), (0, 2), (0, 0)],
    "arc": [(math.cos(math.pi * k / 4), math.sin(math.pi * k / 4)) for k in range(5)],
    "zigzag": [(-2, 0), (-1, 2), (0, 1), (1, 2), (2, 0)],
    "open-square": [(1, 1), (1, -1), (-1, -1), (-1, 1)],
}

SPINE_DIRECTIONS = [(0, 1, 0), (0, -1, 0), (1, 0, 0), (0, 0, -1), (1, 1, 0), (0, 1, 1),
                    (1, 1, 1), (-1, 2, 0), (1, 0, -1), (0, -1, 1)]
WALK_STEPS = [(0, 2, 0), (2, 0, 0), (0, 0, 2), (1, 2, 0), (0, 2, 1), (2, 1, 0), (1, 1, 1),
              (-1, 2, 0), (0, 2, -1), (2, 0, 1), (-2, 0, 0), (0, 0, -2)]
CLOSED_LOOPS = [
    [(0, 0, 0), (4, 0, 0), (4, 0, 4), (0, 0, 4), (0, 0, 0)],
    [(0, 0, 0), (4, 0, 0), (2, 0, 3), (0, 0, 0)],
    [(0, 0, 0), (3, 0, 0), (3, 3, 0), (3, 3, 3), (0, 3, 3), (0, 0, 3), (0, 0, 0)],
    [(0, 0, 0), (4, 1, 0), (4, 2, 4), (0, 1, 4), (0, 0, 0)],
]


def _signed_area_xz(points):
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])) / 2


def _permute_axes(rng: random.Random):
    order = list(range(3))
    rng.shuffle(order)
    signs = [rng.choice([-1, 1]) for _ in range(3)]
    return lambda p: tuple(signs[k] * p[order[k]] for k in range(3))


def _segments_cross(a, b, c, d) -> bool:
    """Do segments ab and cd of a plane (2D points) touch or cross?"""
    def orient(p, q, r):
        v = (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])
        return 0 if abs(v) < 1e-12 else (1 if v > 0 else -1)

    def on(p, q, r):
        return (min(p[0], q[0]) - 1e-12 <= r[0] <= max(p[0], q[0]) + 1e-12 and
                min(p[1], q[1]) - 1e-12 <= r[1] <= max(p[1], q[1]) + 1e-12)
    o1, o2, o3, o4 = orient(a, b, c), orient(a, b, d), orient(c, d, a), orient(c, d, b)
    if o1 != o2 and o3 != o4 and 0 not in (o1, o2, o3, o4):
        return True
    return ((o1 == 0 and on(a, b, c)) or (o2 == 0 and on(a, b, d)) or
            (o3 == 0 and on(c, d, a)) or (o4 == 0 and on(c, d, b)))


def polygon_simple(points: list[tuple]) -> bool:
    """A planar polygon whose edges meet only at shared corners."""
    n = newell_normal(points)
    if xm.norm(n) < 1e-12:
        return False
    k = max(range(3), key=lambda i: abs(n[i]))
    flat = [tuple(p[i] for i in range(3) if i != k) for p in points]
    m = len(flat)
    for i in range(m):
        for j in range(i + 1, m):
            if j == i + 1 or (i == 0 and j == m - 1):
                continue
            if _segments_cross(flat[i], flat[(i + 1) % m], flat[j], flat[(j + 1) % m]):
                return False
    return True


def _planar(points: list[tuple]) -> bool:
    n = newell_normal(points)
    size = max(xm.norm(xm.sub(a, b)) for a in points for b in points)
    if xm.norm(n) < 1e-12 * max(size, 1.0) ** 2:
        return False
    n = xm.normalize(n)
    c = xm.scale(tuple(sum(p[k] for p in points) for k in range(3)), 1.0 / len(points))
    return all(abs(xm.dot(xm.sub(p, c), n)) <= 1e-7 * max(size, 1.0) for p in points)


def _rotation_to(v):
    """The rotation taking +Y to direction v, as the images of the X, Y and Z axes."""
    d = xm.normalize(v)
    if abs(d[0]) < 1e-12 and abs(d[2]) < 1e-12:
        if d[1] > 0:
            return (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)
        return (-1.0, 0.0, 0.0), (0.0, -1.0, 0.0), (0.0, 0.0, 1.0)   # 180 degrees about Z
    axis = xm.normalize(_cross((0.0, 1.0, 0.0), d))
    q = xm.quat((*axis, math.acos(max(-1.0, min(1.0, d[1])))))
    return xm.rotate(q, (1.0, 0.0, 0.0)), d, xm.rotate(q, (0.0, 0.0, 1.0))


def scp_frames(spine: list[tuple]):
    """The SCP of every spine point by 13.3.5.3 and 13.3.5.4, as ((X, Y, Z), rules)
    per point; or ("none", None) for no result, ("undefined", None) where the
    clause leaves an axis unsettled."""
    n = len(spine)
    uniq, owner = [], []
    for p in spine:
        if not uniq or p != uniq[-1]:
            uniq.append(p)
        owner.append(len(uniq) - 1)
    if len(set(uniq)) < 2:
        return "none", None
    coincident = [owner.count(owner[i]) > 1 for i in range(n)]
    s0, v2 = uniq[0], xm.sub(uniq[1], uniq[0])
    if all(xm.norm(_cross(xm.sub(q, s0), v2)) <= 1e-12 for q in uniq):
        frame = _rotation_to(v2)
        return [(frame, {"spine-collinear"} | ({"spine-coincident"} if coincident[i] else set()))
                for i in range(n)], None
    m = len(uniq)
    closed = m >= 3 and uniq[0] == uniq[-1]
    ys = [None] * m
    for k in range(1, m - 1):
        ys[k] = xm.sub(uniq[k + 1], uniq[k - 1])
    if closed:
        ys[0] = ys[m - 1] = xm.sub(uniq[1], uniq[m - 2])
    else:
        ys[0], ys[m - 1] = xm.sub(uniq[1], uniq[0]), xm.sub(uniq[m - 1], uniq[m - 2])
    if any(xm.norm(y) < 1e-9 for y in ys):
        return "undefined", None

    def raw_z(k):
        if k in (0, m - 1):
            a, b = xm.sub(uniq[1], uniq[0]), xm.sub(uniq[m - 2], uniq[0])
        else:
            a, b = xm.sub(uniq[k + 1], uniq[k]), xm.sub(uniq[k - 1], uniq[k])
        z = _cross(a, b)
        size = xm.norm(a) * xm.norm(b)
        if xm.norm(z) <= 1e-12 * size:
            return None                                 # collinear
        if xm.norm(z) < 1e-6 * size:
            raise ValueError("nearly collinear")
        return z

    try:
        raws = [raw_z(k) if (closed or 0 < k < m - 1) else None for k in range(m)]
    except ValueError:
        return "undefined", None
    zs = [None] * m
    straight = [False] * m
    if closed:
        if raws[0] is None:
            return "undefined", None
        zs[0] = raws[0]
    else:
        first = next((z for z in raws[1:m - 1] if z is not None), None)
        if first is None:
            return "undefined", None                    # cannot happen: not collinear
        zs[0] = first
        straight[0] = raws[1] is None
    for k in range(1, m - 1):
        z = raws[k]
        if z is None:
            zs[k], straight[k] = zs[k - 1], True
            continue
        d = xm.dot(z, zs[k - 1])
        if abs(d) < 1e-6 * xm.norm(z) * xm.norm(zs[k - 1]):
            return "undefined", None                    # flip unsettled
        zs[k] = z if d > 0 else tuple(-c for c in z)
    if closed:
        if xm.dot(zs[m - 2], zs[0]) <= 0:
            return "undefined", None                    # the shared SCP disagrees with step 7
        zs[m - 1] = zs[0]
    else:
        zs[m - 1], straight[m - 1] = zs[m - 2], straight[m - 2]
    frames = []
    for k in range(m):
        y, z = xm.normalize(ys[k]), xm.normalize(zs[k])
        if abs(xm.dot(y, z)) > 1e-6:
            return "undefined", None
        frames.append((xm.normalize(_cross(y, z)), y, z))
    out = []
    for i in range(n):
        k = owner[i]
        rules = set()
        if closed and k in (0, m - 1):
            rules.add("spine-closed")
        if straight[k]:
            rules.add("spine-straight-run")
        if coincident[i]:
            rules.add("spine-coincident")
        out.append((frames[k], rules))
    return out, None


class Extrusion(MeshModel):
    node = "Extrusion"
    rules = EXTRUSION_RULES
    covers = ("crossSection", "spine", "scale", "orientation", "beginCap", "endCap", "ccw",
              "solid", "convex", "creaseAngle")
    position_tol = 1e-4

    def configure(self, rng: random.Random) -> None:
        name = rng.choice(list(CROSS_SECTIONS))
        cs = [(float(x), float(z)) for x, z in CROSS_SECTIONS[name]]
        if _signed_area_xz(cs) > 0:                   # make it counter-clockwise from +Y
            cs.reverse()
        if rng.random() < 0.25:
            cs.reverse()
        k = rng.choice([0.5, 1.0, 1.0, 1.5])
        off = (grid(rng, -2, 2, 2), grid(rng, -2, 2, 2)) if rng.random() < 0.2 else (0.0, 0.0)
        self.cross = [(xm.f32(x * k + off[0]), xm.f32(z * k + off[1])) for x, z in cs]
        self.cross_name = name
        # Spine.
        kind = rng.choice(["straight", "straight", "walk", "walk", "walk", "closed"])
        if kind == "straight":
            d = rng.choice(SPINE_DIRECTIONS)
            p = (grid(rng, -2, 2, 2), grid(rng, -2, 2, 2), grid(rng, -2, 2, 2))
            spine = [p]
            for _ in range(rng.randint(1, 3)):
                step = rng.choice([1.0, 2.0, 3.0])
                p = tuple(a + step * b for a, b in zip(p, d))
                spine.append(p)
        elif kind == "walk":
            p = (0.0, 0.0, 0.0)
            spine = [p]
            prev = None
            for _ in range(rng.randint(2, 4)):
                step = rng.choice([s for s in WALK_STEPS if prev is None or
                                   tuple(-c for c in s) != prev])
                if rng.random() < 0.3 and prev is not None:
                    step = prev                       # a straight run
                p = tuple(a + b for a, b in zip(p, step))
                spine.append(p)
                prev = step
            move = _permute_axes(rng)
            spine = [move(q) for q in spine]
        else:
            move = _permute_axes(rng)
            spine = [move(q) for q in rng.choice(CLOSED_LOOPS)]
        spine = [tuple(float(c) for c in q) for q in spine]
        if rng.random() < 0.2:
            i = rng.randrange(len(spine))
            spine.insert(i, spine[i])                 # coincident points
        if rng.random() < 0.03:
            spine = [spine[0]] * rng.randint(1, 2)    # no result
        self.spine = spine
        n = len(spine)

        def values(make, default_ok=True):
            r = rng.random()
            if r < 0.25 and default_ok:
                return None
            if r < 0.5:
                return [make()]
            if r < 0.9:
                return [make() for _ in range(n)]
            if r < 0.95:
                return [make() for _ in range(n + 2)]
            return [make() for _ in range(max(2, n - 1))]

        def make_scale():
            if rng.random() < 0.6:
                s = rng.choice([0.5, 1.0, 1.5, 2.0])
                return (s, s)
            return (rng.choice([0.5, 1.0, 1.5, 2.0]), rng.choice([0.5, 1.0, 1.5, 2.0]))

        def make_rotation():
            if rng.random() < 0.6:
                axis, angle = (0.0, 1.0, 0.0), rng.randint(-8, 8) * math.pi / 8
            else:
                axis = xm.normalize(rng.choice([(1, 0, 0), (0, 0, 1), (1, 1, 0), (0, 1, 1)]))
                angle = rng.randint(-4, 4) * math.pi / 12
            return tuple(xm.f32(c) for c in (*axis, angle))

        self.scales = values(make_scale)
        self.orientations = values(make_rotation)
        concave = name in ("L", "zigzag")
        self.convex = (rng.random() < 0.15) if concave else (rng.random() < 0.85)
        self.begin_cap = rng.random() < 0.7
        self.end_cap = rng.random() < 0.7
        self.ccw = rng.random() < 0.7
        self.solid = rng.random() < 0.6
        self.crease = rng.choice([0.0, 0.0, 0.0, 0.3, 0.6, 0.9, 1.2, 1.6, 2.0, 3.2])

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        attrs = (f' crossSection="{encode("MFVec2f", self.cross)}"'
                 f' spine="{encode("MFVec3f", self.spine)}"'
                 f' beginCap="{b(self.begin_cap)}" endCap="{b(self.end_cap)}"'
                 f' ccw="{b(self.ccw)}" solid="{b(self.solid)}" convex="{b(self.convex)}"'
                 f' creaseAngle="{self.crease!r}"')
        if self.scales is not None:
            attrs += f' scale="{encode("MFVec2f", self.scales)}"'
        if self.orientations is not None:
            attrs += f' orientation="{encode("MFRotation", self.orientations)}"'
        return f"<Extrusion{attrs}/>"

    # ---- prediction

    def pick(self, given, default, i):
        """The value at spine point i, the rule it adds, or None when undefined."""
        if given is None:
            return default, set()
        n = len(self.spine)
        if len(given) == 1:
            return given[0], ({"value-count"} if n > 1 else set())
        if len(given) >= n:
            return given[i], ({"value-count"} if len(given) > n else set())
        return None, set()

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="sides")
        frames, _ = scp_frames(self.spine)
        if frames == "none":
            p.extra_rule = "no-result"
            return p
        n, m = len(self.spine), len(self.cross)
        if frames == "undefined" or any(
                self.pick(v, None, 0)[0] is None and v is not None
                for v in (self.scales, self.orientations)):
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        # Place every crossSection point.
        rows, row_rules = [], []
        for i in range(n):
            (fx, fy, fz), rules = frames[i]
            (sx, sz), r1 = self.pick(self.scales, (1.0, 1.0), i)
            rot, r2 = self.pick(self.orientations, (0.0, 0.0, 1.0, 0.0), i)
            q = xm.quat(rot)
            row = []
            for x, z in self.cross:
                local = xm.rotate(q, (sx * x, 0.0, sz * z))
                world = xm.add(self.spine[i], xm.add(xm.add(xm.scale(fx, local[0]),
                                                            xm.scale(fy, local[1])),
                                                     xm.scale(fz, local[2])))
                row.append(world)
            rows.append(row)
            row_rules.append(rules | r1 | r2)
        if not self.canonical(rows):
            p.open_rule = "undefined"
            return p
        sides = self.side_faces(rows, row_rules)
        caps = self.cap_faces(rows, row_rules)
        self.mark_overlaps(sides + caps)
        u_len, u_idx = self.fractions([(x, 0.0, z) for x, z in self.cross])
        v_len, v_idx = self.fractions(self.spine)
        for face in sides:
            corners = []
            for same, pos in zip(face["merged"], face["points"]):
                values = {"normal": self.side_normal(face, pos, sides, caps)}
                uvs = set()
                for i, j in same:
                    us = {u_len[j], u_idx[j]} if u_len else {u_idx[j]}
                    vs = {v_len[i], v_idx[i]} if v_len else {v_idx[i]}
                    uvs |= {(u, v) for u in us for v in vs}
                values["texcoord"] = (one_of(*sorted(uvs), tol=1e-5), "side-texcoord", ())
                if face["presence"] != MUST and face["rule"] == "undefined":
                    values = {"normal": None, "texcoord": None}
                corners.append(Corner(pos, values))
            p.primitives.append(Primitive(corners, face["rule"], face["presence"],
                                          face["also"]))
        xs = [x for x, _ in self.cross]
        zs = [z for _, z in self.cross]
        d = max(max(xs) - min(xs), max(zs) - min(zs))
        for face in caps:
            corners = []
            for j, pos in zip(face["ids"], face["points"]):
                if face["presence"] != MUST:
                    corners.append(Corner(pos, {"normal": None, "texcoord": None}))
                    continue
                x, z = self.cross[j]
                corners.append(Corner(pos, {
                    "normal": (exact(face["normal"], tol=2e-4), "cap-normal", ()),
                    "texcoord": (exact(((x - min(xs)) / d, (z - min(zs)) / d), tol=1e-5),
                                 "cap-texcoord", ())}))
            p.primitives.append(Primitive(corners, face["rule"], face["presence"],
                                          face["also"]))
        return p

    def mark_overlaps(self, faces) -> None:
        """Two faces sharing three corners (a spine folding the surface onto itself)
        cannot be told apart by their triangles: neither is compared."""
        live = [f for f in faces if f["presence"] == MUST]
        for a in range(len(live)):
            for b in range(a + 1, len(live)):
                if len(set(live[a]["points"]) & set(live[b]["points"])) >= 3:
                    for f in (live[a], live[b]):
                        f["rule"], f["presence"], f["planar"] = "undefined", MAY, False
                        f["bad"] = True

    def canonical(self, rows) -> bool:
        """Snap coincident predicted points onto one tuple; refuse points closer than
        the comparison can tell apart."""
        points = sorted({q for row in rows for q in row})
        merged: dict[tuple, tuple] = {}
        cell = 1e-2
        buckets: dict[tuple, list[tuple]] = {}
        for q in points:
            key = tuple(int(math.floor(c / cell)) for c in q)
            near = None
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    for dz in (-1, 0, 1):
                        for r in buckets.get((key[0] + dx, key[1] + dy, key[2] + dz), ()):
                            dist = xm.norm(xm.sub(q, r))
                            if dist < 1e-9:
                                near = r
                            elif dist < 1e-2:
                                return False
            if near is None:
                buckets.setdefault(key, []).append(q)
                merged[q] = q
            else:
                merged[q] = near
        for row in rows:
            row[:] = [merged[q] for q in row]
        return True

    def fractions(self, curve):
        """Each point's share of the curve's length, or None for a zero-length curve,
        and its share by index."""
        lengths = [0.0]
        for a, b in zip(curve, curve[1:]):
            lengths.append(lengths[-1] + xm.norm(xm.sub(b, a)))
        total = lengths[-1]
        by_index = [k / (len(curve) - 1) for k in range(len(curve))]
        return ([s / total for s in lengths] if total > 0 else None), by_index

    def front(self, points):
        rh = xm.normalize(newell_normal(points))
        return rh

    def side_faces(self, rows, row_rules):
        faces = []
        n, m = len(rows), len(rows[0])
        for i in range(n - 1):
            for j in range(m - 1):
                ids = [(i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)]
                if not self.ccw:
                    ids.reverse()
                faces.append(self.face(ids, [rows[a][b] for a, b in ids],
                                       {"sides"} | row_rules[i] | row_rules[i + 1]))
        return faces

    def face(self, ids, points, rules):
        """A polygon's prediction record, from its corners in front order."""
        distinct = []
        for k, q in enumerate(points):
            if q != points[k - 1] or len(points) == 1:
                distinct.append(k)
        # Every corner merged into a kept one: a collapsed corner's values may be
        # either corner's.
        merged = [[ids[k] for k in range(len(ids)) if points[k] == points[d]] for d in distinct]
        ids = [ids[k] for k in distinct]
        points = [points[k] for k in distinct]
        rule = "sides" if "sides" in rules else sorted(rules)[0]
        also = tuple(sorted(rules - {rule}))
        rec = {"ids": ids, "merged": merged, "points": points, "rule": rule, "also": also, "presence": MUST,
               "normal": None, "planar": False, "area": 0.0, "bad": False}
        size = max(xm.norm(xm.sub(a, b)) for a in points for b in points)
        if len(set(points)) < 3 or xm.norm(newell_normal(points)) < 1e-5 * size * size:
            rec["presence"] = MAY                     # zero area: may be dropped
            far = max(xm.norm(face_normal(points[0], a, b)) for a in points for b in points)
            if far > 1e-5 * size * size:              # not a line: a bow-tie
                rec["rule"], rec["bad"] = "undefined", True
            return rec
        rec["area"] = xm.norm(newell_normal(points)) / 2
        if len(points) == 4 and not _planar(points):
            tris = [(0, 1, 2), (0, 2, 3), (1, 2, 3), (1, 3, 0)]
            n = newell_normal(points)
            if all(xm.dot(face_normal(*[points[t] for t in tri]), n) > 1e-9 for tri in tris):
                rec["rule"], rec["also"] = "sides-nonplanar", tuple(sorted(rules))
            else:
                rec["rule"], rec["presence"], rec["bad"] = "undefined", MAY, True
            return rec
        if not polygon_simple(points) or (self.convex and polygon_concave(points)):
            rec["rule"], rec["presence"], rec["bad"] = "undefined", MAY, True
            return rec
        rec["planar"] = True
        rec["normal"] = self.front(points)
        return rec

    def cap_faces(self, rows, row_rules):
        caps = []
        closed = self.cross[0] == self.cross[-1]
        ids = list(range(len(self.cross) - 1 if closed else len(self.cross)))
        for on, i, rule in ((self.begin_cap, 0, "begin-cap"),
                            (self.end_cap, len(rows) - 1, "end-cap")):
            if not on:
                continue
            order = list(reversed(ids)) if rule == "begin-cap" else list(ids)
            if not self.ccw:
                order.reverse()
            rec = self.face(order, [rows[i][j] for j in order], {rule} | row_rules[i])
            if rec["presence"] == MUST and not rec["planar"]:
                rec["rule"], rec["presence"] = "undefined", MAY
            caps.append(rec)
        return caps

    def side_normal(self, face, pos, sides, caps):
        if not face["planar"]:
            return None
        if self.crease == 0.0:
            return exact(face["normal"], tol=2e-4), "flat-normal", ()
        if any(f["bad"] for f in sides if pos in f["points"]):
            return None
        around = [f for f in sides if f["area"] > 0 and pos in f["points"]]
        if any(not f["planar"] for f in around):
            return None

        def straight(f):                  # the vertex lies on a straight edge of f
            pts = f["points"]
            j = pts.index(pos)
            return angle_at(pos, pts[j - 1], pts[(j + 1) % len(pts)]) > math.pi - 1e-6
        if any(straight(f) for f in around):
            return None
        near_caps = [c for c in caps if c["planar"] and pos in c["points"]]
        k = around.index(face)

        def weights(group):
            def corner_angle(f):
                pts = f["points"]
                j = pts.index(pos)
                return angle_at(pos, pts[j - 1], pts[(j + 1) % len(pts)])
            return [lambda g: 1.0, lambda g: group[g]["area"],
                    lambda g: corner_angle(group[g])]

        normals = [f["normal"] for f in around]
        means = _clusters_mean(normals, weights(around), list(range(len(around))), k,
                               self.crease)
        if means is None:
            return None
        options = list(means)
        for cap in near_caps:
            angle = math.acos(max(-1.0, min(1.0, xm.dot(cap["normal"], face["normal"]))))
            if abs(angle - self.crease) < 1e-3:
                return None
            if angle < self.crease:
                group = around + [cap]
                with_cap = _clusters_mean([f["normal"] for f in group], weights(group),
                                          list(range(len(group))), k, self.crease)
                if with_cap is None:
                    return None
                options += with_cap
        return one_of(*options, tol=2e-4), "crease-normal", ()


MODELS.append(Extrusion)


# ---------------------------------------------------------------------- Box

BOX_RULES = {
    "faces": Rule(
        "13.3.1", "A Box is the six faces of the axis-aligned box from -size/2 to size/2, each "
        "facing outward."),
    "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
    "no-color": Rule("13.3.1", "Box has no color field, so the mesh carries no colours."),
    "face-normal": Rule(
        "13.3.1", "Each face's normals are its outward axis direction: the box's faces are "
        "flat and meet at right angles."),
    "face-texcoord": Rule(
        "13.3.1", "Each face carries the whole texture, upright as an image seen from outside "
        "with +Y up on the side faces, with -Z up from above on the top and +Z up from below "
        "on the bottom."),
    "undefined": Rule("13.3.1", "A size component of zero or less is an error.", "open"),
}

BOX_SIZES = [0.5, 1.0, 1.5, 2.0, 3.0]


class Box(MeshModel):
    node = "Box"
    rules = BOX_RULES
    covers = ("size", "solid")

    def configure(self, rng: random.Random) -> None:
        self.size = tuple(rng.choice(BOX_SIZES) for _ in range(3))
        if rng.random() < 0.03:
            k = rng.randrange(3)
            self.size = tuple(0.0 if i == k else c for i, c in enumerate(self.size))
        self.default_size = rng.random() < 0.1
        if self.default_size:
            self.size = (2.0, 2.0, 2.0)
        self.solid = rng.random() < 0.6

    def geometry_xml(self) -> str:
        size = "" if self.default_size else f' size="{encode("SFVec3f", self.size)}"'
        return f'<Box{size} solid="{str(self.solid).lower()}"/>'

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="faces")
        if min(self.size) <= 0:
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        h = [c / 2 for c in self.size]
        # Per face: outward axis, the image's right and up directions seen from outside.
        faces = [
            ((0, 0, 1), (1, 0, 0), (0, 1, 0)),      # front, +Z
            ((0, 0, -1), (-1, 0, 0), (0, 1, 0)),    # back, -Z
            ((1, 0, 0), (0, 0, -1), (0, 1, 0)),     # right, +X
            ((-1, 0, 0), (0, 0, 1), (0, 1, 0)),     # left, -X
            ((0, 1, 0), (1, 0, 0), (0, 0, -1)),     # top, +Y, -Z up
            ((0, -1, 0), (1, 0, 0), (0, 0, 1)),     # bottom, -Y, +Z up
        ]
        for out, right, up in faces:
            corners = []
            for s, t in ((0, 0), (1, 0), (1, 1), (0, 1)):          # counter-clockwise from outside
                pos = tuple(out[k] * h[k] + (2 * s - 1) * right[k] * h[k] +
                            (2 * t - 1) * up[k] * h[k] for k in range(3))
                corners.append(Corner(pos, {
                    "normal": (exact(tuple(float(c) for c in out), tol=1e-5), "face-normal", ()),
                    "texcoord": (exact((float(s), float(t)), tol=1e-5), "face-texcoord", ())}))
            p.primitives.append(Primitive(corners, "faces", MUST))
        return p


MODELS.append(Box)


# ------------------------------------------------- Cone, Cylinder, Sphere

ROUND_SIZES = [0.5, 1.0, 1.5, 2.0, 3.0]


def wrap_s(x: float, z: float, tol: float):
    """The side texture's S at (x, z): 0 at the back (-Z), growing counter-clockwise
    seen from above; both 0 and 1 on the seam; None on the axis."""
    if math.hypot(x, z) < 1e-3:
        return None
    s = (math.atan2(-x, -z) / (2 * math.pi)) % 1.0
    if abs(x) < tol and z < 0:
        return (0.0, 1.0)
    return (s,)


def _texcoord(ss, t, rule):
    if ss is None or t is None:
        return None
    return one_of(*[(s, t) for s in ss], tol=1e-4), rule, ()


def _round_rules(node: str, clause: str, parts: dict[str, str]) -> dict[str, Rule]:
    rules = {name: Rule(clause, text) for name, text in parts.items()}
    rules.update({
        "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
        "no-color": Rule(clause, f"{node} has no color field, so the mesh carries no colours."),
        "nothing-else": Rule(clause, "No triangle lies off the parts that exist."),
        "undefined": Rule(clause, "A size of zero or less is an error.", "open"),
    })
    return rules


class RoundModel(MeshModel):
    """A primitive whose tessellation the clause leaves to the browser."""

    def tol(self) -> float:
        return 1e-4 * max(1.0, *self.dims())

    def dims(self) -> tuple:
        raise NotImplementedError

    def start(self) -> MeshPrediction | None:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="nothing-else")
        if min(self.dims()) <= 0:
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        return p

    def disc(self, name, y, radius, up, tex):
        """A flat cap at height y facing up (+1) or down (-1)."""
        tol = self.tol()
        return SurfacePart(
            name, name,
            on=lambda q: abs(q[1] - y) < tol and math.hypot(q[0], q[2]) <= radius + tol,
            rim=lambda a, b: all(abs(math.hypot(q[0], q[2]) - radius) < tol for q in (a, b)),
            outward=lambda q: (0.0, float(up), 0.0),
            values=lambda q: {
                "normal": (exact((0.0, float(up), 0.0), tol=1e-4), "cap-normal", ()),
                "texcoord": (exact(tex(q), tol=1e-4), "cap-texcoord", ())},
            value_rules=("cap-normal", "cap-texcoord"))


CYLINDER_RULES = _round_rules("Cylinder", "13.3.3", {
    "side": "With side TRUE the triangles on the surface of radius `radius` between "
            "y = -height/2 and height/2 cover it once, facing away from the axis.",
    "top": "With top TRUE the triangles on the disc at y = height/2 cover it once, facing +Y.",
    "bottom": "With bottom TRUE the triangles on the disc at y = -height/2 cover it once, "
              "facing -Y.",
})
CYLINDER_RULES.update({
    "cap-normal": Rule("13.3.3", "A cap's normals are its axis direction, +Y on top and -Y "
                       "below."),
    "cap-texcoord": Rule(
        "13.3.3", "A cap vertex has the point of the texture square under it: top (x/2r + 1/2, "
        "-z/2r + 1/2), upright with the top tilted toward +Z; bottom (x/2r + 1/2, z/2r + 1/2), "
        "upright with the top tilted toward -Z."),
    "side-normal": Rule(
        "13.3.3", "A side normal is the surface's: the unit radial direction (the node is a "
        "mathematical surface drawn smooth).", "reading"),
    "side-texcoord": Rule(
        "13.3.3", "A side vertex has S growing counter-clockwise from above from 0 at the back "
        "(-Z) to 1, both on the seam, and T from 0 at the bottom to 1 at the top in "
        "proportion to height.", "reading"),
})


class Cylinder(RoundModel):
    node = "Cylinder"
    rules = CYLINDER_RULES
    covers = ("radius", "height", "side", "top", "bottom", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        self.height = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.radius = 0.0
        self.side = rng.random() < 0.85
        self.top = rng.random() < 0.75
        self.bottom = rng.random() < 0.75
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius, self.height)

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        return (f'<Cylinder radius="{self.radius!r}" height="{self.height!r}"'
                f' side="{b(self.side)}" top="{b(self.top)}" bottom="{b(self.bottom)}"'
                f' solid="{b(self.solid)}"/>')

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, h, tol = self.radius, self.height / 2, self.tol()
        if self.side:
            def values(q):
                rho = math.hypot(q[0], q[2])
                return {"normal": (exact((q[0] / rho, 0.0, q[2] / rho), tol=1e-3),
                                   "side-normal", ()),
                        "texcoord": _texcoord(wrap_s(q[0], q[2], tol), (q[1] + h) / (2 * h),
                                              "side-texcoord")}
            p.surface.append(SurfacePart(
                "side", "side",
                on=lambda q: abs(math.hypot(q[0], q[2]) - r) < tol and abs(q[1]) <= h + tol,
                rim=lambda a, b: abs(abs(a[1]) - h) < tol and abs(b[1] - a[1]) < tol,
                outward=lambda q: xm.normalize((q[0], 0.0, q[2])),
                values=values, value_rules=("side-normal", "side-texcoord")))
        if self.top:
            p.surface.append(self.disc("top", h, r, 1, lambda q: (
                q[0] / (2 * r) + 0.5, -q[2] / (2 * r) + 0.5)))
        if self.bottom:
            p.surface.append(self.disc("bottom", -h, r, -1, lambda q: (
                q[0] / (2 * r) + 0.5, q[2] / (2 * r) + 0.5)))
        return p


CONE_RULES = _round_rules("Cone", "13.3.2", {
    "side": "With side TRUE the triangles on the cone from the base circle of radius "
            "bottomRadius at y = -height/2 to the apex at height/2 cover it once, facing out.",
    "bottom": "With bottom TRUE the triangles on the base disc cover it once, facing -Y.",
})
CONE_RULES.update({
    "cap-normal": Rule("13.3.2", "The base's normals are -Y."),
    "cap-texcoord": Rule(
        "13.3.2", "A base vertex has (x/2r + 1/2, z/2r + 1/2), upright with the top rotated "
        "toward -Z."),
    "side-normal": Rule(
        "13.3.2", "A side normal away from the apex is the surface's: radial and tilted up by "
        "the half-angle (the node is a mathematical surface drawn smooth); at the apex it is "
        "open.", "reading"),
    "side-texcoord": Rule(
        "13.3.2", "A side vertex has S growing counter-clockwise from above from 0 at the back "
        "(-Z), both 0 and 1 on the seam, and T from 0 at the base to 1 at the apex in "
        "proportion to height; S at the apex is open.", "reading"),
})


class Cone(RoundModel):
    node = "Cone"
    rules = CONE_RULES
    covers = ("bottomRadius", "height", "side", "bottom", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        self.height = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.height = 0.0
        self.side = rng.random() < 0.85
        self.bottom = rng.random() < 0.75
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius, self.height)

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        return (f'<Cone bottomRadius="{self.radius!r}" height="{self.height!r}"'
                f' side="{b(self.side)}" bottom="{b(self.bottom)}" solid="{b(self.solid)}"/>')

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, h, tol = self.radius, self.height, self.tol()
        slant = math.hypot(r, h)

        def radius_at(y):                 # the cone's radius at height y
            return r * (h / 2 - y) / h

        def outward(q):
            rho = math.hypot(q[0], q[2])
            if rho < 1e-9:
                return (0.0, 1.0, 0.0)
            return (h / slant * q[0] / rho, r / slant, h / slant * q[2] / rho)

        if self.side:
            def values(q):
                apex = abs(q[1] - h / 2) < tol
                t = (q[1] + h / 2) / h
                return {"normal": None if apex else (exact(outward(q), tol=1e-3),
                                                     "side-normal", ()),
                        "texcoord": (None if apex else
                                     _texcoord(wrap_s(q[0], q[2], tol), t, "side-texcoord"))}
            p.surface.append(SurfacePart(
                "side", "side",
                on=lambda q: abs(q[1]) <= h / 2 + tol and
                abs(math.hypot(q[0], q[2]) - radius_at(q[1])) < tol * 2,
                rim=lambda a, b: all(abs(q[1] + h / 2) < tol for q in (a, b)),
                outward=outward, values=values, value_rules=("side-normal", "side-texcoord")))
        if self.bottom:
            p.surface.append(self.disc("bottom", -h / 2, r, -1, lambda q: (
                q[0] / (2 * r) + 0.5, q[2] / (2 * r) + 0.5)))
        return p


SPHERE_RULES = _round_rules("Sphere", "13.3.7", {
    "surface": "The triangles lie on the sphere of radius `radius` and cover it once, facing "
               "out.",
})
SPHERE_RULES.update({
    "sphere-normal": Rule(
        "13.3.7", "A normal is the surface's, position / radius (the node is a mathematical "
        "surface drawn smooth).", "reading"),
    "sphere-texcoord": Rule(
        "13.3.7", "S grows counter-clockwise from above from 0 at the back (-Z), both 0 and 1 "
        "on the seam; T runs from 0 at the south pole to 1 at the north, by latitude angle or "
        "by height; S at a pole is open.", "reading"),
})


class Sphere(RoundModel):
    node = "Sphere"
    rules = SPHERE_RULES
    covers = ("radius", "solid")

    def configure(self, rng: random.Random) -> None:
        self.radius = rng.choice(ROUND_SIZES)
        if rng.random() < 0.03:
            self.radius = 0.0
        self.solid = rng.random() < 0.6
        self.position_tol = self.tol()

    def dims(self):
        return (self.radius,)

    def geometry_xml(self) -> str:
        return f'<Sphere radius="{self.radius!r}" solid="{str(self.solid).lower()}"/>'

    def predict(self) -> MeshPrediction:
        p = self.start()
        if p.open_rule:
            return p
        r, tol = self.radius, self.tol()

        def values(q):
            y = max(-1.0, min(1.0, q[1] / r))
            ts = sorted({math.asin(y) / math.pi + 0.5, (y + 1) / 2})
            ss = wrap_s(q[0], q[2], tol)
            tex = None
            if ss is not None:
                tex = (one_of(*[(s, t) for s in ss for t in ts], tol=1e-4),
                       "sphere-texcoord", ())
            return {"normal": (exact(xm.scale(q, 1 / r), tol=1e-3), "sphere-normal", ()),
                    "texcoord": tex}
        p.surface.append(SurfacePart(
            "surface", "surface",
            on=lambda q: abs(xm.norm(q) - r) < tol,
            rim=lambda a, b: False,
            outward=lambda q: xm.normalize(q),
            values=values, value_rules=("sphere-normal", "sphere-texcoord")))
        return p


MODELS += [Cone, Cylinder, Sphere]

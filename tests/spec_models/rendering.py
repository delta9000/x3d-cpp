"""Rendering component (ISO/IEC 19775-1 clause 11): the triangle set nodes,
read from the clause.

11.3.2 gives the rules every composed geometry follows, 11.2.3 ccw and solid,
and 11.4.7 to 11.4.15 how each node forms its triangles and generates its
normals. Texture coordinates default as 13.3.6 gives for IndexedFaceSet, to
which 11.3.2 refers.
"""

from __future__ import annotations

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
    face_normal,
    grid,
    random_unit,
)

def triangle_rules(clause: str, smooth: bool = True) -> dict[str, Rule]:
    """The rules of a triangle set node; `clause` is the node's own subclause."""
    rules = {
        "triangles": Rule(
            clause, "The mesh holds exactly the node's triangles, each facing the side its "
            "vertex order and ccw give (11.2.3)."),
        "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
        "flat-normal": Rule(
            clause, "A generated per-face normal is the unit normal of its triangle on the front "
            "side (11.2.3)."),
        "smooth-normal": Rule(
            clause, "A generated per-vertex normal is the average of the front normals of the "
            "triangles sharing the vertex: the mean of their unit normals, or the area- or "
            "angle-weighted mean.", "reading"),
        "normal-node": Rule(
            "11.3.2", "A Normal node's vectors apply to the vertices as the coordinates do."),
        "face-normal-node": Rule(
            "11.3.2", "With normalPerVertex FALSE a Normal node's vectors go to the faces, one each. "
            "The face is a triangle, as for generated normals, also in a fan or strip.", "reading"),
        "color-node": Rule(
            clause, "A Color or ColorRGBA node's colours apply to the vertices as the coordinates "
            "do, whatever colorPerVertex says; a Color colour is opaque."),
        "no-color": Rule("11.3.2", "Without a color node the mesh carries no colours."),
        "texcoord-node": Rule(
            "11.3.2", "A TextureCoordinate node's points apply to the vertices as the coordinates "
            "do."),
        "default-texcoord": Rule(
            "13.3.6", "Without texCoord, S runs from 0 to 1 along the longest side of the bounding "
            "box of the coordinates and T from 0 along the next longest, at the same scale, ties "
            "taken X, Y, Z; the box is that of the coordinates the triangles use or of all of "
            "them.", "reading"),
        "degenerate": Rule(
            clause, "A triangle with coincident vertices may be dropped; its attributes are "
            "undefined.", "open"),
        "undefined": Rule(
            clause, "Counts below 3, more vertices asked for than the coordinates hold, indices "
            "out of range, fewer colours, normals or texture coordinates than coordinates, "
            "and authored normals facing against ccw "
            "leave the result undefined.", "open"),
    }
    if not smooth:
        del rules["smooth-normal"]
    return rules



def random_points(rng: random.Random, n: int) -> list[tuple]:
    points: list[tuple] = []
    while len(points) < n:
        p = (grid(rng, -8, 8, 4), grid(rng, -8, 8, 4), grid(rng, -8, 8, 4))
        if rng.random() < 0.3:
            p = (p[0], p[1], 0.0)            # coplanar neighbours make smoothing visible
        if p not in points:
            points.append(p)
    return points


def random_color(rng: random.Random, alpha: bool) -> tuple:
    c = tuple(grid(rng, 0, 8, 8) for _ in range(4 if alpha else 3))
    return c


def default_texcoords(points: list[tuple]) -> dict[tuple, tuple] | None:
    """13.3.6: S along the longest bounding-box side, T along the next, one scale."""
    if not points:
        return None
    lo = [min(p[k] for p in points) for k in range(3)]
    hi = [max(p[k] for p in points) for k in range(3)]
    size = [h - l for h, l in zip(hi, lo)]
    order = sorted(range(3), key=lambda k: (-size[k], k))   # ties: X, Y, Z
    s_axis, t_axis = order[0], order[1]
    if size[s_axis] <= 0:
        return None
    return {p: ((p[s_axis] - lo[s_axis]) / size[s_axis], (p[t_axis] - lo[t_axis]) / size[s_axis])
            for p in points}


class TriangleModel(MeshModel):
    """A composed triangle geometry: subclasses say how the fields form triangles."""

    covers = ("coord", "color", "normal", "texCoord", "ccw", "solid", "normalPerVertex",
              "colorPerVertex")

    # ---- per node

    def draw_topology(self, rng: random.Random) -> None:
        raise NotImplementedError

    def triangles(self) -> tuple[list[tuple[tuple[int, int, int], int]], bool]:
        """(coord indices in authored front order, scope of smoothing) per triangle,
        and whether the fields are usable."""
        raise NotImplementedError

    def topology_attributes(self) -> str:
        return ""

    flat_only = False      # TriangleSet: generated normals are per face either way

    # ---- configuration

    def configure(self, rng: random.Random) -> None:
        self.draw_topology(rng)
        n = len(self.points)
        self.ccw = rng.random() < 0.7
        self.solid = rng.random() < 0.6
        self.npv = rng.random() < 0.65
        self.cpv = rng.random() < 0.8
        pick = rng.random()
        self.color_kind = "none" if pick < 0.4 else ("Color" if pick < 0.75 else "ColorRGBA")
        count = n if rng.random() < 0.92 else max(0, n - rng.randint(1, 2))
        self.colors = [random_color(rng, self.color_kind == "ColorRGBA") for _ in range(count)]
        self.normals = None
        if rng.random() < 0.3:
            count = n if rng.random() < 0.95 else max(0, n - 1)
            self.normals = [random_unit(rng) for _ in range(count)]
        self.texcoords = None
        if rng.random() < 0.4:
            count = n if rng.random() < 0.95 else max(0, n - 1)
            self.texcoords = [(grid(rng, -8, 16, 8), grid(rng, -8, 16, 8)) for _ in range(count)]
        # Authored normals that face the triangles' front side, mostly.
        if self.normals is not None:
            tris, ok = self.triangles()
            if ok:
                for t, ((a, b, c), _scope) in enumerate(tris):
                    if max(a, b, c) >= n:
                        continue
                    pts = [self.points[i] for i in (a, b, c)]
                    front = self.front(face_normal(*pts))
                    for i in (a, b, c) if self.npv else (t,):
                        if i < len(self.normals) and xm.dot(self.normals[i], front) < 0 \
                                and rng.random() < 0.9:
                            self.normals[i] = tuple(-x for x in self.normals[i])

    def front(self, rh_normal):
        return rh_normal if self.ccw else tuple(-x for x in rh_normal)

    def geometry_xml(self) -> str:
        attrs = (f' ccw="{str(self.ccw).lower()}" solid="{str(self.solid).lower()}"'
                 f' normalPerVertex="{str(self.npv).lower()}"'
                 f' colorPerVertex="{str(self.cpv).lower()}"' + self.topology_attributes())
        inner = f'<Coordinate point="{encode("MFVec3f", self.points)}"/>'
        if self.color_kind == "Color":
            inner += f'<Color color="{encode("MFColor", self.colors)}"/>'
        elif self.color_kind == "ColorRGBA":
            inner += f'<ColorRGBA color="{encode("MFColorRGBA", self.colors)}"/>'
        if self.normals is not None:
            inner += f'<Normal vector="{encode("MFVec3f", self.normals)}"/>'
        if self.texcoords is not None:
            inner += f'<TextureCoordinate point="{encode("MFVec2f", self.texcoords)}"/>'
        return f"<{self.node}{attrs}>{inner}</{self.node}>"

    # ---- prediction

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="triangles")
        tris, ok = self.triangles()
        n = len(self.points)
        if not ok or any(i >= n for t, _ in tris for i in t):
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        if self.color_kind == "none":
            p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        # Front-side normals of every triangle, and who shares each vertex.
        geo = []
        for (a, b, c), scope in tris:
            pts = [self.points[i] for i in (a, b, c)]
            rh = face_normal(*pts)
            geo.append((rh, xm.norm(rh) > 1e-9))
        sharing: dict[tuple[int, int], list[int]] = {}
        for t, ((idx), scope) in enumerate(tris):
            for i in idx:
                sharing.setdefault((scope, i), []).append(t)
        used = sorted({i for t, _ in tris for i in t})
        boxes = [default_texcoords([self.points[i] for i in used]) if used else None,
                 default_texcoords(self.points)]
        keys = {}
        for t, ((a, b, c), scope) in enumerate(tris):
            order = (a, b, c) if self.ccw else (a, c, b)
            rh, sound = geo[t]
            corners = []
            for i in order:
                values = {}
                values["normal"] = self.normal_at(i, t, scope, tris, geo, sharing) if sound else None
                if self.color_kind != "none":            # else the no-color check decides
                    values["color"] = self.color_at(i)
                values["texcoord"] = self.texcoord_at(i, boxes) if sound else None
                corners.append(Corner(self.points[i], values))
            presence = MUST if sound else MAY
            key = tuple(sorted(self.points[i] for i in order))
            if key in keys:                       # the same triangle twice: who gets which
                presence = MAY                     # attributes is not decidable by position
                keys[key].presence = MAY
                for corner in corners + keys[key].corners:
                    corner.values = {k: None for k in corner.values}
            prim = Primitive(corners, "triangles" if sound else "degenerate", presence)
            keys[key] = prim
            p.primitives.append(prim)
        return p

    def normal_at(self, i, t, scope, tris, geo, sharing):
        if self.normals is not None:
            if len(self.normals) < len(self.points) or (not self.npv and len(self.normals) < len(tris)):
                return None
            vector = self.normals[i if self.npv else t]
            rh = geo[t][0]
            if xm.dot(vector, self.front(rh)) <= 0:
                return None
            return exact(vector, tol=1e-4), "normal-node" if self.npv else "face-normal-node", ()
        if self.flat_only or not self.npv:
            return exact(xm.normalize(self.front(geo[t][0])), tol=1e-4), "flat-normal", ()
        faces = sharing[(scope, i)]
        if any(not geo[f][1] for f in faces):
            return None
        means = []
        for weight in ("unit", "area", "angle"):
            total = (0.0, 0.0, 0.0)
            for f in faces:
                rh = self.front(geo[f][0])
                if weight == "unit":
                    w = 1.0 / xm.norm(rh)
                elif weight == "area":
                    w = 1.0
                else:
                    a, b, c = tris[f][0]
                    pts = {a: self.points[a], b: self.points[b], c: self.points[c]}
                    others = [pts[j] for j in (a, b, c) if j != i]
                    w = angle_at(self.points[i], *others) / xm.norm(rh)
                total = xm.add(total, xm.scale(rh, w))
            if xm.norm(total) < 1e-6:
                return None
            means.append(xm.normalize(total))
        if len(faces) == 1:
            return exact(means[0], tol=1e-4), "flat-normal", ()
        return one_of(*means, tol=1e-4), "smooth-normal", ()

    def color_at(self, i):
        if len(self.colors) < len(self.points):
            return None
        c = self.colors[i]
        rgba = (*c, 1.0) if self.color_kind == "Color" else c
        return exact(rgba, tol=1e-5), "color-node", ()

    def texcoord_at(self, i, boxes):
        if self.texcoords is not None:
            if len(self.texcoords) < len(self.points):
                return None
            return exact(self.texcoords[i], tol=1e-5, scale=2.0), "texcoord-node", ()
        values = [box[self.points[i]] for box in boxes if box and self.points[i] in box]
        if not values:
            return None
        return one_of(*values, tol=1e-5), "default-texcoord", ()


# ------------------------------------------------------------------ nodes


class TriangleSet(TriangleModel):
    node = "TriangleSet"
    flat_only = True
    rules = triangle_rules("11.4.14", smooth=False)

    def draw_topology(self, rng):
        n = rng.choice([0, 3, 3, 6, 6, 9, 12, 4, 5, 7])
        self.points = random_points(rng, n)

    def triangles(self):
        n = len(self.points) // 3 * 3
        return [((i, i + 1, i + 2), i) for i in range(0, n, 3)], True


class IndexedTriangleSet(TriangleModel):
    node = "IndexedTriangleSet"
    rules = triangle_rules("11.4.8")
    covers = TriangleModel.covers + ("index",)

    def draw_topology(self, rng):
        n = rng.randint(3, 8)
        self.points = random_points(rng, n)
        self.index = []
        drawn: set[frozenset] = set()
        for _ in range(rng.randint(0, 6)):
            tri = rng.sample(range(n), 3)
            if frozenset(tri) in drawn and rng.random() < 0.9:
                continue                          # the same triangle twice, now and then
            drawn.add(frozenset(tri))
            if rng.random() < 0.05:
                tri[2] = tri[0]                   # coincident vertices
            self.index += tri
        if rng.random() < 0.15:
            self.index += rng.sample(range(n), rng.randint(1, 2))   # an incomplete triangle
        if rng.random() < 0.03 and self.index:
            self.index[rng.randrange(len(self.index))] = n          # out of range

    def topology_attributes(self):
        return f' index="{encode("MFInt32", self.index)}"'

    def triangles(self):
        n = len(self.index) // 3 * 3
        return [(tuple(self.index[i:i + 3]), 0) for i in range(0, n, 3)], True


class CountedModel(TriangleModel):
    """TriangleFanSet and TriangleStripSet: counts take consecutive coordinates."""

    count_field = ""

    def draw_topology(self, rng):
        self.counts = [rng.randint(3, 6) for _ in range(rng.randint(0, 3))]
        if rng.random() < 0.04:
            self.counts.append(rng.choice([0, 1, 2]))
        n = sum(self.counts) + (rng.randint(1, 2) if rng.random() < 0.15 else 0)
        if rng.random() < 0.04 and n > 3:
            n -= 1                                  # fewer coordinates than the counts ask for
        self.points = random_points(rng, n)

    def topology_attributes(self):
        return f' {self.count_field}="{encode("MFInt32", self.counts)}"'

    def triangles(self):
        if any(c < 3 for c in self.counts) or sum(self.counts) > len(self.points):
            return [], False
        out = []
        start = 0
        for g, count in enumerate(self.counts):
            out += self.group(list(range(start, start + count)), g)
            start += count
        return out, True


def fan(vertices: list[int], scope: int):
    """11.4.7, Figure 11.2: triangles (v0, vi, vi+1) around the first vertex."""
    return [((vertices[0], vertices[i], vertices[i + 1]), scope)
            for i in range(1, len(vertices) - 1)]


def strip(vertices: list[int], scope: int):
    """11.4.9: triangle k is (vk, vk+1, vk+2), its order alternating with k."""
    out = []
    for k in range(len(vertices) - 2):
        a, b, c = vertices[k], vertices[k + 1], vertices[k + 2]
        out.append(((a, b, c) if k % 2 == 0 else (b, a, c), scope))
    return out


class TriangleFanSet(CountedModel):
    node = "TriangleFanSet"
    rules = triangle_rules("11.4.13")
    count_field = "fanCount"
    covers = TriangleModel.covers + ("fanCount",)

    def group(self, vertices, scope):
        return fan(vertices, scope)


class TriangleStripSet(CountedModel):
    node = "TriangleStripSet"
    rules = triangle_rules("11.4.15")
    count_field = "stripCount"
    covers = TriangleModel.covers + ("stripCount",)

    def group(self, vertices, scope):
        return strip(vertices, scope)


class IndexedGroupModel(TriangleModel):
    """IndexedTriangleFanSet and IndexedTriangleStripSet: -1 ends a fan or strip."""

    covers = TriangleModel.covers + ("index",)

    def draw_topology(self, rng):
        n = rng.randint(3, 8)
        self.points = random_points(rng, n)
        self.index = []
        groups = rng.randint(0, 3)
        for g in range(groups):
            size = rng.randint(3, 6)
            if rng.random() < 0.03:
                size = rng.choice([1, 2])
            vertices = rng.sample(range(n), min(size, n))
            if rng.random() < 0.1:                    # a repeated vertex: degenerate triangles
                vertices.append(rng.choice(vertices))
            self.index += vertices
            if g < groups - 1 or rng.random() < 0.5:
                self.index.append(-1)
        if rng.random() < 0.03 and self.index:
            self.index[0] = n

    def topology_attributes(self):
        return f' index="{encode("MFInt32", self.index)}"'

    def triangles(self):
        groups, current = [], []
        for i in self.index:
            if i < 0:
                groups.append(current)
                current = []
            else:
                current.append(i)
        if current:
            groups.append(current)
        if any(len(g) < 3 for g in groups):
            return [], False
        out = []
        for g in groups:
            out += self.group(g, 0)          # an indexed set averages over all its triangles
        return out, True


class IndexedTriangleFanSet(IndexedGroupModel):
    node = "IndexedTriangleFanSet"
    rules = triangle_rules("11.4.7")

    def group(self, vertices, scope):
        return fan(vertices, scope)


class IndexedTriangleStripSet(IndexedGroupModel):
    node = "IndexedTriangleStripSet"
    rules = triangle_rules("11.4.9")

    def group(self, vertices, scope):
        return strip(vertices, scope)


MODELS = [TriangleSet, IndexedTriangleSet, TriangleFanSet, TriangleStripSet,
          IndexedTriangleFanSet, IndexedTriangleStripSet]


# ------------------------------------------------------- lines and points

LINE_RULES = {
    "segments": Rule(
        "11.4.6", "The mesh holds exactly the polylines' segments, each joining consecutive "
        "vertices of one polyline."),
    "color-vertex": Rule(
        "11.4.6", "With colorPerVertex TRUE colours are chosen per vertex by colorIndex, or by "
        "coordIndex when colorIndex is empty; a Color colour is opaque."),
    "color-line": Rule(
        "11.4.6", "With colorPerVertex FALSE each polyline takes one colour, by colorIndex or in "
        "polyline order; a Color colour is opaque."),
    "no-color": Rule("11.4.6", "Without a color node the mesh carries no colours."),
    "normal-node": Rule(
        "11.2.2.5", "A Normal node's vectors light the vertices, chosen as the coordinates are.",
        "reading"),
    "unlit": Rule(
        "11.2.2.5", "Without a Normal node no normals can be calculated: the mesh carries none "
        "and is drawn unlit."),
    "undefined": Rule(
        "11.4.6", "Indices out of range, a polyline of fewer than two vertices where colours "
        "go per polyline, index lists without the -1 markers of coordIndex, and too few "
        "colours or normals leave the result undefined.", "open"),
    "zero-length": Rule(
        "11.4.6", "A segment between two uses of one coordinate may be drawn or dropped.",
        "open"),
}


class PointsAndLines(MeshModel):
    """IndexedLineSet, LineSet and PointSet: unlit unless a Normal node is given."""

    texture = False
    topology = "LINES"

    def configure_attributes(self, rng: random.Random, n: int) -> None:
        pick = rng.random()
        self.color_kind = "none" if pick < 0.35 else ("Color" if pick < 0.7 else "ColorRGBA")
        count = n if rng.random() < 0.94 else max(0, n - 1)
        self.colors = [random_color(rng, self.color_kind == "ColorRGBA") for _ in range(count)]
        self.normals = None
        if rng.random() < 0.35:
            count = n if rng.random() < 0.95 else max(0, n - 1)
            self.normals = [random_unit(rng) for _ in range(count)]

    def property_xml(self) -> str:
        inner = f'<Coordinate point="{encode("MFVec3f", self.points)}"/>'
        if self.color_kind == "Color":
            inner += f'<Color color="{encode("MFColor", self.colors)}"/>'
        elif self.color_kind == "ColorRGBA":
            inner += f'<ColorRGBA color="{encode("MFColorRGBA", self.colors)}"/>'
        if self.normals is not None:
            inner += f'<Normal vector="{encode("MFVec3f", self.normals)}"/>'
        return inner

    def segments(self) -> tuple[list[tuple[int, ...]], list[int], list[int], bool]:
        """(coordinate indices per primitive, their positions in the index list, their
        polyline numbers) and whether the fields are usable."""
        raise NotImplementedError

    def color_slot(self, coord: int, position: int, line: int) -> int | None:
        return coord

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology=self.topology, extra_rule=self.rules_main)
        prims, positions, lines, ok = self.segments()
        n = len(self.points)
        if not ok or any(i >= n or i < 0 for t in prims for i in t):
            p.open_rule = "undefined"
            return p
        if self.color_kind == "none":
            p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        if self.normals is None:
            p.checks.append(Check("normals", "MFVec3f", None, "unlit"))
        seen: dict[tuple, Primitive] = {}
        for idx, pos, line in zip(prims, positions, lines):
            corners = []
            for i, at in zip(idx, pos):
                values = {}
                if self.color_kind != "none":
                    values["color"] = self.color_at(i, at, line)
                if self.normals is not None:
                    values["normal"] = (None if len(self.normals) < n
                                        else (exact(self.normals[i], tol=1e-4), "normal-node", ()))
                corners.append(Corner(self.points[i], values))
            degenerate = len(set(idx)) < len(idx)
            if degenerate:                          # two corners at one position: which
                for c in corners:                   # carries which value is not decidable
                    c.values = {k: None for k in c.values}
            prim = Primitive(corners, "zero-length" if degenerate else self.rules_main,
                             MAY if degenerate else MUST)
            key = tuple(sorted(c.position for c in corners))
            if key in seen:                         # one segment twice: values not decidable
                for other in (prim, seen[key]):
                    other.presence = MAY
                    for c in other.corners:
                        c.values = {k: None for k in c.values}
            seen[key] = prim
            p.primitives.append(prim)
        return p

    def color_at(self, i, at, line):
        slot, rule = self.color_slot(i, at, line)
        if slot is None or not (0 <= slot < len(self.colors)):
            return None
        c = self.colors[slot]
        return exact((*c, 1.0) if self.color_kind == "Color" else c, tol=1e-5), rule, ()


class IndexedLineSet(PointsAndLines):
    node = "IndexedLineSet"
    rules = LINE_RULES
    rules_main = "segments"
    covers = ("coord", "coordIndex", "color", "colorIndex", "colorPerVertex", "normal")

    def configure(self, rng):
        n = rng.randint(3, 10)
        self.points = random_points(rng, n)
        self.coord_index = []
        lines = rng.randint(1, 4)
        used: set[frozenset] = set()
        repeat = rng.random() < 0.1                  # let one segment come twice
        for g in range(lines):
            size = rng.randint(2, 5) if rng.random() > 0.04 else 1
            run = [rng.randrange(n)]
            for _ in range(40):
                if len(run) >= size:
                    break
                nxt = rng.randrange(n)
                edge = frozenset((run[-1], nxt))
                if nxt == run[-1] and rng.random() > 0.05:
                    continue                        # a zero-length segment, now and then
                if edge in used and not repeat:
                    continue
                if edge in used:
                    repeat = False
                used.add(edge)
                run.append(nxt)
            self.coord_index += run
            if g < lines - 1 or rng.random() < 0.5:
                self.coord_index.append(-1)
        if rng.random() < 0.03:
            self.coord_index[0] = n
        self.cpv = rng.random() < 0.6
        self.configure_attributes(rng, n)
        self.color_index = []
        polylines = len(self.polylines())
        if rng.random() < 0.5:
            k = rng.randint(2, 6)
            self.colors = [random_color(rng, self.color_kind == "ColorRGBA") for _ in range(k)]
            if self.cpv:
                self.color_index = [-1 if c < 0 else rng.randrange(k) for c in self.coord_index]
            else:
                self.color_index = [rng.randrange(k) for _ in range(polylines)]
        elif not self.cpv:
            count = polylines if rng.random() < 0.94 else max(0, polylines - 1)
            self.colors = [random_color(rng, self.color_kind == "ColorRGBA") for _ in range(count)]

    def polylines(self) -> list[list[tuple[int, int]]]:
        """Each polyline as (coordinate index, position in coordIndex) pairs."""
        out, current = [], []
        for at, i in enumerate(self.coord_index):
            if i < 0:
                out.append(current)
                current = []
            else:
                current.append((i, at))
        if current:
            out.append(current)
        return out

    def geometry_xml(self):
        attrs = (f' colorPerVertex="{str(self.cpv).lower()}"'
                 f' coordIndex="{encode("MFInt32", self.coord_index)}"')
        if self.color_index:
            attrs += f' colorIndex="{encode("MFInt32", self.color_index)}"'
        return f"<IndexedLineSet{attrs}>{self.property_xml()}</IndexedLineSet>"

    def segments(self):
        prims, positions, lines = [], [], []
        polylines = self.polylines()
        for line, run in enumerate(polylines):
            for (a, pa), (b, pb) in zip(run, run[1:]):
                prims.append((a, b))
                positions.append((pa, pb))
                lines.append(line)
        return prims, positions, lines, True

    def color_slot(self, coord, at, line):
        if self.cpv:
            if self.color_index:
                if len(self.color_index) < len(self.coord_index) or any(
                        (a < 0) != (b < 0) for a, b in zip(self.color_index, self.coord_index)):
                    return None, ""
                return self.color_index[at], "color-vertex"
            return coord, "color-vertex"
        polylines = self.polylines()
        if any(len(run) < 2 for run in polylines):
            return None, ""
        if self.color_index:
            if len(self.color_index) < len(polylines):
                return None, ""
            return self.color_index[line], "color-line"
        return line, "color-line"


LINESET_RULES = {
    "segments": Rule(
        "11.4.10", "The mesh holds exactly the polylines' segments: polyline n joins its "
        "vertexCount[n] coordinates in order, taken after those of the polylines before it."),
    "color-vertex": Rule(
        "11.4.10", "Colours apply to the vertices in coordinate order; a Color colour is "
        "opaque."),
    "no-color": LINE_RULES["no-color"],
    "normal-node": LINE_RULES["normal-node"],
    "unlit": LINE_RULES["unlit"],
    "undefined": Rule(
        "11.4.10", "A vertexCount below two, counts asking for more coordinates than there are, "
        "and too few colours or normals leave the result undefined.", "open"),
}


class LineSet(PointsAndLines):
    node = "LineSet"
    rules = LINESET_RULES
    rules_main = "segments"
    covers = ("coord", "vertexCount", "color", "normal")

    def configure(self, rng):
        self.counts = [rng.randint(2, 5) for _ in range(rng.randint(1, 4))]
        if rng.random() < 0.04:
            self.counts.append(rng.choice([0, 1]))
        n = sum(self.counts) + (rng.randint(1, 2) if rng.random() < 0.2 else 0)
        if rng.random() < 0.04:
            n -= 1
        self.points = random_points(rng, n)
        self.configure_attributes(rng, n)

    def geometry_xml(self):
        return (f'<LineSet vertexCount="{encode("MFInt32", self.counts)}">'
                f"{self.property_xml()}</LineSet>")

    def segments(self):
        if any(c < 2 for c in self.counts) or sum(self.counts) > len(self.points):
            return [], [], [], False
        prims, start = [], 0
        for c in self.counts:
            prims += [(start + k, start + k + 1) for k in range(c - 1)]
            start += c
        return prims, prims, [0] * len(prims), True

    def color_slot(self, coord, at, line):
        if len(self.colors) < len(self.points):
            return None, ""
        return coord, "color-vertex"


POINT_RULES = {
    "points": Rule("11.4.12", "The mesh holds one point at each coordinate, in order."),
    "color-vertex": Rule(
        "11.4.12", "Colours apply to the points in order; a Color colour is opaque."),
    "no-color": Rule("11.4.12", "Without a color node the mesh carries no colours."),
    "normal-node": LINE_RULES["normal-node"],
    "unlit": LINE_RULES["unlit"],
    "undefined": Rule(
        "11.4.12", "Fewer colours or normals than points leave the result undefined.", "open"),
    "zero-length": Rule("11.4.12", "Two points at one position cannot be told apart.", "open"),
}


class PointSet(PointsAndLines):
    node = "PointSet"
    rules = POINT_RULES
    rules_main = "points"
    topology = "POINTS"
    covers = ("coord", "color", "normal")

    def configure(self, rng):
        n = rng.randint(1, 10)
        self.points = random_points(rng, n)
        self.configure_attributes(rng, n)

    def geometry_xml(self):
        return f"<PointSet>{self.property_xml()}</PointSet>"

    def segments(self):
        prims = [(i,) for i in range(len(self.points))]
        return prims, prims, [0] * len(prims), True

    def color_slot(self, coord, at, line):
        if len(self.colors) < len(self.points):
            return None, ""
        return coord, "color-vertex"


MODELS += [IndexedLineSet, LineSet, PointSet]

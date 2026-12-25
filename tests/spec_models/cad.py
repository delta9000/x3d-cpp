"""CADGeometry component (ISO/IEC 19775-1 clause 32): QuadSet and IndexedQuadSet,
read from the clause.

32.4.5 and 32.4.6 form planar quadrilaterals from four consecutive vertices
(by index for IndexedQuadSet), drop a short remainder, apply colours per vertex
whatever colorPerVertex says, and generate normals: always per face for
QuadSet; for IndexedQuadSet the average over the quads sharing a vertex when
normalPerVertex is TRUE. Quads come from boxes, prism bands, folded strips and
lone concave darts on integer coordinates, turned by axis permutations and sign
flips, so every quad is planar and every position exact in float.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from .framework import MAY, MUST, Rule, encode, exact, one_of
from .geometry import Check, Corner, MeshModel, MeshPrediction, Primitive, angle_at, newell_normal
from .rendering import default_texcoords, random_color


def quad_rules(clause: str, node: str, averaged: bool) -> dict[str, Rule]:
    rules = {
        "quads": Rule(
            clause, "The mesh draws exactly the quadrilaterals of four consecutive vertices"
            + (" chosen by index" if node == "IndexedQuadSet" else "") + ", a remainder of "
            "fewer than four ignored, each as triangles on its own corners facing the side its "
            "vertex order and ccw give (11.2.3)."),
        "solid": Rule("11.2.3", "The mesh carries the node's solid field for back-face culling."),
        "flat-normal": Rule(
            clause, "A generated normal is perpendicular to its quadrilateral, on the front side"
            + ("" if averaged else ", whatever normalPerVertex says") + "."),
        "normal-node": Rule(
            clause, "With normalPerVertex TRUE a Normal node's vectors apply to the vertices as the coordinates do."),
        "face-normal-node": Rule(
            "11.3.2", "With normalPerVertex FALSE a Normal node's vectors apply to the "
            "quadrilaterals in order, one for all the corners of each."),
        "color-node": Rule(
            clause, "Colours apply to the vertices as the coordinates do, whatever "
            "colorPerVertex says; a Color colour is opaque."),
        "no-color": Rule("11.3.2", "Without a color node the mesh carries no colours."),
        "texcoord-node": Rule(
            clause, "A TextureCoordinate node's points apply to the vertices as the coordinates "
            "do."),
        "default-texcoord": Rule(
            "13.3.6", "Without texCoord, texture coordinates are generated as for "
            "IndexedFaceSet: S along the longest side of the bounding box, T along the next "
            "at the same scale; the box is that of the coordinates the quads use or of all "
            "of them.", "reading"),
        "degenerate": Rule(
            clause, "A quadrilateral of no area, or one drawn twice, may be dropped; its "
            "attributes are undefined.", "open"),
        "undefined": Rule(
            clause, "Indices out of range, and fewer colours, normals or texture coordinates than "
            "the vertices or faces they apply to, leave the result undefined.",
            "open"),
    }
    if averaged:
        rules["smooth-normal"] = Rule(
            clause, "With normalPerVertex TRUE a generated normal is the average of the front "
            "normals of the quads sharing the vertex: the mean of their unit normals, or the "
            "area- or angle-weighted mean (finding CAD-QUAD-NORMALS).", "reading")
    return rules


# Shapes on integer coordinates: (points, quads as index quadruples, counter-clockwise
# seen from outside where there is an outside).
def _box(rng):
    sx, sy, sz = (rng.randint(1, 3) for _ in range(3))
    pts = [(x * sx, y * sy, z * sz) for z in (0, 1) for y in (0, 1) for x in (0, 1)]
    quads = [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)]
    return pts, quads


def _band(rng):
    profiles = [[(0, 0), (2, 0), (2, 2), (0, 2)], [(0, 0), (3, 0), (1, 2)],
                [(0, 0), (2, 0), (3, 2), (1, 3), (-1, 2)], [(0, 0), (3, 0), (3, 3), (2, 1), (0, 3)]]
    prof = rng.choice(profiles)
    h = rng.randint(1, 3)
    n = len(prof)
    pts = [(x, y, 0) for x, y in prof] + [(x, y, h) for x, y in prof]
    quads = [(k, (k + 1) % n, n + (k + 1) % n, n + k) for k in range(n)]
    return pts, quads


def _strip(rng):
    n = rng.randint(2, 5)
    zs = [rng.choice([0, 0, 1, 2, -1]) for _ in range(n + 1)]
    pts = [(i, 0, zs[i]) for i in range(n + 1)] + [(i, 2, zs[i]) for i in range(n + 1)]
    quads = [(i, i + 1, n + 2 + i, n + 1 + i) for i in range(n)]
    return pts, quads


def _dart(rng):
    a, b = rng.randint(2, 4), rng.randint(1, 3)
    pts = [(0, 0, 0), (a, 0, 0), (1, 1, 0), (0, b, 0)]        # reflex at the third corner
    return pts, [(0, 1, 2, 3)]


SHAPES = [_box, _band, _strip, _dart]


def _turn(rng, pts):
    perm = rng.sample(range(3), 3)
    signs = [rng.choice([1, -1]) for _ in range(3)]
    off = [rng.randint(-2, 2) for _ in range(3)]
    return [tuple(float(signs[k] * p[perm[k]] + off[k]) for k in range(3)) for p in pts]


class QuadModel(MeshModel):
    averaged = False
    covers = ("coord", "color", "normal", "texCoord", "ccw", "solid", "normalPerVertex",
              "colorPerVertex")

    def configure(self, rng: random.Random) -> None:
        pts, quads = [], []
        for _ in range(rng.randint(1, 2)):
            shape_pts, shape_quads = rng.choice(SHAPES)(rng)
            shape_pts = _turn(rng, shape_pts)
            if rng.random() < 0.5:                    # sometimes wound inside out
                shape_quads = [tuple(reversed(q)) for q in shape_quads]
            base = len(pts)
            pts += shape_pts
            quads += [tuple(base + i for i in q) for q in shape_quads]
        if rng.random() < 0.08:
            quads.append(quads[0])                     # one quad twice
        if rng.random() < 0.05:
            a = quads[-1]
            quads.append((a[0], a[1], a[1], a[2]))     # a collapsed corner
        self.layout(rng, pts, quads)
        n = len(self.points)
        self.ccw = rng.random() < 0.7
        self.solid = rng.random() < 0.6
        self.npv = rng.random() < 0.65
        self.cpv = rng.random() < 0.5
        pick = rng.random()
        self.color_kind = "none" if pick < 0.4 else ("Color" if pick < 0.75 else "ColorRGBA")
        count = n if rng.random() < 0.95 else max(0, n - 1)
        self.colors = [random_color(rng, self.color_kind == "ColorRGBA") for _ in range(count)]
        self.normals = None
        if rng.random() < 0.25:
            fronts = ([self.front_of(self.points[i]) for i in range(n)] if self.npv
                      else self.face_fronts())
            self.normals = [xm.normalize(xm.add(front, (0.1, 0.0, 0.0))) for front in fronts]
        self.texcoords = None
        if rng.random() < 0.35:
            count = n if rng.random() < 0.95 else max(0, n - 1)
            self.texcoords = [(rng.randint(-4, 8) / 4, rng.randint(-4, 8) / 4)
                              for _ in range(count)]

    def front_of(self, q):
        """Some unit vector facing every quad that uses q's coordinate, or +Z."""
        total = (0.0, 0.0, 0.0)
        for quad in self.quads():
            if any(i >= len(self.points) for i in quad):
                continue
            if q in [self.points[i] for i in quad]:
                total = xm.add(total, self.front(newell_normal([self.points[i] for i in quad])))
        return xm.normalize(total) if xm.norm(total) > 1e-9 else (0.0, 0.0, 1.0)

    def face_fronts(self):
        """The front normal of each quad, turned a little further for each so that no two
        quads share a vector; +Z for a quad that has none."""
        fronts = []
        for k, quad in enumerate(self.quads()):
            rh = (newell_normal([self.points[i] for i in quad])
                  if all(i < len(self.points) for i in quad) else (0.0, 0.0, 0.0))
            front = xm.normalize(self.front(rh)) if xm.norm(rh) > 1e-9 else (0.0, 0.0, 1.0)
            fronts.append(xm.add(front, (0.0, 0.02 * k, 0.03 * k)))
        return fronts

    def front(self, rh):
        return rh if self.ccw else tuple(-x for x in rh)

    def xml_attrs(self) -> str:
        return ""

    def geometry_xml(self) -> str:
        b = lambda v: str(v).lower()
        attrs = (f' ccw="{b(self.ccw)}" solid="{b(self.solid)}" normalPerVertex="{b(self.npv)}"'
                 f' colorPerVertex="{b(self.cpv)}"' + self.xml_attrs())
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

    def predict(self) -> MeshPrediction:
        p = MeshPrediction(topology="TRIANGLES", extra_rule="quads")
        quads = self.quads()
        n = len(self.points)
        if any(i < 0 or i >= n for q in quads for i in q):
            p.open_rule = "undefined"
            return p
        p.checks.append(Check("solid", "SFBool", exact(self.solid), "solid"))
        if self.color_kind == "none":
            p.checks.append(Check("colors", "MFColorRGBA", None, "no-color"))
        rhs = [newell_normal([self.points[i] for i in q]) for q in quads]
        keys = [tuple(sorted(self.points[i] for i in q)) for q in quads]
        twice = {key for key in keys if keys.count(key) > 1}
        # A quad drawn twice counts as unsound: whether it weighs once or twice in
        # its neighbours' averages is not decidable.
        sound = [len(set(self.points[i] for i in q)) == 4 and xm.norm(rh) > 1e-9
                 and key not in twice for q, rh, key in zip(quads, rhs, keys)]
        # A degenerate quad's one real triangle lies on the corners of any quad
        # holding its positions, so that quad's triangles and values are open too.
        for k, q in enumerate(quads):
            if not sound[k] and keys[k] not in twice:
                mine = {self.points[i] for i in q}
                for j, other in enumerate(quads):
                    if j != k and mine <= {self.points[i] for i in other}:
                        sound[j] = False
        sharing: dict[int, list[int]] = {}
        for k, q in enumerate(quads):
            for i in q:
                sharing.setdefault(i, []).append(k)
        used = sorted({i for q in quads for i in q})
        boxes = [default_texcoords([self.points[i] for i in used]) if used else None,
                 default_texcoords(self.points)]
        seen: dict[tuple, Primitive] = {}
        for k, q in enumerate(quads):
            order = q if self.ccw else tuple(reversed(q))
            corners = []
            for i in order:
                values = {"normal": self.normal_at(i, k, quads, rhs, sound, sharing)
                          if sound[k] else None,
                          "texcoord": self.texcoord_at(i, boxes) if sound[k] else None}
                if self.color_kind != "none":
                    values["color"] = self.color_at(i) if sound[k] else None
                corners.append(Corner(self.points[i], values))
            prim = Primitive(corners, "quads" if sound[k] else "degenerate",
                             MUST if sound[k] else MAY)
            key = tuple(sorted(self.points[i] for i in q))
            if key in seen:                        # drawn twice: values not decidable
                for other in (prim, seen[key]):
                    other.presence, other.rule = MAY, "degenerate"
                    for c in other.corners:
                        c.values = {a: None for a in c.values}
            seen[key] = prim
            p.primitives.append(prim)
        return p

    def normal_at(self, i, k, quads, rhs, sound, sharing):
        if self.normals is not None:
            if not self.npv:
                return exact(self.normals[k], tol=1e-4), "face-normal-node", ()
            if len(self.normals) < len(self.points):
                return None
            return exact(self.normals[i], tol=1e-4), "normal-node", ()
        if not (self.averaged and self.npv) or len(sharing[i]) == 1:
            return exact(xm.normalize(self.front(rhs[k])), tol=1e-4), "flat-normal", ()
        faces = sharing[i]
        if any(not sound[f] for f in faces):
            return None
        means = []
        for weight in ("unit", "area", "angle"):
            total = (0.0, 0.0, 0.0)
            for f in faces:
                rh = self.front(rhs[f])
                if weight == "unit":
                    w = 1.0 / xm.norm(rh)
                elif weight == "area":
                    w = 1.0
                else:
                    q = quads[f]
                    at = q.index(i)
                    w = angle_at(self.points[i], self.points[q[at - 1]],
                                 self.points[q[(at + 1) % 4]]) / xm.norm(rh)
                total = xm.add(total, xm.scale(rh, w))
            if xm.norm(total) < 1e-6:
                return None
            means.append(xm.normalize(total))
        return one_of(*means, tol=1e-4), "smooth-normal", ()

    def color_at(self, i):
        if len(self.colors) < len(self.points):
            return None
        c = self.colors[i]
        return exact((*c, 1.0) if self.color_kind == "Color" else c, tol=1e-5), "color-node", ()

    def texcoord_at(self, i, boxes):
        if self.texcoords is not None:
            if len(self.texcoords) < len(self.points):
                return None
            return exact(self.texcoords[i], tol=1e-5, scale=2.0), "texcoord-node", ()
        values = [box[self.points[i]] for box in boxes if box and self.points[i] in box]
        return (one_of(*values, tol=1e-5), "default-texcoord", ()) if values else None


class QuadSet(QuadModel):
    node = "QuadSet"
    rules = quad_rules("32.4.6", "QuadSet", averaged=False)

    def layout(self, rng, pts, quads):
        # Each quad's four corners in order, a remainder now and then.
        self.points = [pts[i] for q in quads for i in q]
        if rng.random() < 0.15:
            self.points += [(9.0, 9.0, float(k)) for k in range(rng.randint(1, 3))]

    def quads(self):
        n = len(self.points) // 4 * 4
        return [(i, i + 1, i + 2, i + 3) for i in range(0, n, 4)]


class IndexedQuadSet(QuadModel):
    node = "IndexedQuadSet"
    rules = quad_rules("32.4.5", "IndexedQuadSet", averaged=True)
    averaged = True
    covers = QuadModel.covers + ("index",)

    def layout(self, rng, pts, quads):
        self.points = pts
        self.index = [i for q in quads for i in q]
        if rng.random() < 0.15:
            self.index += rng.sample(range(len(pts)), rng.randint(1, 3))
        if rng.random() < 0.03:
            self.index[rng.randrange(len(self.index))] = len(pts)

    def xml_attrs(self):
        return f' index="{encode("MFInt32", self.index)}"'

    def quads(self):
        n = len(self.index) // 4 * 4
        return [tuple(self.index[i:i + 4]) for i in range(0, n, 4)]


MODELS = [QuadSet, IndexedQuadSet]

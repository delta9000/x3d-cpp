"""Per-vertex streams beside the usual ones: fogCoord, attrib and tangent.

Each model draws a configuration of the node's first model, adds the property
nodes of ISO/IEC 19775-1 11.3.2 (FogCoordinate, the vertex attribute nodes,
and the 4.1 draft's Tangent), and predicts their values at every corner of the
primitives the first model predicts.
"""

from __future__ import annotations

import random

from . import cad, rendering
from .framework import Rule, encode, exact
from .geometry import Check, MeshModel, MeshPrediction, grid, random_unit
from .geometry3d_elevation_grid import ElevationGrid
from .geometry3d_indexed_faces import IndexedFaceSet, faces_of

STREAM_RULES = {
    "fog-vertex": Rule(
        "24.4.3", "Depth i of a FogCoordinate node goes to vertex i: the i-th coordinate, or "
        "vertex P[i,j] of an ElevationGrid at i + j xDimension. Extra depths are ignored."),
    "fog-repeat": Rule(
        "24.4.3", "A vertex past the end of the depth list takes the last depth."),
    "no-fog": Rule("24.4.3", "Without a FogCoordinate node the mesh carries no fog depths."),
    "attrib-vertex": Rule(
        "31.2.2.4", "The values of each vertex attribute node map one to one to the vertices: "
        "numComponents floats, 9 or 16 matrix numbers in authored order for vertex i."),
    "attrib-name": Rule(
        "31.3.3", "The mesh carries each attribute under its name, with the number of values a "
        "vertex takes, in the order of the attrib field."),
}
TANGENT_RULES = {
    "tangent-vertex": Rule(
        "11.3.2", "A Tangent node's vectors apply as those of a Normal node would (4.1 draft "
        "§11.4.13): per vertex with normalPerVertex TRUE, through normalIndex where the node has "
        "one.", "reading"),
}
TANGENT_FACE_RULES = {
    "tangent-face": Rule(
        "11.3.2", "With normalPerVertex FALSE a Tangent node's vectors go to the faces as a "
        "Normal node's would (4.1 draft §11.4.13).", "reading"),
}
ATTRIBUTE_NODES = {"FloatVertexAttribute": 0, "Matrix3VertexAttribute": 9,
                   "Matrix4VertexAttribute": 16}


class StreamModel(MeshModel):
    """Mixed in before a node's first model."""

    further = True
    tangent_field = False

    def vertices(self) -> list[tuple]:
        return self.points

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)
        n = len(self.vertices())
        self.double = rng.random() < 0.2
        self.fog = None
        if rng.random() < 0.65:
            count = rng.choice([n, n, n, n + 2, max(1, n - 1), max(1, n // 2), 1, 0])
            self.fog = [grid(rng, 0, 16, 16) for _ in range(count)]
        self.attribs = []
        for k in range(rng.choice([0, 1, 1, 2, 3])):
            kind = rng.choice(["FloatVertexAttribute", *ATTRIBUTE_NODES])
            size = ATTRIBUTE_NODES[kind] or rng.randint(1, 4)
            count = n if rng.random() < 0.96 else n + 1
            values = [grid(rng, -32, 32, 8) for _ in range(count * size)]
            self.attribs.append((kind, f"a{k}", size, values))
        self.tangents = None
        if self.tangent_field and rng.random() < 0.6:
            w = rng.choice([-1.0, 1.0])
            count = self.tangent_count()
            if rng.random() < 0.04:
                count = max(0, count - 1)
            self.tangents = [(*random_unit(rng), w) for _ in range(count)]

    def tangent_count(self) -> int:
        return len(self.vertices())

    def geometry_xml(self) -> str:
        inner = ""
        if self.fog is not None:
            inner += f'<FogCoordinate depth="{encode("MFFloat", self.fog)}"/>'
        for kind, name, size, values in self.attribs:
            width = f' numComponents="{size}"' if kind == "FloatVertexAttribute" else ""
            inner += f'<{kind} name="{name}"{width} value="{encode("MFFloat", values)}"/>'
        if self.tangents is not None:
            inner += f'<Tangent vector="{encode("MFVec4f", self.tangents)}"/>'
        text = super().geometry_xml()
        if self.double:                                 # the same numbers in double precision
            text = text.replace("<Coordinate ", "<CoordinateDouble ")
        end = f"</{self.node}>"
        assert text.endswith(end)
        return text[:-len(end)] + inner + end

    def predict(self) -> MeshPrediction:
        p = super().predict()
        points = self.vertices()
        if p.open_rule or not p.primitives or len(set(points)) < len(points):
            return p
        index = {q: i for i, q in enumerate(points)}
        if self.fog is None:
            p.checks.append(Check("fogDepths", "MFFloat", None, "no-fog",
                                  lambda item: item["fogDepths"] or None))
        sound = all(len(values) == size * len(points) for _, _, size, values in self.attribs)
        if sound:                                       # else implementation specific (31.2.2.4)
            p.checks.append(Check(
                "attributes", "MFString", exact([f"{a[1]}:{a[2]}" for a in self.attribs]),
                "attrib-name",
                lambda item: [f"{a['name']}:{a['components']}" for a in item["attributes"]]))
        for f, prim in enumerate(p.primitives):
            for corner in prim.corners:
                i = index[corner.position]
                if self.fog:                            # an empty list has no last depth
                    corner.values["fog"] = (
                        exact(self.fog[min(i, len(self.fog) - 1)]),
                        "fog-vertex" if i < len(self.fog) else "fog-repeat", ())
                if self.attribs and sound:
                    corner.values["attrib"] = (
                        exact([x for _, _, size, values in self.attribs
                               for x in values[i * size:(i + 1) * size]]), "attrib-vertex", ())
                if self.tangents is not None:
                    corner.values["tangent"] = self.tangent_at(f, i)
        return p

    def tangent_at(self, f: int, i: int):
        if not self.npv or len(self.tangents) < len(self.vertices()):
            return None                                 # as for the Normal node of these sets
        return exact(self.tangents[i], tol=1e-5), "tangent-vertex", ()


class IndexedFaceSetStreams(StreamModel, IndexedFaceSet):
    node = "IndexedFaceSet"
    tangent_field = True

    def tangent_count(self) -> int:
        if self.normals is not None:
            return len(self.normals)
        return len(self.points) if self.npv else len(self.faces)

    def tangent_at(self, f: int, i: int):
        if self.npv:
            slot, rule = i, "tangent-vertex"
            if self.normal_index:
                before = sum(len(face) + 1 for face in faces_of(self.coord_index)[:f])
                slot = self.normal_index[before + faces_of(self.coord_index)[f].index(i)]
        else:
            slot, rule = (self.normal_index[f] if self.normal_index else f), "tangent-face"
        if any(k >= len(self.tangents) for k in self.slots()):
            return None                                 # a short list
        return exact(self.tangents[slot], tol=1e-5), rule, ()

    def slots(self) -> list[int]:
        """Every tangent the faces use."""
        if self.normal_index:
            return [k for k in self.normal_index if k >= 0]
        faces = faces_of(self.coord_index)
        return [i for face in faces for i in face] if self.npv else list(range(len(faces)))


class ElevationGridStreams(StreamModel, ElevationGrid):
    node = "ElevationGrid"

    def vertices(self) -> list[tuple]:
        n = self.x_dim * self.z_dim
        if len(self.heights) < n:
            return [()] * n                             # no mesh is predicted
        return [self.point(k % self.x_dim, k // self.x_dim) for k in range(n)]


def _streams(base: type[MeshModel], tangent: bool, mixed: type | None = None) -> type[MeshModel]:
    cls = mixed or type(f"{base.__name__}Streams", (StreamModel, base),
                        {"__module__": __name__, "tangent_field": tangent})
    cls.rules = {**base.rules, **STREAM_RULES}
    cls.covers = ("fogCoord", "attrib")
    cls.also_covers = {
        "FogCoordinate": ("depth",),
        "FloatVertexAttribute": ("name", "numComponents", "value"),
        "Matrix3VertexAttribute": ("name", "value"), "Matrix4VertexAttribute": ("name", "value")}
    if "coord" in base.covers:
        cls.also_covers["CoordinateDouble"] = ("point",)
    if tangent:
        cls.rules.update(TANGENT_RULES)
        cls.covers += ("tangent",)
        cls.also_covers["Tangent"] = ("vector",)
    if mixed is IndexedFaceSetStreams:
        cls.rules.update(TANGENT_FACE_RULES)
    return cls


MODELS = [
    _streams(IndexedFaceSet, True, IndexedFaceSetStreams),
    _streams(ElevationGrid, False, ElevationGridStreams),
    *(_streams(base, True) for base in (
        rendering.TriangleSet, rendering.IndexedTriangleSet, rendering.TriangleFanSet,
        rendering.TriangleStripSet, rendering.IndexedTriangleFanSet,
        rendering.IndexedTriangleStripSet)),
    *(_streams(base, False) for base in (
        rendering.IndexedLineSet, rendering.LineSet, rendering.PointSet)),
    *(_streams(base, True) for base in (cad.QuadSet, cad.IndexedQuadSet)),
]
globals().update({cls.__name__: cls for cls in MODELS})     # worker processes look a model up by name

"""TouchSensor on polygonal geometry (ISO/IEC 19775-1 §20.4.4), read from the clause.

The geometry is an uneven patch of two to eight triangles, written as an
IndexedFaceSet, IndexedTriangleSet, TriangleSet or ElevationGrid. Its texture
coordinates are authored for each vertex or left to the default mapping of
11.2.3 and 13.3.4, and its normals are left to the browser, which gives each
flat face its own. The pointer rays, Transforms and rules are TouchPrimitive's.
"""

from __future__ import annotations

from . import x3dmath as xm
from ._pointing_detail import Box, compose, direction, f32v, invert, point, transform
from .framework import Rule, encode
from .geometry import cross
from .pointing_touch import BACK, IDENTITY_TURN_AND_SCALE, TouchPrimitive


class Patch:
    """Flat triangles, each with a front side its corners run counterclockwise on."""

    def __init__(self, points, triangles, coords, rule, to_world):
        self.points, self.triangles, self.coords, self.rule = points, triangles, coords, rule
        self.to_world, self.from_world = to_world, invert(to_world)

    def corners(self, face):
        return [self.points[i] for i in self.triangles[face]]

    def weights(self, p, face):
        """The barycentric coordinates of a point in the plane of a triangle."""
        a, b, c = self.corners(face)
        n = cross(xm.sub(b, a), xm.sub(c, a))
        area = xm.dot(n, n)
        v = xm.dot(cross(xm.sub(p, a), xm.sub(c, a)), n) / area
        w = xm.dot(cross(xm.sub(b, a), xm.sub(p, a)), n) / area
        return 1 - v - w, v, w

    def hit(self, origin, dirn, grow=0.0):
        o, d = point(self.from_world, origin), direction(self.from_world, dirn)
        found = []
        for face in range(len(self.triangles)):
            n = self.normal(None, face)
            slope = xm.dot(n, d)
            if slope == 0.0:
                continue
            t = xm.dot(n, xm.sub(self.corners(face)[0], o)) / slope
            p = xm.add(o, xm.scale(d, t))
            if t > 0 and min(self.weights(p, face)) >= -grow:
                found.append((t, BACK if slope > 0 else face, p))
        return min(found, key=lambda f: f[0]) if found else None

    def normal(self, p, face):
        a, b, c = self.corners(face)
        return xm.normalize(cross(xm.sub(b, a), xm.sub(c, a)))

    def texcoord(self, p, face):
        corners = [self.coords[i] for i in self.triangles[face]]
        weights = self.weights(p, face)
        return tuple(sum(w * c[k] for w, c in zip(weights, corners)) for k in range(len(corners[0]))), self.rule

    def surface_point(self, rng):
        parts = [rng.uniform(0.1, 1.0) for _ in range(3)]
        out = (0.0, 0.0, 0.0)
        for part, corner in zip(parts, self.corners(rng.randrange(len(self.triangles)))):
            out = xm.add(out, xm.scale(corner, part / sum(parts)))
        return out


class TouchPatch(TouchPrimitive):
    rules = {
        **{k: v for k, v in TouchPrimitive.rules.items() if not k.endswith("texcoord")},
        "authored-texcoord": Rule(
            "20.4.4", "hitTexCoord_changed is the texture coordinate of the surface at the hit point: "
            "between vertices with authored coordinates, their linear mix across the triangle."),
        "default-texcoord": Rule(
            "11.2.3", "Without texture coordinates S runs from 0 to 1 along the longest side of the "
            "geometry's bounding box, and T along the second longest from 0 in the same scale."),
        "grid-texcoord": Rule(
            "13.3.4", "Without texture coordinates an ElevationGrid's run from (0, 0) at its first "
            "vertex to (1, 1) at its last."),
    }

    def configure_sensor(self, rng):
        super().configure_sensor(rng)
        u = self.unit
        self.kind = rng.choice(("IndexedFaceSet", "IndexedFaceSet", "IndexedTriangleSet", "TriangleSet",
                                "ElevationGrid"))
        across, down = rng.randint(2, 3), rng.randint(2, 3)
        self.cells = across, down
        # Steps apart enough that no two sides of the bounding box are close to equal.
        self.steps = f32v((rng.uniform(1.0, 1.5) * u / across, rng.uniform(0.3, 0.6) * u / down))
        self.heights = [xm.f32(rng.uniform(0.0, 0.15) * u) for _ in range(across * down)]
        points, faces = [], []
        for j in range(down):
            for i in range(across):
                points.append((xm.f32(i * self.steps[0]), self.heights[j * across + i],
                               xm.f32(j * self.steps[1])))
        for j in range(down - 1):
            for i in range(across - 1):
                a, b = j * across + i, (j + 1) * across + i
                faces += [(a, b, b + 1), (a, b + 1, a + 1)]
        if self.kind == "ElevationGrid":
            # Which way a bent quad is split is the browser's choice, so its quads are flat.
            tilt = [xm.f32(rng.uniform(0.0, 0.1) * u) for _ in range(across)]
            self.heights = [tilt[i] for _ in range(down) for i in range(across)]
            points = [(p[0], h, p[2]) for p, h in zip(points, self.heights)]
        else:
            # Turned about, so that any two axes can be the longest.
            order = rng.choice(((0, 1, 2), (1, 2, 0), (2, 0, 1)))
            shift = f32v([rng.uniform(-0.5, 0.5) * u for _ in range(3)])
            points = [f32v(xm.add(tuple(p[k] for k in order), shift)) for p in points]
        self.points, self.faces = points, faces
        self.authored = rng.random() < 0.5
        if self.authored:
            self.coords = [(rng.randint(-8, 8) / 4, rng.randint(-8, 8) / 4) for _ in points]
        elif self.kind == "ElevationGrid":
            self.coords = [(i / (across - 1), j / (down - 1)) for j in range(down) for i in range(across)]
        else:
            low = [min(p[k] for p in points) for k in range(3)]
            size = [max(p[k] for p in points) - low[k] for k in range(3)]
            s, t = sorted(range(3), key=lambda k: -size[k])[:2]
            self.coords = [((p[s] - low[s]) / size[s], (p[t] - low[t]) / size[s]) for p in points]

    def build(self):
        self.sensor_to_world = transform(*self.outer)
        self.geometry_to_sensor = self.child_map()
        rule = ("authored-texcoord" if self.authored else
                "grid-texcoord" if self.kind == "ElevationGrid" else "default-texcoord")
        self.sensed = Patch(self.points, self.faces, self.coords, rule,
                            compose(self.sensor_to_world, self.geometry_to_sensor))
        self.others = []
        if self.blocker:
            self.others.append(Box(self.blocker[1], transform(self.blocker[0], *IDENTITY_TURN_AND_SCALE)))

    def geometry_xml(self) -> str:
        coords = ""
        listed = [i for face in self.faces for i in face]
        if self.authored:
            shown = [self.coords[i] for i in listed] if self.kind == "TriangleSet" else self.coords
            coords = f'<TextureCoordinate point="{encode("MFVec2f", shown)}"/>'
        if self.kind == "ElevationGrid":
            return (f'<ElevationGrid xDimension="{self.cells[0]}" zDimension="{self.cells[1]}" '
                    f'xSpacing="{xm.fmt32(self.steps[0])}" zSpacing="{xm.fmt32(self.steps[1])}" '
                    f'height="{encode("MFFloat", self.heights)}">{coords}</ElevationGrid>')
        points = [self.points[i] for i in listed] if self.kind == "TriangleSet" else self.points
        coords = f'<Coordinate point="{encode("MFVec3f", points)}"/>{coords}'
        if self.kind == "IndexedFaceSet":
            index = " ".join(f"{a} {b} {c} -1" for a, b, c in self.faces)
            return f'<IndexedFaceSet coordIndex="{index}">{coords}</IndexedFaceSet>'
        if self.kind == "IndexedTriangleSet":
            return (f'<IndexedTriangleSet normalPerVertex="false" index="{" ".join(map(str, listed))}">'
                    f'{coords}</IndexedTriangleSet>')
        return f'<TriangleSet normalPerVertex="false">{coords}</TriangleSet>'


MODELS = [TouchPatch]

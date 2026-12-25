"""LinePickSensor on polygonal targets (ISO/IEC 19775-1 §38.4.1), read from the clause.

LinePickMesh replaces the boxes of LinePickSensor with turned tetrahedra, each an
IndexedFaceSet with a texture coordinate for each vertex, shown by a Switch whose
other choice is a large Box that must not be picked. With intersectionType BOUNDS
the targets are not turned, and the segment picks them where it enters their
bounding boxes.
"""

from __future__ import annotations

from dataclasses import replace

from . import x3dmath as xm
from ._pointing_detail import direction, draw_rotation, invert, point
from .framework import OPEN, Prediction, Rule, encode
from .picking import MARGIN, LinePickSensor, segment_box
from .pointing_mesh import Patch

# A corner of a cube with the three beside it; each side's corners run counterclockwise from outside.
SIDES = ((0, 2, 1), (0, 1, 3), (0, 3, 2), (1, 2, 3))


class LinePickMesh(LinePickSensor):
    further = True
    covers = ("S.pickTarget", "S.intersectionType", "S.pickedPoint", "S.pickedNormal", "S.pickedTextureCoordinate")
    rules = {
        **LinePickSensor.rules,
        "point": Rule(
            "38.4.1", "Every point where the segment crosses a picked mesh's faces is a picked point, in the "
            "sensor's coordinate system (38.2.3).", "reading"),
        "normal": Rule(
            "38.4.1", "Each picked point's normal is the unit normal of the flat face it lies on, on its "
            "front side, in the sensor's coordinate system.", "reading"),
        "texture": Rule(
            "38.4.1", "Each picked point's texture coordinate is the linear mix of the vertices' across the "
            "triangle, with a zero third component where they have two.", "reading"),
        "bounds-point": Rule(
            "38.3.2", "With BOUNDS a target is picked where the segment enters its bounding box.", "reading"),
        "bounds-normal": Rule(
            "38.3.2", "With BOUNDS the normal is that of the bounding box's face.", "reading"),
        "bounds-texture": Rule(
            "38.3.2", "A bounding box has no texture coordinates.", "open"),
    }

    def configure(self, rng):
        self.bounds = rng.random() < 0.3
        self.turns = [(0.0, 0.0, 1.0, 0.0) if self.bounds else draw_rotation(rng, 0.2) for _ in range(3)]
        self.meshes = []
        for _ in range(3):
            size = [rng.uniform(0.8, 2.0) for _ in range(3)]
            shift = [rng.uniform(-0.5, 0.5) - 0.4 * s for s in size]
            corners = ((0, 0, 0), (1, 0, 0), (0, 0, -1), (0, 1, 0))
            points = [tuple(xm.f32(c * s + o) for c, s, o in zip(corner, size, shift)) for corner in corners]
            wide = rng.choice((2, 2, 3))        # a TextureCoordinate, or a TextureCoordinate3D
            coords = [tuple(rng.randint(-8, 8) / 4 for _ in range(wide)) for _ in corners]
            self.meshes.append((points, coords))
        super().configure(rng)

    def patch(self, i, where):
        points, coords = self.meshes[i]
        return Patch(points, SIDES, coords, "texture", (xm.rotation_matrix(self.turns[i]), where))

    def xml(self, name):
        text = super().xml(name)
        for i, (points, coords) in enumerate(self.meshes):
            box = f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.half[i]))}"/></Shape>'
            index = " ".join(f"{a} {b} {c} -1" for a, b, c in SIDES)
            node, kind = ("TextureCoordinate", "MFVec2f") if len(coords[0]) == 2 else ("TextureCoordinate3D", "MFVec3f")
            mesh = (f'<Switch whichChoice="1"><Shape><Box size="9 9 9"/></Shape><Shape><IndexedFaceSet '
                    f'coordIndex="{index}"><Coordinate point="{encode("MFVec3f", points)}"/><{node} '
                    f'point="{encode(kind, coords)}"/></IndexedFaceSet></Shape></Switch>')
            tag = f'<Transform DEF="{name}_T{i + 1}"'
            head, rest = text.split(tag, 1)
            text = (head + tag + f' rotation="{encode("SFRotation", self.turns[i])}"' + rest.replace(box, mesh, 1))
        return text.replace('"GEOMETRY"', '"BOUNDS"', 1) if self.bounds else text

    def crossings(self, i, where, p0, p1):
        """[(t, point, normal, texture coordinate)] in the world, None when undecided."""
        patch = self.patch(i, where)
        if self.bounds:
            low, high = (tuple(f(p[k] for p in patch.points) for k in range(3)) for f in (min, max))
            half = xm.scale(xm.sub(high, low), 0.5)
            found = segment_box(p0, p1, xm.add(where, xm.scale(xm.add(low, high), 0.5)), half)
            if found == "open":
                return None
            return [(t, xm.add(p0, xm.scale(xm.sub(p1, p0), t)), tuple(sign * (k == axis) for k in range(3)),
                     (0.0, 0.0, 0.0)) for t, axis, sign in (found or [])[:1]]
        a, b = point(patch.from_world, p0), point(patch.from_world, p1)
        along, out = xm.sub(b, a), []
        for face in range(len(SIDES)):
            normal = patch.normal(None, face)
            before, after = (xm.dot(normal, xm.sub(p, patch.corners(face)[0])) for p in (a, b))
            if abs(before - after) < 0.003 * xm.norm(along):
                return None         # nearly along the face
            t = before / (before - after)
            p = xm.add(a, xm.scale(along, t))
            least = min(patch.weights(p, face))
            if least < -MARGIN or t < -MARGIN or t > 1 + MARGIN:
                continue
            if least < MARGIN or t < MARGIN or t > 1 - MARGIN:
                return None
            out.append((t, point(patch.to_world, p), direction(patch.to_world, normal),
                        (*patch.texcoord(p, face)[0], 0.0)[:3]))
        return sorted(out)

    def hits(self, line, pos):
        frame = self.frame()
        to_local = invert(frame)
        p0, p1 = point(frame, line[0]), point(frame, line[1])
        out = []
        for i, where in enumerate(pos):
            found = self.crossings(i, where, p0, p1)
            if found is None:
                return None
            if found:
                out.append([(t, point(to_local, p), xm.normalize(direction(to_local, n)), uv)
                            for t, p, n, uv in found])
        return sorted(out, key=lambda hits: hits[0][0])

    def predict(self, sends) -> Prediction:
        p = super().predict(sends)
        if self.bounds:
            for tick, outs in p.events.items():
                p.events[tick] = [
                    out if out.rule not in ("point", "normal", "texture") else
                    replace(out, rule="bounds-" + out.rule, presence=OPEN if out.rule == "texture" else out.presence)
                    for out in outs]
        return p


MODELS = [LinePickMesh]

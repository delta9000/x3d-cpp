"""A skin on a moving skeleton: positions, normals and tangents after deformation.

HAnimSkin draws three triangles over five skin points in a turned humanoid. Three
joints, two nested and one beside them, hold the points alone, together or not at
all, and are turned, moved and scaled. Normals come per vertex, per face, by index,
from skinBindingNormals or from the browser. Texture coordinates tell the corners
apart. The palette a host skins with itself is not modelled.

ISO/IEC 19774-1:2019 4.3.3 and 6.2 say that the humanoid moves skinCoord and
skinNormal by the weighted joints and give no formula, so each rule about blending,
unequal scales or tangents is a reading."""

from __future__ import annotations

import math

from . import x3dmath as xm
from .framework import FrameCheck, Model, Prediction, Rule, Send, encode

SKIN = "26.3.2"         # X3D leaves the fields to ISO/IEC 19774-1, 6.2 and 6.3
JOINT = "26.3.3"
FACES = ((0, 1, 2), (2, 1, 3), (2, 3, 4))
JOINTS = ("Root", "Limb", "Side")
PARENT = {"Root": None, "Limb": "Root", "Side": "Root"}
TOLERANCE = 2e-5
NO_TURN = (0.0, 0.0, 1.0, 0.0)


# An affine map is (the rows of its 3x3 matrix, its offset).
def matmul(a, b):
    return tuple(tuple(sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3))
                 for i in range(3))


def linear(m, v):
    return tuple(xm.dot(row, v) for row in m)


def apply(map_, p):
    return xm.add(linear(map_[0], p), map_[1])


def compose(outer, inner):
    return matmul(outer[0], inner[0]), apply(outer, inner[1])


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def cofactors(m):
    """det(m) times the inverse transpose, which turns a plane's normal as m turns the plane."""
    return (cross(m[1], m[2]), cross(m[2], m[0]), cross(m[0], m[1]))


def normal_matrix(m):
    c = cofactors(m)
    det = xm.dot(m[0], c[0])
    return tuple(xm.scale(row, 1 / det) for row in c)


def inverse(map_):
    m = tuple(zip(*normal_matrix(map_[0])))
    return m, xm.scale(linear(m, map_[1]), -1.0)


def rotation_rows(rotation):
    m = xm.rotation_matrix(rotation)
    return m[0:3], m[3:6], m[6:9]


def placed(translation, rotation, scale, center=(0.0, 0.0, 0.0), orientation=NO_TURN):
    """The X3D transform T C R SR S -SR -C (10.4.4)."""
    turn = rotation_rows(orientation)
    columns = [xm.scale(col, s) for col, s in zip(zip(*turn), scale)]
    stretched = matmul(tuple(zip(*columns)), tuple(zip(*turn)))
    m = matmul(rotation_rows(rotation), stretched)
    return m, xm.sub(xm.add(translation, center), linear(m, center))


def keeps_angles(m):
    """Whether a matrix is a rotation times one scale."""
    columns = tuple(zip(*m))
    size = xm.dot(columns[0], columns[0])
    return all(abs(xm.dot(a, b) - (size if i == j else 0.0)) < 1e-9 * size
               for i, a in enumerate(columns) for j, b in enumerate(columns))


def flat(vectors):
    return [x for v in vectors for x in v]


class HAnimSkin(Model):
    node = "HAnimJoint"
    root = "HAnimHumanoid"
    parts = {**{joint: "HAnimJoint" for joint in JOINTS}, "Morph": "HAnimDisplacer",
             "Base": "Coordinate", "Skin": "Shape"}
    covers = ("skin", "skinCoord", "skinNormal", "skinBindingCoords", "skinBindingNormals",
              "jointBindingPositions", "jointBindingRotations", "jointBindingScales",
              "Root.skinCoordIndex", "Root.skinCoordWeight", "Root.displacers",
              "Root.rotation", "Root.scale", "Root.translation", "Root.center",
              "Root.scaleOrientation", "Morph.weight", "Morph.coordIndex", "Morph.displacements",
              "displacers", "Base.point")
    rules = {
        "one-joint": Rule(JOINT, "A skin point one joint holds with weight 1 keeps its place in "
                          "that joint's coordinate system."),
        "blend": Rule(JOINT, "A skin point several joints hold is the sum of the places each "
                      "joint alone gives it, times the weights, which add to 1.", "reading"),
        "partial": Rule(JOINT, "Each joint moves a skin point by the factor of its weight "
                        "(ISO/IEC 19774-1 4.4): what weights that add to less than 1 leave of the "
                        "point stays where skinCoord has it.", "reading"),
        "excess": Rule(JOINT, "Weights that add to more than 1 are divided by their sum.", "reading"),
        "unheld": Rule(JOINT, "A skin point no joint names stays where skinCoord has it in the "
                       "humanoid's coordinate system."),
        "bind-pose": Rule(SKIN, "skinBindingCoords holds the points while each joint has the "
                          "jointBinding values in place of its own, through its parents "
                          "(finding HANIM-BVH).", "reading"),
        "displace": Rule("26.3.1", "A joint's displacer adds its weighted displacements, taken "
                         "from the joint's coordinate system, to the points the joints moved."),
        "bulge": Rule("26.3.1", "A displacer of the humanoid, new in the 4.1 draft, adds its "
                      "weighted displacements to skinCoord before the joints move it "
                      "(finding V41-HANIM-HUMANOID-DISPLACERS).", "reading"),
        "edited": Rule("4.4.2.2", "Points set while the scene runs take the place of the authored "
                       "ones from that tick on."),
        "normal-turn": Rule(SKIN, "A normal turns with the one joint holding its point when the "
                            "joints above it scale evenly."),
        "normal-source": Rule(SKIN, "Each corner takes the normal that normalIndex or "
                              "normalPerVertex names, and turns it with the corner's own point."),
        "normal-own": Rule("11.2.3", "A skin geometry whose normal field holds another node than "
                           "skinNormal is drawn with the vectors of that node."),
        "normal-binding": Rule(SKIN, "skinBindingNormals gives the normals of the binding pose in "
                               "skinNormal's place."),
        "normal-stretch": Rule(SKIN, "Under an uneven scale the normal stays perpendicular to the "
                               "surface, by the inverse transpose, with length 1.", "reading"),
        "normal-blend": Rule(SKIN, "The normal of a point several joints hold, or one holds in "
                             "part, is the weighted sum of what the inverse transpose of each "
                             "gives and the part left as it was, made length 1.",
                             "reading"),
        "normal-unheld": Rule(SKIN, "The normal of a point no joint names is unchanged."),
        "normal-displaced": Rule("26.3.1", "How a displacement changes an authored normal is not "
                                 "stated.", "open"),
        "generated": Rule(SKIN, "Without normals, a face one joint holds has the normal of the "
                          "deformed face at creaseAngle 0."),
        "generated-bent": Rule(SKIN, "Whether normals are generated before or after a deformation "
                               "that bends or displaces the face is not stated.", "open"),
        "tangent": Rule(SKIN, "A Tangent direction follows its corner's point as a direction in "
                        "the surface, by the weighted joints, with length 1, and keeps its "
                        "fourth component.", "reading"),
    }
    ticks = 9
    clocks = [(8, 0), (8, 3)]
    mesh_ticks = (0, 1, 2, 3, 4, 5, 6, 7, 8)

    def configure(self, rng):
        def vector(step=4, limit=4):
            return tuple(rng.randint(-limit, limit) / step for _ in range(3))

        def rotation():
            axis = rng.choice(((1, 0, 0), (0, 1, 0), (0, 0, 1), (0.6, 0, 0.8), (0, -0.6, 0.8)))
            return (*axis, rng.choice((-2.0, -1.25, -0.5, 0.25, 0.75, 1.5)))

        def scale():
            if rng.random() < 0.6:
                return (rng.choice((0.5, 1.0, 2.0)),) * 3
            return tuple(rng.choice((0.5, 1.0, 1.5, 2.0)) for _ in range(3))

        def unit():
            return rng.choice(((1, 0, 0), (0, -1, 0), (0, 0, 1), (0.6, 0, 0.8), (0, 0.8, -0.6),
                               (-0.48, 0.6, 0.64), (0.36, -0.48, 0.8)))

        self.bound = rng.random() < 0.4
        self.style = rng.choice(("vertex", "indexed", "face", "face-indexed", "triangles", "none"))
        self.humanoid = (vector(), rotation(), (rng.choice((0.5, 1.0, 2.0)),) * 3)
        self.fixed = {j: (vector(), rotation() if rng.random() < 0.3 else NO_TURN) for j in JOINTS}
        self.pose = {j: (vector(), rotation(), scale()) for j in JOINTS}
        rest = {j: (vector(), rotation(), scale()) for j in JOINTS}
        self.rest = rest if rng.random() < 0.7 else {j: rest["Root"] for j in JOINTS}
        self.points = [(float(i % 2), float(i // 2), rng.randint(-2, 2) / 4) for i in range(5)]
        self.elsewhere = [xm.add(p, vector()) for p in self.points] if self.bound else self.points
        # What holds each point; the last one is sometimes held by nothing.
        self.holds = []
        whole = rng.choice((None, None, *JOINTS))
        for i in range(5):
            pick = rng.random()
            if whole and i < 4:
                held = {whole: 1.0}
            elif pick < 0.35:
                held = {rng.choice(JOINTS): 1.0}
            elif pick < 0.6:
                a, b = rng.sample(JOINTS, 2)
                held = {a: 0.25, b: 0.75}
            elif pick < 0.8:
                held = dict(zip(rng.sample(JOINTS, 3), (0.5, 0.25, 0.25)))
            elif pick < 0.9 or self.bound:
                held = {rng.choice(JOINTS): 0.5}
                if rng.random() < 0.5:
                    held = dict(zip(rng.sample(JOINTS, 2),
                                    rng.choice(((0.25, 0.25), (0.5, 0.125), (0.75, 0.5)))))
            else:
                held = {}
            self.holds.append(held)
        count = {"vertex": 5, "triangles": 5, "indexed": 4, "face": 3, "face-indexed": 2,
                 "none": 0}[self.style]
        if self.style == "indexed" and rng.random() < 0.3:
            count = 5
        self.normals = [unit() for _ in range(count)]
        self.stale = [unit() for _ in range(count)] if self.bound else self.normals
        self.own = ([unit() for _ in range(count)]
                    if count and not self.bound and rng.random() < 0.25 else [])
        self.tangents = ([(*unit(), rng.choice((1.0, -1.0))) for _ in range(count)]
                         if count and rng.random() < 0.6 else [])
        self.normal_index = [[rng.randrange(count or 1) for _ in range(3)] for _ in FACES]
        self.face_index = [rng.randrange(count or 1) for _ in FACES]
        self.owner = rng.choice(JOINTS)
        self.morph_index = sorted(rng.sample(range(5), 2))
        self.morph = [vector(), vector()]
        self.bulge = ((sorted(rng.sample(range(5), 2)), (vector(), vector()), rng.choice((0.5, 1.0)))
                      if rng.random() < 0.3 else None)
        edit = [xm.add(q, (0.0, 0.0, rng.randint(-2, 2) / 4)) for q in self.points]
        self.sends = [
            Send(1, "Base.point", "MFVec3f", edit),
            Send(2, "Limb.rotation", "SFRotation", rotation()),
            Send(3, "Morph.weight", "SFFloat", rng.choice((0.5, 1.0, -0.5))),
            Send(4, "Side.scale", "SFVec3f", scale()),
            Send(5, "Morph.weight", "SFFloat", 0.0),
            Send(6, "Root.translation", "SFVec3f", vector()),
        ]
        if count:
            self.sends.append(Send(7, "Normal.vector", "MFVec3f", [unit() for _ in range(count)]))
        self.sends.append(Send(8, "Root.rotation", "SFRotation", rotation()))

    def corner_normal(self, face, corner):
        """The index into the normals (and tangents) that one corner uses."""
        return {"vertex": FACES[face][corner], "triangles": FACES[face][corner],
                "indexed": self.normal_index[face][corner], "face": face,
                "face-indexed": self.face_index[face], "none": 0}[self.style]

    def xml(self, name):
        def field(attr, ftype, value):
            return f' {attr}="{encode(ftype, value)}"'

        def joint(part, inner=""):
            where, turn, size = self.pose[part]
            center, orientation = self.fixed[part]
            held = [(i, w[part]) for i, w in enumerate(self.holds) if part in w]
            attrs = (field("translation", "SFVec3f", where) + field("rotation", "SFRotation", turn)
                     + field("scale", "SFVec3f", size) + field("center", "SFVec3f", center)
                     + field("scaleOrientation", "SFRotation", orientation))
            if held:
                attrs += (field("skinCoordIndex", "MFInt32", [i for i, _ in held])
                          + field("skinCoordWeight", "MFFloat", [w for _, w in held]))
            if part == self.owner:
                inner += (f'<HAnimDisplacer DEF="{name}_Morph" containerField="displacers" weight="0"'
                          f'{field("coordIndex", "MFInt32", self.morph_index)}'
                          f'{field("displacements", "MFVec3f", self.morph)}/>')
            label = {"Root": "humanoid_root", "Limb": "l_hip", "Side": "r_hip"}[part]
            return (f'<HAnimJoint DEF="{name}_{part}" name="{label}" '
                    f'containerField="{"children" if PARENT[part] else "skeleton"}"{attrs}>{inner}'
                    '</HAnimJoint>')

        where, turn, size = self.humanoid
        attrs = (field("translation", "SFVec3f", where) + field("rotation", "SFRotation", turn)
                 + field("scale", "SFVec3f", size))
        binding = ""
        if self.bound:
            columns = [[self.rest[j][k] for j in JOINTS] for k in range(3)]
            if all(self.rest[j] == self.rest["Root"] for j in JOINTS):
                columns = [column[:1] for column in columns]
            attrs += (' skeletalConfiguration="measured"'
                      + field("jointBindingPositions", "MFVec3f", columns[0])
                      + field("jointBindingRotations", "MFRotation", columns[1])
                      + field("jointBindingScales", "MFVec3f", columns[2]))
            binding = (f'<Coordinate DEF="{name}_Base" containerField="skinBindingCoords"'
                       f'{field("point", "MFVec3f", self.points)}/>')
            if self.normals:
                binding += (f'<Normal DEF="{name}_Normal" containerField="skinBindingNormals"'
                            f'{field("vector", "MFVec3f", self.normals)}/>')
        normal = used = ""
        if self.normals:
            own = "SkinNormal" if self.bound else "Normal"
            normal = (f'<Normal DEF="{name}_{own}" containerField="skinNormal"'
                      f'{field("vector", "MFVec3f", self.stale)}/>')
            used = (f'<Normal{field("vector", "MFVec3f", self.own)}/>' if self.own
                    else f'<Normal USE="{name}_{own}"/>')
        if self.tangents:
            used += f'<Tangent{field("vector", "MFVec4f", self.tangents)}/>'
        places = [((3 * f + c) / 16, 0.0) for f in range(3) for c in range(3)]
        texture = f'<TextureCoordinate{field("point", "MFVec2f", places)}/>'
        if self.style == "triangles":
            # Indexed triangles share one index, so their corners are told apart by point.
            texture = f'<TextureCoordinate{field("point", "MFVec2f", [(i / 16, 0.0) for i in range(5)])}/>'
            shape = ("IndexedTriangleSet", field("index", "MFInt32", flat(FACES)))
        else:
            index = flat((*f, -1) for f in FACES)
            attributes = (field("coordIndex", "MFInt32", index)
                          + field("texCoordIndex", "MFInt32",
                                  flat((3 * f, 3 * f + 1, 3 * f + 2, -1) for f in range(3))))
            if self.style == "indexed":
                attributes += field("normalIndex", "MFInt32",
                                    flat((*row, -1) for row in self.normal_index))
            elif self.style.startswith("face"):
                attributes += ' normalPerVertex="false"'
                if self.style == "face-indexed":
                    attributes += field("normalIndex", "MFInt32", self.face_index)
            shape = "IndexedFaceSet", attributes
        bulge = ""
        if self.bulge:
            indices, vectors, amount = self.bulge
            bulge = (f'<HAnimDisplacer DEF="{name}_Bulge" containerField="displacers"'
                     f'{field("weight", "SFFloat", amount)}{field("coordIndex", "MFInt32", indices)}'
                     f'{field("displacements", "MFVec3f", vectors)}/>')
        joints = "".join(f'<HAnimJoint USE="{name}_{j}" containerField="joints"/>' for j in JOINTS)
        return (f'<HAnimHumanoid DEF="{name}" name="SkinModel"{attrs}>'
                f'{joint("Root", joint("Limb") + joint("Side"))}{joints}'
                f'<Coordinate DEF="{name}_{"Points" if self.bound else "Base"}" containerField="skinCoord"'
                f'{field("point", "MFVec3f", self.elsewhere)}/>{normal}{binding}{bulge}'
                f'<Shape DEF="{name}_Skin" containerField="skin"><Appearance><Material/></Appearance>'
                f'<{shape[0]} solid="false"{shape[1]}><Coordinate USE="{name}_{"Points" if self.bound else "Base"}"/>'
                f'{used}{texture}</{shape[0]}></Shape></HAnimHumanoid>')

    def blend(self, i, value, moved):
        """The parts of point i's value that its joints move, and the part they leave."""
        held = self.holds[i]
        if not held:
            return value
        total = sum(held.values())
        out = xm.scale(value, max(0.0, 1.0 - total))
        for j, w in held.items():
            out = xm.add(out, xm.scale(moved(j, value), w / max(1.0, total)))
        return out

    def world(self, values):
        """Each joint's map to the humanoid's coordinate system for (T, R, S) values."""
        maps = {}
        for joint in JOINTS:
            local = placed(*values[joint], *self.fixed[joint])
            maps[joint] = compose(maps[PARENT[joint]], local) if PARENT[joint] else local
        return maps

    def predict(self, sends):
        p = Prediction()
        pose, normals, weight = dict(self.pose), self.own or self.normals, 0.0
        base, swollen = self.points, dict(zip(*self.bulge[:2])) if self.bulge else {}
        by_tick = {s.tick: s for s in sends}
        outer = placed(*self.humanoid)
        outer_normal = normal_matrix(outer[0])
        bind = {j: inverse(m) for j, m in self.world(self.rest).items()} if self.bound else None
        for tick in range(self.clock.ticks):
            if event := by_tick.get(tick):
                part, _, what = event.field.partition(".")
                if part == "Morph":
                    weight = event.value
                elif part == "Normal":
                    normals = self.own or event.value
                elif part == "Base":
                    base = event.value
                else:
                    slot = ("translation", "rotation", "scale").index(what)
                    values = list(pose[part])
                    values[slot] = event.value
                    pose[part] = tuple(values)
            if tick not in self.mesh_ticks:
                continue
            joints = self.world(pose)
            moves = {j: compose(m, bind[j]) if bind else m for j, m in joints.items()}
            places = []
            for i, point in enumerate(base):
                if i in swollen:
                    point = xm.add(point, xm.scale(swollen[i], self.bulge[2]))
                held = self.holds[i]
                total = sum(held.values())
                place = self.blend(i, point, lambda j, q: apply(moves[j], q))
                offset = None
                if weight and i in self.morph_index:
                    offset = xm.scale(self.morph[self.morph_index.index(i)], weight)
                    place = xm.add(place, linear(joints[self.owner][0], offset))
                rule = ("displace" if offset else "bulge" if i in swollen else "edited" if tick == 1
                        else "bind-pose" if bind else "unheld" if not held
                        else "partial" if total < 1.0 else "excess" if total > 1.0 else "one-joint" if len(held) == 1 else "blend")
                places.append((apply(outer, place), rule))
            checks = p.frames[tick] = []
            for f, face in enumerate(FACES):
                for c, i in enumerate(face):
                    place, rule = places[i]
                    checks.append(self.check(f, c, "positions", place, rule))
                    n = self.corner_normal(f, c)
                    if self.normals:
                        vector = self.blend(
                            i, normals[n], lambda j, v: linear(normal_matrix(moves[j][0]), v))
                        checks.append(self.check(
                            f, c, "normals", xm.normalize(linear(outer_normal, vector)),
                            self.normal_rule(i, weight, moves)))
                    else:
                        checks.append(self.generated(f, c, places, weight))
                    if self.tangents:
                        vector = self.blend(
                            i, self.tangents[n][:3], lambda j, v: linear(moves[j][0], v))
                        want = xm.normalize(linear(outer[0], vector))
                        checks.append(self.check(f, c, "tangents", (*want, self.tangents[n][3]),
                                                 "tangent"))
        return p

    def displaced(self, i, weight):
        return (weight and i in self.morph_index) or (self.bulge and i in self.bulge[0])

    def normal_rule(self, i, weight, moves):
        held = self.holds[i]
        if self.displaced(i, weight):
            return "normal-displaced"
        if not held:
            return "normal-unheld"
        if len(held) > 1 or sum(held.values()) < 1.0:
            return "normal-blend"
        if not keeps_angles(moves[next(iter(held))][0]):
            return "normal-stretch"
        if self.bound:
            return "normal-binding"
        if self.own:
            return "normal-own"
        return "normal-turn" if self.style in ("vertex", "triangles") else "normal-source"

    def generated(self, f, c, places, weight):
        held = [self.holds[i] for i in FACES[f]]
        moved = any(self.displaced(i, weight) for i in FACES[f])
        a, b, d = (places[i][0] for i in FACES[f])
        whole = (not moved and len(held[0]) < 2 and sum(held[0].values()) in (0, 1.0)
                 and all(h == held[0] for h in held))
        return self.check(f, c, "normals", xm.normalize(cross(xm.sub(b, a), xm.sub(d, a))),
                          "generated" if whole else "generated-bent")

    def check(self, face, corner, stream, want, rule):
        """The stream's value, in world coordinates, at one corner of one face."""
        if self.style == "triangles":
            mark = [i / 16 for i in FACES[face]]
        else:
            mark = [(3 * face + c) / 16 for c in range(3)]
        width = 4 if stream == "tangents" else 3

        def seen(item):
            skinned = item.get("skinned")
            if skinned is None or skinned.get(stream) is None:
                return None
            at = item["indices"] or range(len(item["positions"]) // 3)
            for t in range(0, len(at), 3):
                corners = list(at[t:t + 3])
                marks = [item["texcoords"][2 * int(k)] for k in corners]
                if sorted(marks) == sorted(mark):
                    k = int(corners[marks.index(mark[corner])]) * width
                    return tuple(skinned[stream][k:k + width])
            return None

        def check(item):
            if self.rules[rule].kind == "open":
                return None
            got = seen(item)
            if got is None:
                return False
            m = item["world"]
            rows = tuple(tuple(m[4 * k + r] for k in range(3)) for r in range(3))
            if stream == "positions":
                got = apply((rows, tuple(m[12:15])), got)
            elif stream == "normals":
                got = xm.normalize(linear(normal_matrix(rows), got)) if any(got) else got
            else:
                got = (*(xm.normalize(linear(rows, got[:3])) if any(got[:3]) else got[:3]), got[3])
            size = max(1.0, max(map(abs, want)))
            return all(math.isfinite(a) and abs(a - b) <= TOLERANCE * size for a, b in zip(got, want))

        text = " ".join(f"{x:.6g}" for x in want)
        return FrameCheck("Skin", rule, f"{stream} of face {face} corner {corner} = {text}",
                          check, "mesh")


MODELS = [HAnimSkin]

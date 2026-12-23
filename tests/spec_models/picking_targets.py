"""Which objects a pick sensor picks (ISO/IEC 19775-1 clause 38), read from the clause.

One model per pick sensor. The sensor sits in a moved, turned and uniformly
scaled Transform. Its targets are Transforms holding a Box or a Sphere: two
named in pickTarget (one sometimes an Inline) and two that events put in and
take out of a PickableGroup. Events also move targets and change enabled,
objectType, matchCriterion, pickTarget, pickingGeometry and the group's
pickable, objectType and visible. The model predicts the nodes pickedGeometry
holds, in the order sortOrder asks for, and isActive.

Targets are only translated, so the bounding box of each is the same in its own
coordinate system and in the world's. Where the clause leaves the measured
distance open, every order that no measure rules out is accepted.
"""

from __future__ import annotations

import itertools
import math
import random

from . import x3dmath as xm
from ._pointing_detail import invert, point, transform, transform_attrs
from .framework import ACT, Model, Prediction, Rule, Send, act, encode, exact, one_of
from .picking import (
    box_sdf,
    cone_sdf,
    cylinder_sdf,
    draw_object_filter,
    match_object_type,
    segment_box,
)

SORTS = ("ANY", "CLOSEST", "ALL", "ALL_SORTED")
FACE = 1e-3         # relative: a flat face this near decides nothing
ROUND = 0.08        # relative: a sphere may be tested as a mesh of flat faces
TARGETS = ("1", "2", "3", "4")
MEMBERS = ("3", "4")                    # the targets the PickableGroup may hold
LABELS = ("S.objectType", "S.matchCriterion", "PG.objectType")
CORNERS = tuple(itertools.product((-1.0, 1.0), repeat=3))
GRID = tuple(itertools.product((-1.0, 0.0, 1.0), repeat=3))


def spot(centre, half, unit) -> tuple:
    return tuple(c + h * u for c, h, u in zip(centre, half, unit))


def orders(hits: dict[str, tuple[float, float]]) -> list[list[str]]:
    """The orders nearest first of targets whose distances lie in the given intervals."""
    return [list(order) for order in itertools.permutations(hits)
            if all(hits[a][0] <= hits[b][1] for a, b in itertools.combinations(order, 2))]


class State:
    """What the inputs change."""

    def __init__(self, model: "PickedTargets"):
        self.pos = dict(model.pos)
        self.enabled = model.enabled
        self.wanted, self.criterion = model.wanted, model.criterion
        self.label, self.pickable, self.visible = model.label, model.pickable, True
        self.members = list(model.members)
        self.named = ["T1", "T2", "PG"]
        self.probe = 0

    def apply(self, s: Send) -> None:
        if s.type == ACT:
            _, fname, *nodes = str(s.value).replace("{name}_", "").split()
            if fname == "PG.addChildren":
                self.members += [n[1] for n in nodes if n[1] not in self.members]
            elif fname == "PG.removeChildren":
                self.members = [m for m in self.members if f"T{m}" not in nodes]
            elif fname == "PG.children":
                self.members = [n[1] for n in nodes]
            elif fname == "S.pickTarget":
                self.named = nodes
            else:
                self.probe = int(nodes[0][1])
        elif s.field.endswith(".set_translation"):
            self.pos[s.field[1]] = s.value
        else:
            setattr(self, {"S.enabled": "enabled", "S.objectType": "wanted",
                           "S.matchCriterion": "criterion", "PG.objectType": "label",
                           "PG.pickable": "pickable", "PG.visible": "visible"}[s.field], s.value)

    def candidates(self) -> list[str]:
        out = [t[1] for t in self.named if t != "PG"
               and match_object_type(self.wanted, ("ALL",), self.criterion)]
        if ("PG" in self.named and self.pickable
                and match_object_type(self.wanted, self.label, self.criterion)):
            out += self.members
        return out


class PickedTargets(Model):
    """What the four models share; a subclass gives the picking geometry."""

    root = "Group"
    solo = True             # a second model of each sensor, with the nodes around it
    ticks = 32
    unordered = False       # 38.4.3: sortOrder has no distances to go by
    distance = ""

    def __init_subclass__(cls, **kwargs):
        super().__init_subclass__(**kwargs)
        cls.parts = {"S": cls.node, "PG": "PickableGroup",
                     **{f"T{t}": "Transform" for t in TARGETS}}
        cls.stored = {"S.pickedGeometry": "MFNode", "S.isActive": "SFBool"}
        cls.covers = (
            *(f"S.{f}" for f in ("enabled", "objectType", "matchCriterion", "pickTarget",
                                 "pickingGeometry", "intersectionType", "sortOrder",
                                 "pickedGeometry", "isActive")),
            *(f"PG.{f}" for f in ("children", "addChildren", "removeChildren", "pickable",
                                  "objectType", "visible")))
        cls.rules = {
            "none": Rule("38.3.2", "pickedGeometry holds the nodes found to intersect the picking "
                         "geometry by the last picking operation: none when it finds none."),
            "one": Rule("38.3.2", "With one object picked, every sortOrder reports it: its "
                        "geometry node (finding PICKED-GEOMETRY-NODE).", "reading"),
            "any": Rule("38.3.2", "ANY reports a single one of the picked objects."),
            "all": Rule("38.3.2", "ALL reports every picked object."),
            "bounds": Rule("38.3.2", "BOUNDS intersects the picking geometry with the bounding "
                           "box of the object."),
            "geometry": Rule("38.3.2", "GEOMETRY intersects the picking geometry with the "
                             "geometry of the object."),
            "wrapper": Rule("38.2.3", "An object inside an Inline is reported as the Inline."),
            "labels": Rule("38.3.2", "objectType and matchCriterion, as last set on the sensor "
                           "and the group, decide which objects are tested; an object in no "
                           "PickableGroup counts as labelled ALL (finding PICK-MODEL-READINGS).",
                           "reading"),
            "members": Rule("38.4.2", "The PickableGroup's present children are tested, after "
                            "addChildren, removeChildren or a new children list."),
            "hidden": Rule("38.3.1", "Objects are picked whether or not they are visible."),
            "active": Rule("38.3.2", "isActive is TRUE while there is a picked item, and FALSE "
                           "otherwise."),
            "disabled": Rule("38.2.2", "A disabled sensor is not evaluated and is inactive."),
        }
        if cls.unordered:
            cls.rules["closest"] = Rule("38.4.3", "CLOSEST means ANY.")
            cls.rules["sorted"] = Rule("38.4.3", "ALL_SORTED means ALL.")
        else:
            clause, how = cls.distance
            cls.rules["closest"] = Rule(clause, f"CLOSEST reports the picked object nearest {how}.")
            cls.rules["sorted"] = Rule(clause, "ALL_SORTED reports every picked object, nearest "
                                       f"{how} first.")

    def configure(self, rng: random.Random) -> None:
        self.tag = "N0"             # the DEF prefix of the instance, set by xml()
        self.sort = rng.choice(SORTS)
        self.bounds = rng.random() < 0.5
        self.inline = rng.random() < 0.3
        self.round = {t: rng.random() < 0.6 for t in TARGETS}
        self.half = {}
        for t in TARGETS:
            r = xm.f32(rng.uniform(0.4, 0.9))
            self.half[t] = ((r, r, r) if self.round[t] else
                            tuple(xm.f32(rng.uniform(0.3, 0.9)) for _ in range(3)))
        self.pos = {t: self.place(rng) for t in TARGETS}
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        s = rng.choice([1.0, 0.5, 2.0])
        self.placing = (tuple(rng.uniform(-0.5, 0.5) for _ in range(3)),
                        (*axis, rng.uniform(-3, 3)), (s, s, s))
        self.scale = s
        self.to_local = invert(transform(*self.placing))
        self.probes = [self.draw_probe(rng), self.draw_probe(rng)]
        self.enabled = rng.random() < 0.9
        self.wanted, self.label, self.criterion = (("ALL",), ("ALL",), "MATCH_ANY")
        if rng.random() < 0.4:
            self.wanted, self.label, self.criterion = draw_object_filter(rng)
        self.pickable = rng.random() < 0.85
        self.members = [m for m in MEMBERS if rng.random() < 0.6]
        for k in range(1, self.clock.ticks):
            if rng.random() < 0.4:
                self.sends.append(self.edit(rng, k))

    def place(self, rng) -> tuple:
        return tuple(xm.f32(rng.uniform(-1.4, 1.4)) for _ in range(3))

    def edit(self, rng, k: int) -> Send:
        def some(names, least=0):
            return " ".join("{name}_" + n for n in rng.sample(names, rng.randint(least, len(names))))

        members = [f"T{m}" for m in MEMBERS]
        kind = rng.choice(["move"] * 4 + ["add", "remove", "children", "targets", "probe",
                                          "enabled", "wanted", "label", "criterion", "pickable",
                                          "visible"])
        if kind == "move":
            return Send(k, f"T{rng.choice(TARGETS)}.set_translation", "SFVec3f", self.place(rng))
        if kind == "add":
            return act(k, f"send {{name}}_PG.addChildren {some(members, 1)}")
        if kind == "remove":
            return act(k, f"send {{name}}_PG.removeChildren {some(members, 1)}")
        if kind == "children":
            return act(k, f"send {{name}}_PG.children {some(members)}")
        if kind == "targets":
            return act(k, f"send {{name}}_S.pickTarget {some(['T1', 'T2', 'PG'])}")
        if kind == "probe":
            return act(k, f"send {{name}}_S.pickingGeometry {{name}}_P{rng.randrange(2)}")
        if kind == "criterion":
            return Send(k, "S.matchCriterion", "SFString", draw_object_filter(rng)[2])
        if kind in ("wanted", "label"):
            field = "S.objectType" if kind == "wanted" else "PG.objectType"
            return Send(k, field, "MFString", draw_object_filter(rng)[0])
        field = {"enabled": "S.enabled", "pickable": "PG.pickable", "visible": "PG.visible"}[kind]
        return Send(k, field, "SFBool", rng.random() < 0.7)

    # The scene.

    def solid(self, t: str, label: str = "") -> str:
        if self.round[t]:
            return f'<Shape><Sphere{label} radius="{encode("SFFloat", self.half[t][0])}"/></Shape>'
        size = encode("SFVec3f", tuple(2 * h for h in self.half[t]))
        return f'<Shape><Box{label} size="{size}"/></Shape>'

    def target_xml(self, name: str, t: str) -> str:
        label = f' DEF="{name}_G{t}"'
        body = (f'<Inline{label} url=\'"{name}-part.x3d"\'/>' if t == "2" and self.inline
                else self.solid(t, label))
        return (f'<Transform DEF="{name}_T{t}" translation="{encode("SFVec3f", self.pos[t])}">'
                f'{body}</Transform>')

    def files(self, name: str) -> dict[str, str | bytes]:
        if not self.inline:
            return {}
        return {f"{name}-part.x3d": '<X3D profile="Full" version="4.0"><Scene>'
                                    f'{self.solid("2")}</Scene></X3D>'}

    def xml(self, name: str) -> str:
        self.tag = name
        probes = [self.probe_xml(name, i, p) for i, p in enumerate(self.probes)]
        shelf = "".join(self.target_xml(name, m) for m in MEMBERS)
        held = "".join(f'<Transform USE="{name}_T{m}"/>' for m in self.members)
        group = (f'<PickableGroup DEF="{name}_PG" pickable="{encode("SFBool", self.pickable)}" '
                 f'objectType=\'{encode("MFString", self.label)}\'>{held}</PickableGroup>')
        # Targets and probes not in use wait in a Switch that chooses nothing.
        return (f'<Group DEF="{name}"><Switch whichChoice="-1">{shelf}'
                f'<Shape>{probes[1]}</Shape></Switch>'
                f'{self.target_xml(name, "1")}{self.target_xml(name, "2")}{group}'
                f'<Transform {transform_attrs(*self.placing)}>'
                f'<{self.node} DEF="{name}_S" enabled="{encode("SFBool", self.enabled)}" '
                f'intersectionType="{"BOUNDS" if self.bounds else "GEOMETRY"}" '
                f'sortOrder="{self.sort}" matchCriterion="{self.criterion}" '
                f'objectType=\'{encode("MFString", self.wanted)}\'>'
                + probes[0].replace(" DEF=", ' containerField="pickingGeometry" DEF=', 1) +
                f'<Transform USE="{name}_T1" containerField="pickTarget"/>'
                f'<Transform USE="{name}_T2" containerField="pickTarget"/>'
                f'<PickableGroup USE="{name}_PG" containerField="pickTarget"/>'
                f'</{self.node}></Transform></Group>')

    # What a subclass gives. Probes and centres are in the sensor's coordinates
    # except where a method says otherwise.

    def draw_probe(self, rng):
        raise NotImplementedError

    def probe_xml(self, name: str, i: int, probe) -> str:
        """The geometry node alone, its DEF the first attribute."""
        raise NotImplementedError

    def reach(self, probe, centre, half, ball: bool) -> tuple[float, float] | bool | None:
        """The interval the distance to a picked object lies in; False for an object
        not picked, None where the clause or rounding does not decide. The object
        is a box about centre in world coordinates, or a ball."""
        raise NotImplementedError

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        state = State(self)
        waiting = sorted(sends, key=lambda s: s.tick)
        edited: str | None = None
        for k in range(self.clock.ticks):
            # 38.2.2: a frame reports what the frame before it, or the file, set up.
            self.report(p, k, state, edited)
            edited = None
            while waiting and waiting[0].tick == k:
                s = waiting.pop(0)
                before = state.candidates()
                state.apply(s)
                if state.candidates() != before:
                    edited = ("members" if s.type == ACT and "_PG." in str(s.value) else
                              "labels" if s.field in LABELS else None)
        return p

    def report(self, p: Prediction, k: int, state: State, edited: str | None) -> None:
        if not state.enabled:
            p.store(k, "S.isActive", exact(False), "disabled")
            return
        hits: dict[str, tuple[float, float]] = {}
        for t in state.candidates():
            found = self.reach(self.probes[state.probe], state.pos[t], self.half[t],
                               self.round[t] and not self.bounds)
            if found is None:
                return
            if found is not False:
                hits[t] = found
        p.store(k, "S.isActive", exact(bool(hits)), "active")
        names = {t: f"{self.tag}_G{t}" for t in hits}
        if not hits:
            want, rule = exact([]), "none"
        elif self.sort == "ANY" or self.unordered and self.sort == "CLOSEST":
            want = one_of(*[[names[t]] for t in hits])
            rule = self.sort.lower()
        elif self.sort == "ALL" or self.unordered:
            want = one_of(*[[names[t] for t in o] for o in itertools.permutations(hits)])
            rule = "all" if self.sort == "ALL" else "sorted"
        elif self.sort == "CLOSEST":
            want = one_of(*[[names[o[0]]] for o in orders(hits)])
            rule = "closest"
        else:
            want = one_of(*[[names[t] for t in o] for o in orders(hits)])
            rule = "sorted"
        # Credit the more particular statement where one decided this value.
        if edited is not None:
            rule = edited
        elif not state.visible and any(t in MEMBERS for t in hits):
            rule = "hidden"
        elif len(hits) == 1:
            t = next(iter(hits))
            rule = "wrapper" if t == "2" and self.inline else "one"
        elif not hits and any(self.round[t] for t in state.candidates()) and not self.bounds:
            # A ball missed although its bounding box is met.
            boxes = [self.reach(self.probes[state.probe], state.pos[t], self.half[t], False)
                     for t in state.candidates()]
            if any(b not in (None, False) for b in boxes):
                rule = "geometry"
        if self.bounds and hits and any(
                self.round[t] and self.reach(self.probes[state.probe], state.pos[t],
                                             self.half[t], True) is False for t in hits):
            rule = "bounds"         # a box met although the ball in it is missed
        p.store(k, "S.pickedGeometry", want, rule)


class LinePickTargets(PickedTargets):
    node = "LinePickSensor"
    distance = ("38.4.1", "the start of the segment, its first vertex")

    def draw_probe(self, rng):
        c = self.pos[rng.choice(TARGETS)]
        c = tuple(x + rng.uniform(-0.6, 0.6) for x in c)
        d = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        return tuple(tuple(xm.f32(x) for x in point(self.to_local, xm.add(c, xm.scale(d, end))))
                     for end in (rng.uniform(4, 6), -rng.uniform(4, 6)))

    def probe_xml(self, name, i, probe):
        return (f'<IndexedLineSet DEF="{name}_P{i}" coordIndex="0 1">'
                f'<Coordinate point="{encode("MFVec3f", probe)}"/></IndexedLineSet>')

    def reach(self, probe, centre, half, ball):
        to_world = transform(*self.placing)
        a, b = (point(to_world, p) for p in probe)
        if not ball:
            found = segment_box(a, b, centre, half)
            if found == "open":
                return None
            return (found[0][0] - FACE, found[0][0] + FACE) if found else False
        d, out = xm.sub(b, a), xm.sub(a, centre)
        length = math.sqrt(xm.dot(d, d))
        nearest = -xm.dot(out, d) / length
        miss = math.sqrt(max(0.0, xm.dot(out, out) - nearest * nearest))
        if miss >= half[0] * (1 + FACE):
            return False
        if miss > half[0] * (1 - ROUND):
            return None
        first = nearest - math.sqrt(half[0] ** 2 - miss ** 2)
        inner = nearest - math.sqrt(max(0.0, (half[0] * (1 - ROUND)) ** 2 - miss ** 2))
        return (first / length - FACE, inner / length + FACE)


class PointPickTargets(PickedTargets):
    node = "PointPickSensor"
    unordered = True

    def draw_probe(self, rng):
        out = []
        for _ in range(rng.randint(1, 3)):
            c = self.pos[rng.choice(TARGETS)]
            out.append(tuple(xm.f32(x) for x in point(
                self.to_local, tuple(x + rng.uniform(-0.8, 0.8) for x in c))))
        return tuple(out)

    def probe_xml(self, name, i, probe):
        return (f'<PointSet DEF="{name}_P{i}"><Coordinate point="{encode("MFVec3f", probe)}"/>'
                '</PointSet>')

    def reach(self, probe, centre, half, ball):
        to_world = transform(*self.placing)
        near = False
        for local in probe:
            p = xm.sub(point(to_world, local), centre)
            if ball:
                r = math.sqrt(xm.dot(p, p)) / half[0]
                inside, close = r < 1 - ROUND, r < 1 + FACE
            else:
                r = max(abs(x) / h for x, h in zip(p, half))
                inside, close = r < 1 - FACE, r < 1 + FACE
            if inside:
                return (0.0, 0.0)
            near = near or close
        return None if near else False


class PrimitivePickTargets(PickedTargets):
    node = "PrimitivePickSensor"
    distance = ("38.4.4", "the vertex of a Cone or the centre of a Box, Cylinder or Sphere")

    def draw_probe(self, rng):
        kind = rng.choice(["Box", "Sphere", "Cylinder", "Cone"])
        a, b, c = (rng.uniform(1.0, 2.2) for _ in range(3))
        if kind == "Cone":
            b *= 2          # far enough from vertex to centre to tell them apart
        return (kind, *(xm.f32(x / self.scale) for x in (a, b, c)))

    def probe_xml(self, name, i, probe):
        kind, a, b, c = probe
        size = {"Box": f'size="{encode("SFVec3f", (a, b, c))}"',
                "Sphere": f'radius="{encode("SFFloat", a)}"',
                "Cylinder": f'radius="{encode("SFFloat", a)}" height="{encode("SFFloat", b)}"',
                "Cone": f'bottomRadius="{encode("SFFloat", a)}" height="{encode("SFFloat", b)}"'}
        return f'<{kind} DEF="{name}_P{i}" {size[kind]}/>'

    @staticmethod
    def depth(probe, p) -> float:
        kind, a, b, c = probe
        if kind == "Box":
            return box_sdf(p, (a / 2, b / 2, c / 2))
        if kind == "Sphere":
            return math.sqrt(xm.dot(p, p)) - a
        return cylinder_sdf(p, a, b) if kind == "Cylinder" else cone_sdf(p, a, b)

    def reach(self, probe, centre, half, ball):
        def depth(world):
            return self.depth(probe, point(self.to_local, world)) * self.scale

        apex = (0.0, probe[2] / 2, 0.0) if probe[0] == "Cone" else (0.0, 0.0, 0.0)
        origin = point(transform(*self.placing), apex)
        away = xm.sub(centre, origin)
        middle = math.sqrt(xm.dot(away, away))
        if ball:
            gap = depth(centre) - half[0]
            if gap > FACE:
                return False
            if gap > -ROUND * half[0]:
                return None
            surface = max(0.0, middle - half[0])
        else:
            if depth(centre) > math.sqrt(xm.dot(half, half)):
                return False
            if not any(depth(spot(centre, half, g)) < -ROUND * min(half) for g in GRID):
                return None
            surface = max(0.0, box_sdf(away, half))
        # The clause does not say which point of the object is measured to: its
        # centre, its nearest point and anything between are accepted.
        return (surface, middle)


class VolumePickTargets(PickedTargets):
    node = "VolumePickSensor"
    distance = ("38.4.5", "the centre of the picking geometry's bounds, measured between the "
                "centres of the bounds,")

    def draw_probe(self, rng):
        half = tuple(rng.uniform(0.9, 1.8) / self.scale for _ in range(3))
        centre = tuple(rng.uniform(-0.5, 0.5) / self.scale for _ in range(3))
        return tuple(xm.f32(x) for x in half), tuple(xm.f32(x) for x in centre)

    def probe_xml(self, name, i, probe):
        half, centre = probe
        points = [spot(centre, half, u) for u in CORNERS]
        return (f'<IndexedFaceSet DEF="{name}_P{i}" coordIndex="0 1 3 2 -1 4 6 7 5 -1 0 4 5 1 -1 '
                f'2 3 7 6 -1 0 2 6 4 -1 1 5 7 3"><Coordinate point="{encode("MFVec3f", points)}"/>'
                '</IndexedFaceSet>')

    def reach(self, probe, centre, half, ball):
        size, middle = probe

        def depth(world):
            return box_sdf(xm.sub(point(self.to_local, world), middle), size) * self.scale

        between = math.sqrt(xm.dot(*[xm.sub(
            centre, point(transform(*self.placing), middle))] * 2))
        found = (between - FACE, between + FACE)
        if ball:
            # Where the vertices of a Sphere lie is not stated, only that they are on it.
            if depth(centre) < -half[0] - FACE and max(
                    depth(spot(centre, half, u)) for u in CORNERS) < 0:
                return found
            return False if depth(centre) > half[0] + FACE else None
        corners = [depth(spot(centre, half, u)) for u in CORNERS]
        if min(corners) < -FACE:
            return found
        return False if depth(centre) > math.sqrt(xm.dot(half, half)) + FACE else None


MODELS = [LinePickTargets, PointPickTargets, PrimitivePickTargets, VolumePickTargets]

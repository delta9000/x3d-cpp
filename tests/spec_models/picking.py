"""Picking (ISO/IEC 19775-1 clause 38), read from the clause.

LinePickSensor with intersectionType GEOMETRY, a one-segment IndexedLineSet
in a moved, turned and uniformly scaled Transform, and three Box
targets in Transforms of their own. Picking is set up in one frame and
reported at the start of the next (38.2.2); every face crossing is a picked
point, with the face's outward normal, in the sensor's coordinate system
(38.2.3), and its texture coordinate; sort order follows the segment from its first vertex (38.4.1).

Not modelled: a segment that starts or ends inside a box or within 0.1% of a
face, a hit within 0.1% of a box edge, a segment parallel to a face it
touches (coplanar cases are in the scene suite); sortOrder ANY and
intersectionType BOUNDS for the points. Which objects are picked, and
pickedGeometry, are in picking_targets.py.
"""

from __future__ import annotations

import itertools
import math
import random

from . import x3dmath as xm
from .framework import ANY, MAY, OPEN, Model, Prediction, Rule, Send, encode, exact, one_of
from ._pointing_detail import box_texcoord, direction, invert, point, transform, transform_attrs

MARGIN = 1e-3
OBJECT_LABELS = ("TERRAIN", "WATER", "WALL")


def segment_box(p0, p1, center, half):
    """Crossings of segment p0->p1 with a box surface as [(t, axis, sign)], None, or "open"."""
    d = xm.sub(p1, p0)
    lo_t, hi_t, axis_in = 0.0, 1.0, None
    inside0 = all(abs(p0[i] - center[i]) < half[i] for i in range(3))
    inside1 = all(abs(p1[i] - center[i]) < half[i] for i in range(3))
    for i in range(3):
        for p in (p0, p1):
            gap = abs(abs(p[i] - center[i]) - half[i])
            if gap <= MARGIN * half[i] and all(
                    abs(p[j] - center[j]) <= half[j] * (1 + MARGIN) for j in range(3) if j != i):
                return "open"        # an end point on a face
    if inside0 or inside1:
        # A segment from inside: one end in the box.
        return "open"
    t_in = -1.0
    for i in range(3):
        if abs(d[i]) < 1e-12:
            if abs(p0[i] - center[i]) > half[i]:
                return None
            if abs(abs(p0[i] - center[i]) - half[i]) <= MARGIN * half[i]:
                return "open"
            continue
        a = (center[i] - half[i] - p0[i]) / d[i]
        b = (center[i] + half[i] - p0[i]) / d[i]
        near, far = min(a, b), max(a, b)
        if near > t_in:
            t_in, axis_in = near, i
        hi_t = min(hi_t, far)
        lo_t = max(lo_t, near)
    if lo_t > hi_t or axis_in is None or t_in < 0.0 or t_in > 1.0:
        # Near misses close to an edge or corner are undecided.
        if axis_in is not None and 0.0 <= t_in <= 1.0 and lo_t - hi_t < MARGIN:
            return "open"
        return None
    t_out, axis_out = 2.0, None
    for i in range(3):
        if abs(d[i]) < 1e-12:
            continue
        a = (center[i] - half[i] - p0[i]) / d[i]
        b = (center[i] + half[i] - p0[i]) / d[i]
        if max(a, b) < t_out:
            t_out, axis_out = max(a, b), i
    out = []
    for t, axis, outward in ((t_in, axis_in, -1.0), (t_out, axis_out, 1.0)):
        hit = xm.add(p0, xm.scale(d, t))
        for j in range(3):
            if j != axis and abs(abs(hit[j] - center[j]) - half[j]) <= MARGIN * half[j]:
                return "open"        # on an edge
        sign = outward if d[axis] > 0 else -outward
        out.append((t, axis, sign))
    return out


class LinePickSensor(Model):
    node = "LinePickSensor"
    root = "Group"
    parts = {"S": "LinePickSensor", "T1": "Transform", "T2": "Transform", "T3": "Transform",
             "Line": "Coordinate"}
    outputs = {"S.isActive": "SFBool", "S.pickedPoint": "MFVec3f", "S.pickedNormal": "MFVec3f",
               "S.pickedTextureCoordinate": "MFVec3f"}
    covers = ("S.pickingGeometry", "S.pickTarget", "S.sortOrder", "S.intersectionType",
              "S.isActive", "S.pickedPoint", "S.pickedNormal", "S.pickedTextureCoordinate")
    rules = {
        "next-frame": Rule(
            "38.2.2", "What a frame sets up is reported at the start of the next frame; the scene "
            "as read is reported at the first frame.", "reading"),
        "active": Rule(
            "38.3.2", "isActive is TRUE while there is a picked item and FALSE otherwise; it is "
            "sent when that changes."),
        "point": Rule(
            "38.4.1", "Every point where the segment crosses a picked box's faces is a picked "
            "point (a box passed through gives two), in the sensor's coordinate system "
            "(38.2.3).", "reading"),
        "normal": Rule(
            "38.4.1", "Each picked point's normal is the outward unit normal of the face it lies "
            "on, in the sensor's coordinate system.", "reading"),
        "texture": Rule(
            "38.4.1", "Each picked point's texture coordinate is that of the Box face there "
            "(13.3.1), with a zero third component.", "reading"),
        "closest": Rule(
            "38.3.2", "CLOSEST reports only the box whose first crossing is nearest the segment's "
            "first vertex, its crossings nearest first.", "reading"),
        "all": Rule(
            "38.3.2", "ALL reports every picked box, in any order; each box's crossings are "
            "listed together, nearest the segment's first vertex first.", "reading"),
        "sorted": Rule(
            "38.3.2", "ALL_SORTED reports every picked box ordered by its first crossing from "
            "the segment's first vertex (38.4.1); each box's crossings are listed together, "
            "nearest first, so the points follow pickedGeometry.", "reading"),
        "send-change": Rule(
            "38.4.1", "The clause does not say when the picked fields are sent; a changed "
            "result is sent, and repeating an unchanged one is not compared.", "open"),
        "clear": Rule(
            "38.4.1", "When nothing is picked the picked fields hold no values.", "reading"),
        "undecided": Rule(
            "38.4.1", "A segment end within 0.1% of a face or inside a box, or a hit within 0.1% "
            "of an edge, is not compared.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.n = 3
        self.half = [tuple(rng.uniform(0.3, 1.0) for _ in range(3)) for _ in range(self.n)]
        self.pos = [tuple(rng.uniform(-3, 3) for _ in range(3)) for _ in range(self.n)]
        self.frame_t = tuple(rng.uniform(-2, 2) for _ in range(3))
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        self.frame_r = (*axis, rng.uniform(-3, 3))
        s = rng.choice([1.0, 1.0, 0.5, 2.0])
        self.frame_s = (s, s, s)
        self.sort = rng.choice(["CLOSEST", "ALL", "ALL_SORTED"])
        self.line = self.draw_line(rng)
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.08:
                i = rng.randrange(self.n)
                self.sends.append(Send(k, f"T{i + 1}.set_translation", "SFVec3f",
                                       tuple(xm.f32(rng.uniform(-3, 3)) for _ in range(3))))
            elif pick < 0.14:
                self.sends.append(Send(k, "Line.set_point", "MFVec3f", self.draw_line(rng)))

    def frame(self):
        return transform(self.frame_t, self.frame_r, self.frame_s)

    def draw_line(self, rng):
        """A segment through a random point near the targets, in the sensor's coordinates."""
        c = self.pos[rng.randrange(self.n)]
        c = tuple(x + rng.uniform(-0.8, 0.8) for x in c)
        d = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        a = xm.add(c, xm.scale(d, rng.uniform(3, 7)))
        b = xm.sub(c, xm.scale(d, rng.uniform(3, 7)))
        to_local = invert(self.frame())
        return [tuple(xm.f32(x) for x in point(to_local, a)),
                tuple(xm.f32(x) for x in point(to_local, b))]

    def xml(self, name: str) -> str:
        targets = "".join(
            f'<Transform DEF="{name}_T{i + 1}" translation="{encode("SFVec3f", self.pos[i])}">'
            f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.half[i]))}"/>'
            f'</Shape></Transform>' for i in range(self.n))
        uses = " ".join(f'<Transform USE="{name}_T{i + 1}" containerField="pickTarget"/>'
                        for i in range(self.n))
        frame = transform_attrs(self.frame_t, self.frame_r, self.frame_s)
        return (f'<Group DEF="{name}">{targets}<Transform {frame}>'
                f'<LinePickSensor DEF="{name}_S" intersectionType="GEOMETRY" '
                f'sortOrder="{self.sort}">'
                f'<IndexedLineSet containerField="pickingGeometry" coordIndex="0 1">'
                f'<Coordinate DEF="{name}_Line" point="{encode("MFVec3f", self.line)}"/>'
                f'</IndexedLineSet>{uses}</LinePickSensor></Transform></Group>')

    def hits(self, line, pos):
        """Per picked box, its crossings [(t, local point, local normal, texture
        coordinate)], nearest box first; None when undecided."""
        frame = self.frame()
        to_local = invert(frame)
        p0, p1 = point(frame, line[0]), point(frame, line[1])
        out = []
        for c, h in zip(pos, self.half):
            r = segment_box(p0, p1, c, h)
            if r == "open":
                return None
            if r is None:
                continue
            box = []
            for t, axis, sign in r:
                world = xm.add(p0, xm.scale(xm.sub(p1, p0), t))
                n = [0.0, 0.0, 0.0]
                n[axis] = sign
                box.append((t, point(to_local, world),
                            xm.normalize(direction(to_local, tuple(n))),
                            (*box_texcoord(xm.sub(world, c), h, (axis, sign)), 0.0)))
            out.append(box)
        out.sort(key=lambda b: b[0][0])
        return out

    @staticmethod
    def apply(s, line, pos):
        """The segment and target positions after this tick's input, if any."""
        if s is None:
            return line, pos
        if s.field == "Line.set_point":
            return list(s.value), pos
        pos = list(pos)
        pos[int(s.field[1]) - 1] = s.value
        return line, pos

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        line, pos = list(self.line), list(self.pos)
        by_tick = {s.tick: s for s in sends}
        p.initial["S.isActive"] = (exact(False), "active")
        active = False
        last = ((), (), ())    # the last result sent
        unknown = False    # an undecided frame hides what was last sent
        for k in range(self.clock.ticks):
            # Report what the previous frame (or the file) set up.
            found = self.hits(line, pos)
            if found is None:
                unknown = True
                for name in self.outputs:
                    p.emit(k, name, ANY, "undecided", OPEN)
                line, pos = self.apply(by_tick.get(k), line, pos)
                continue
            if self.sort == "CLOSEST":
                found, order = found[:1], "closest"
            else:
                order = "all" if self.sort == "ALL" else "sorted"
            now_active = bool(found)
            if unknown:
                p.emit(k, "S.isActive", exact(now_active), "active", MAY)
            elif now_active != active:
                p.note("next-frame")
                p.emit(k, "S.isActive", exact(now_active), "active")
            active = now_active
            pts = tuple(c[1] for box in found for c in box)
            nrm = tuple(c[2] for box in found for c in box)
            tex = tuple(c[3] for box in found for c in box)
            result = (pts, nrm, tex)
            if self.sort == "ALL" and len(found) > 1:
                perms = list(itertools.permutations(found))
                want_p = one_of(*[[c[1] for box in perm for c in box] for perm in perms], atol=2e-4)
                want_n = one_of(*[[c[2] for box in perm for c in box] for perm in perms], atol=2e-4)
                want_t = one_of(*[[c[3] for box in perm for c in box] for perm in perms], atol=2e-4)
            else:
                want_p, want_n = exact(list(pts), atol=2e-4), exact(list(nrm), atol=2e-4)
                want_t = exact(list(tex), atol=2e-4)
            unordered = self.sort == "ALL"
            for field, want, values, before, rule in (
                    ("S.pickedPoint", want_p, pts, last[0], "point"),
                    ("S.pickedNormal", want_n, nrm, last[1], "normal"),
                    ("S.pickedTextureCoordinate", want_t, tex, last[2], "texture")):
                changed = not same_values(values, before, unordered)
                if found:
                    p.note(order)
                    p.emit(k, field, want, rule, "must" if changed and not unknown else MAY)
                elif unknown:
                    p.emit(k, field, exact([]), "clear", MAY)
                elif changed:
                    p.emit(k, field, exact([]), "clear")
                else:
                    p.emit(k, field, exact([]), "send-change", MAY)
            last = result
            unknown = False
            line, pos = self.apply(by_tick.get(k), line, pos)
        return p


def same_values(a, b, unordered: bool) -> bool:
    """Whether two MFVec3f values are equal to 1e-6, in order or as multisets."""
    if len(a) != len(b):
        return False
    if unordered:
        a, b = sorted(a), sorted(b)
    return all(max(abs(x - y) for x, y in zip(u, v)) < 1e-6 for u, v in zip(a, b))


def match_object_type(sensor_types: tuple[str, ...], target_types: tuple[str, ...],
                      criterion: str) -> bool:
    """Whether a pick sensor's objectType/matchCriterion matches a target's objectType (38.3.1, 38.3.2)."""
    s_set, t_set = set(sensor_types), set(target_types)
    if "NONE" in s_set or "NONE" in t_set:
        return False
    if "ALL" in s_set or "ALL" in t_set:
        return True
    if criterion == "MATCH_EVERY":
        return bool(s_set) and s_set <= t_set
    if criterion == "MATCH_ONLY_ONE":
        return len(s_set & t_set) == 1
    return bool(s_set & t_set)


def draw_object_filter(rng: random.Random) -> tuple[tuple[str, ...], tuple[str, ...], str]:
    """Random (sensor_objectType, target_objectType, matchCriterion)."""
    criterion = rng.choice(["MATCH_ANY", "MATCH_EVERY", "MATCH_ONLY_ONE"])
    choices = [
        ("ALL",),
        ("NONE",),
        ("ALL", "NONE"),
        ("TERRAIN",),
        ("WATER",),
        ("TERRAIN", "WATER"),
        ("WALL",),
    ]
    return rng.choice(choices), rng.choice(choices), criterion


def box_sdf(p, half) -> float:
    """Exact signed distance from point p to axis-aligned box [-h, h] at origin."""
    qx = abs(p[0]) - half[0]
    qy = abs(p[1]) - half[1]
    qz = abs(p[2]) - half[2]
    outside = math.sqrt(max(qx, 0.0) ** 2 + max(qy, 0.0) ** 2 + max(qz, 0.0) ** 2)
    inside = min(max(qx, qy, qz), 0.0)
    return outside + inside


def cylinder_sdf(p, radius: float, height: float) -> float:
    """Exact signed distance from point p to Y-aligned solid cylinder at origin."""
    dx = math.hypot(p[0], p[2]) - radius
    dy = abs(p[1]) - height * 0.5
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0)


def cone_sdf(p, radius: float, height: float) -> float:
    """Exact signed distance from point p to Y-aligned solid cone at origin."""
    rho = math.hypot(p[0], p[2])
    y = p[1] + height * 0.5
    # Slant edge from apex (0, height) to rim (radius, 0).
    ex, ey = radius, -height
    vx, vy = rho, y - height
    t = min(1.0, max(0.0, (vx * ex + vy * ey) / (ex * ex + ey * ey)))
    d_slant = math.hypot(vx - t * ex, vy - t * ey)
    d_base = math.hypot(max(rho - radius, 0.0), y)
    dist = min(d_slant, d_base)
    inside = 0.0 <= y <= height and rho <= radius * (1.0 - y / height)
    return -dist if inside else dist


class PointPickSensor(Model):
    node = "PointPickSensor"
    root = "Group"
    parts = {"S": "PointPickSensor", "T1": "Transform", "T2": "Transform", "T3": "Transform",
             "PG": "PickableGroup", "Pts": "Coordinate"}
    outputs = {"S.isActive": "SFBool", "S.pickedPoint": "MFVec3f"}
    covers = ("S.pickingGeometry", "S.pickTarget", "S.sortOrder", "S.intersectionType",
              "S.enabled", "S.objectType", "S.matchCriterion", "S.isActive", "S.pickedPoint",
              "PG.pickable", "PG.objectType")
    rules = {
        "next-frame": Rule(
            "38.2.2", "What a frame sets up is reported at the start of the next frame; the scene "
            "as read is reported at the first frame.", "reading"),
        "active": Rule(
            "38.3.2", "isActive is TRUE while at least one point lies inside a matching target, "
            "and FALSE otherwise."),
        "disabled": Rule(
            "38.2.2", "When enabled is FALSE the sensor is not evaluated and reports inactive."),
        "point": Rule(
            "38.4.3", "Each point inside a matching target is returned in pickedPoint in the "
            "sensor's coordinate system (38.2.3); a point inside multiple targets is reported once.",
            "reading"),
        "any-closest": Rule(
            "38.4.3", "CLOSEST means ANY for PointPickSensor and reports all picked points of "
            "any one matching target."),
        "all-sorted": Rule(
            "38.4.3", "ALL_SORTED means ALL for PointPickSensor and reports all picked points."),
        "pickable-group": Rule(
            "38.4.2", "PickableGroup.pickable FALSE prevents its children from being picked."),
        "object-type": Rule(
            "38.3.1", "objectType and matchCriterion filter PickableGroup targets; ALL matches "
            "any non-NONE objectType regardless of matchCriterion"
            " (finding PICK-MODEL-READINGS).", "reading"),
        "clear": Rule(
            "38.4.3", "When nothing is picked pickedPoint holds no values.", "reading"),
        "send-change": Rule(
            "38.4.3", "The clause does not say when pickedPoint is sent; a changed result is "
            "sent, and repeating an unchanged one is not compared.", "open"),
        "undecided": Rule(
            "38.4.3", "A point within 0.1% of a target box face is not compared.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.n = 3
        self.half = [tuple(xm.f32(rng.uniform(0.5, 1.5)) for _ in range(3)) for _ in range(self.n)]
        self.pos = [tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3)) for _ in range(self.n)]
        self.frame_t = tuple(xm.f32(rng.uniform(-1.5, 1.5)) for _ in range(3))
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        self.frame_r = (*axis, xm.f32(rng.uniform(-3, 3)))
        s = rng.choice([1.0, 0.5, 2.0])
        self.frame_s = (s, s, s)
        self.sort = rng.choice(["ANY", "CLOSEST", "ALL", "ALL_SORTED"])
        self.itype = rng.choice(["GEOMETRY", "BOUNDS"])
        self.enabled = rng.random() < 0.85
        self.sensor_obj, self.pg_obj, self.criterion = draw_object_filter(rng)
        self.pg_pickable = rng.random() < 0.75
        self.points = self.draw_points(rng)
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.08:
                i = rng.randrange(self.n)
                self.sends.append(Send(k, f"T{i + 1}.set_translation", "SFVec3f",
                                       tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3))))
            elif pick < 0.14:
                self.sends.append(Send(k, "Pts.set_point", "MFVec3f", self.draw_points(rng)))
            elif pick < 0.18:
                self.sends.append(Send(k, "S.set_enabled", "SFBool", rng.random() < 0.7))
            elif pick < 0.22:
                self.sends.append(Send(k, "PG.set_pickable", "SFBool", rng.random() < 0.7))

    def frame(self):
        return transform(self.frame_t, self.frame_r, self.frame_s)

    def draw_points(self, rng: random.Random):
        to_local = invert(self.frame())
        out = []
        for _ in range(rng.randint(1, 3)):
            if rng.random() < 0.7:
                c = self.pos[rng.randrange(self.n)]
                w = tuple(c[i] + rng.uniform(-1.2, 1.2) for i in range(3))
            else:
                w = tuple(rng.uniform(-3.0, 3.0) for _ in range(3))
            out.append(tuple(xm.f32(x) for x in point(to_local, w)))
        return out

    def xml(self, name: str) -> str:
        t12 = "".join(
            f'<Transform DEF="{name}_T{i + 1}" translation="{encode("SFVec3f", self.pos[i])}">'
            f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.half[i]))}"/>'
            f'</Shape></Transform>' for i in range(2))
        pg = (f'<PickableGroup DEF="{name}_PG" pickable="{encode("SFBool", self.pg_pickable)}" '
              f'objectType=\'{encode("MFString", self.pg_obj)}\'>'
              f'<Transform DEF="{name}_T3" translation="{encode("SFVec3f", self.pos[2])}">'
              f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.half[2]))}"/>'
              f'</Shape></Transform></PickableGroup>')
        uses = (f'<Transform USE="{name}_T1" containerField="pickTarget"/> '
                f'<Transform USE="{name}_T2" containerField="pickTarget"/> '
                f'<PickableGroup USE="{name}_PG" containerField="pickTarget"/>')
        frame = transform_attrs(self.frame_t, self.frame_r, self.frame_s)
        return (f'<Group DEF="{name}">{t12}{pg}<Transform {frame}>'
                f'<PointPickSensor DEF="{name}_S" enabled="{encode("SFBool", self.enabled)}" '
                f'intersectionType="{self.itype}" sortOrder="{self.sort}" '
                f'matchCriterion="{self.criterion}" '
                f'objectType=\'{encode("MFString", self.sensor_obj)}\'>'
                f'<PointSet containerField="pickingGeometry">'
                f'<Coordinate DEF="{name}_Pts" point="{encode("MFVec3f", self.points)}"/>'
                f'</PointSet>{uses}</PointPickSensor></Transform></Group>')

    def hits(self, points, pos, pg_pickable):
        """Per matching target, its list of hitting local points, or None if undecided."""
        frame = self.frame()
        t12_match = match_object_type(self.sensor_obj, ("ALL",), self.criterion)
        t3_match = pg_pickable and match_object_type(self.sensor_obj, self.pg_obj, self.criterion)
        targets = []
        if t12_match:
            targets.append((pos[0], self.half[0]))
            targets.append((pos[1], self.half[1]))
        if t3_match:
            targets.append((pos[2], self.half[2]))
        out = []
        for c, h in targets:
            box_hits = []
            for p_local in points:
                pw = point(frame, p_local)
                if all(abs(pw[i] - c[i]) < h[i] * (1.0 - MARGIN) for i in range(3)):
                    box_hits.append(p_local)
                elif all(abs(pw[i] - c[i]) <= h[i] * (1.0 + MARGIN) for i in range(3)):
                    return None
            if box_hits:
                out.append(box_hits)
        return out

    @staticmethod
    def apply(s, points, pos, enabled, pg_pickable):
        if s is None:
            return points, pos, enabled, pg_pickable
        if s.field == "Pts.set_point":
            return list(s.value), pos, enabled, pg_pickable
        if s.field == "S.set_enabled":
            return points, pos, bool(s.value), pg_pickable
        if s.field == "PG.set_pickable":
            return points, pos, enabled, bool(s.value)
        pos = list(pos)
        pos[int(s.field[1]) - 1] = s.value
        return points, pos, enabled, pg_pickable

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        points, pos, enabled, pg_pick = list(self.points), list(self.pos), self.enabled, self.pg_pickable
        by_tick = {s.tick: s for s in sends}
        p.initial["S.isActive"] = (exact(False), "active")
        active = False
        last: tuple = ()
        unknown = False
        for k in range(self.clock.ticks):
            if not enabled:
                if unknown or active:
                    p.emit(k, "S.isActive", exact(False), "disabled", MAY if unknown else "must")
                active = False
                points, pos, enabled, pg_pick = self.apply(by_tick.get(k), points, pos, enabled, pg_pick)
                continue
            found = self.hits(points, pos, pg_pick)
            if found is None:
                unknown = True
                for name in self.outputs:
                    p.emit(k, name, ANY, "undecided", OPEN)
                points, pos, enabled, pg_pick = self.apply(by_tick.get(k), points, pos, enabled, pg_pick)
                continue
            now_active = bool(found)
            if unknown:
                p.emit(k, "S.isActive", exact(now_active), "active", MAY)
            elif now_active != active:
                p.note("next-frame")
                p.emit(k, "S.isActive", exact(now_active), "active")
            active = now_active
            if found:
                if not pg_pick or not match_object_type(self.sensor_obj, self.pg_obj, self.criterion):
                    p.note("pickable-group" if not pg_pick else "object-type")
                if self.sort in ("ANY", "CLOSEST"):
                    p.note("any-closest")
                    options = []
                    for box_pts in found:
                        for perm in itertools.permutations(box_pts):
                            options.append(list(perm))
                    want = one_of(*options, atol=2e-4)
                    pts_tuple = tuple(found[0]) if len(found) == 1 else ()
                    changed = len(found) == 1 and not same_values(pts_tuple, last, True)
                    presence = "must" if (changed and not unknown) else MAY
                    p.emit(k, "S.pickedPoint", want, "point", presence)
                    last = pts_tuple if len(found) == 1 else ()
                    unknown = len(found) > 1
                else:
                    p.note("all-sorted")
                    # Deduplicate points inside multiple overlapping targets while preserving order.
                    dedup = []
                    for box_pts in found:
                        for pt in box_pts:
                            if pt not in dedup:
                                dedup.append(pt)
                    if len(dedup) > 1 and len(dedup) <= 4:
                        perms = list(itertools.permutations(dedup))
                        want = one_of(*[list(perm) for perm in perms], atol=2e-4)
                    else:
                        want = exact(dedup, atol=2e-4)
                    pts_tuple = tuple(dedup)
                    changed = not same_values(pts_tuple, last, True)
                    p.emit(k, "S.pickedPoint", want, "point", "must" if changed and not unknown else MAY)
                    last = pts_tuple
                    unknown = False
            else:
                changed = bool(last)
                if unknown:
                    p.emit(k, "S.pickedPoint", exact([]), "clear", MAY)
                elif changed:
                    p.emit(k, "S.pickedPoint", exact([]), "clear")
                else:
                    p.emit(k, "S.pickedPoint", exact([]), "send-change", MAY)
                last = ()
                unknown = False
            points, pos, enabled, pg_pick = self.apply(by_tick.get(k), points, pos, enabled, pg_pick)
        return p


class PrimitivePickSensor(Model):
    node = "PrimitivePickSensor"
    root = "Group"
    parts = {"S": "PrimitivePickSensor", "T1": "Transform", "T2": "Transform", "PG": "PickableGroup"}
    outputs = {"S.isActive": "SFBool"}
    covers = ("S.pickingGeometry", "S.pickTarget", "S.intersectionType", "S.enabled",
              "S.objectType", "S.matchCriterion", "S.isActive", "PG.pickable", "PG.objectType")
    rules = {
        "next-frame": Rule(
            "38.2.2", "What a frame sets up is reported at the start of the next frame; the scene "
            "as read is reported at the first frame.", "reading"),
        "active": Rule(
            "38.3.2", "isActive is TRUE while the primitive intersects a matching target sphere, "
            "and FALSE otherwise."),
        "disabled": Rule(
            "38.2.2", "When enabled is FALSE the sensor is not evaluated and reports inactive."),
        "box": Rule("38.4.4", "A Box pickingGeometry picks targets intersecting its box volume."),
        "sphere": Rule("38.4.4", "A Sphere pickingGeometry picks targets intersecting its sphere."),
        "cylinder": Rule("38.4.4", "A Cylinder pickingGeometry picks targets intersecting its cylinder."),
        "cone": Rule("38.4.4", "A Cone pickingGeometry picks targets intersecting its cone."),
        "caps-ignored": Rule(
            "38.4.4", "Boolean visibility fields (top, bottom, side) on a Cylinder or Cone are "
            "ignored when picking."),
        "pickable-group": Rule(
            "38.4.2", "PickableGroup.pickable FALSE prevents its children from being picked."),
        "object-type": Rule(
            "38.3.1", "objectType and matchCriterion filter PickableGroup targets; ALL matches "
            "any non-NONE objectType regardless of matchCriterion"
            " (finding PICK-MODEL-READINGS).", "reading"),
        "undecided": Rule(
            "38.4.4", "A target sphere within 8% of its radius of touching the primitive is not "
            "compared.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.prim = rng.choice(["Box", "Sphere", "Cylinder", "Cone"])
        self.prim_size = tuple(xm.f32(rng.uniform(0.8, 2.0)) for _ in range(3))
        self.prim_r = xm.f32(rng.uniform(0.5, 1.3))
        self.prim_h = xm.f32(rng.uniform(1.0, 2.5))
        self.hide_parts = rng.random() < 0.6
        self.target_r = [xm.f32(rng.uniform(0.4, 0.9)) for _ in range(2)]
        self.pos = [tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3)) for _ in range(2)]
        self.frame_t = tuple(xm.f32(rng.uniform(-1.0, 1.0)) for _ in range(3))
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        self.frame_r = (*axis, xm.f32(rng.uniform(-3, 3)))
        s = rng.choice([1.0, 0.5, 2.0])
        self.frame_s = (s, s, s)
        self.enabled = rng.random() < 0.85
        self.sensor_obj, self.pg_obj, self.criterion = draw_object_filter(rng)
        self.pg_pickable = rng.random() < 0.75
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.10:
                i = rng.randrange(2)
                self.sends.append(Send(k, f"T{i + 1}.set_translation", "SFVec3f",
                                       tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3))))
            elif pick < 0.15:
                self.sends.append(Send(k, "S.set_enabled", "SFBool", rng.random() < 0.7))
            elif pick < 0.20:
                self.sends.append(Send(k, "PG.set_pickable", "SFBool", rng.random() < 0.7))

    def frame(self):
        return transform(self.frame_t, self.frame_r, self.frame_s)

    def prim_xml(self) -> str:
        if self.prim == "Box":
            return f'<Box containerField="pickingGeometry" size="{encode("SFVec3f", self.prim_size)}"/>'
        if self.prim == "Sphere":
            return f'<Sphere containerField="pickingGeometry" radius="{encode("SFFloat", self.prim_r)}"/>'
        if self.prim == "Cylinder":
            caps = ' top="false" bottom="false" side="false"' if self.hide_parts else ""
            return (f'<Cylinder containerField="pickingGeometry" '
                    f'radius="{encode("SFFloat", self.prim_r)}" '
                    f'height="{encode("SFFloat", self.prim_h)}"{caps}/>')
        caps = ' bottom="false" side="false"' if self.hide_parts else ""
        return (f'<Cone containerField="pickingGeometry" '
                f'bottomRadius="{encode("SFFloat", self.prim_r)}" '
                f'height="{encode("SFFloat", self.prim_h)}"{caps}/>')

    def xml(self, name: str) -> str:
        t1 = (f'<Transform DEF="{name}_T1" translation="{encode("SFVec3f", self.pos[0])}">'
              f'<Shape><Sphere radius="{encode("SFFloat", self.target_r[0])}"/></Shape></Transform>')
        pg = (f'<PickableGroup DEF="{name}_PG" pickable="{encode("SFBool", self.pg_pickable)}" '
              f'objectType=\'{encode("MFString", self.pg_obj)}\'>'
              f'<Transform DEF="{name}_T2" translation="{encode("SFVec3f", self.pos[1])}">'
              f'<Shape><Sphere radius="{encode("SFFloat", self.target_r[1])}"/></Shape></Transform>'
              f'</PickableGroup>')
        uses = (f'<Transform USE="{name}_T1" containerField="pickTarget"/> '
                f'<PickableGroup USE="{name}_PG" containerField="pickTarget"/>')
        frame = transform_attrs(self.frame_t, self.frame_r, self.frame_s)
        return (f'<Group DEF="{name}">{t1}{pg}<Transform {frame}>'
                f'<PrimitivePickSensor DEF="{name}_S" enabled="{encode("SFBool", self.enabled)}" '
                f'intersectionType="GEOMETRY" matchCriterion="{self.criterion}" '
                f'objectType=\'{encode("MFString", self.sensor_obj)}\'>'
                f'{self.prim_xml()}{uses}</PrimitivePickSensor></Transform></Group>')

    def sdf(self, p_local) -> float:
        if self.prim == "Box":
            return box_sdf(p_local, tuple(s * 0.5 for s in self.prim_size))
        if self.prim == "Sphere":
            return math.sqrt(sum(c * c for c in p_local)) - self.prim_r
        if self.prim == "Cylinder":
            return cylinder_sdf(p_local, self.prim_r, self.prim_h)
        return cone_sdf(p_local, self.prim_r, self.prim_h)

    def hits(self, pos, pg_pickable):
        """True/False, or None if a target sphere is too close to the primitive boundary."""
        to_local = invert(self.frame())
        scale = self.frame_s[0]
        checks = []
        if match_object_type(self.sensor_obj, ("ALL",), self.criterion):
            checks.append((pos[0], self.target_r[0]))
        if pg_pickable and match_object_type(self.sensor_obj, self.pg_obj, self.criterion):
            checks.append((pos[1], self.target_r[1]))
        any_hit = False
        for c_world, r_world in checks:
            cl = point(to_local, c_world)
            rl = r_world / scale
            d = self.sdf(cl)
            tol = 0.08 * rl
            if d < rl - tol:
                any_hit = True
            elif d <= rl + tol:
                return None
        return any_hit

    @staticmethod
    def apply(s, pos, enabled, pg_pickable):
        if s is None:
            return pos, enabled, pg_pickable
        if s.field == "S.set_enabled":
            return pos, bool(s.value), pg_pickable
        if s.field == "PG.set_pickable":
            return pos, enabled, bool(s.value)
        pos = list(pos)
        pos[int(s.field[1]) - 1] = s.value
        return pos, enabled, pg_pickable

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        pos, enabled, pg_pick = list(self.pos), self.enabled, self.pg_pickable
        by_tick = {s.tick: s for s in sends}
        p.initial["S.isActive"] = (exact(False), "active")
        active = False
        unknown = False
        prim_rule = self.prim.lower()
        for k in range(self.clock.ticks):
            if not enabled:
                if unknown or active:
                    p.emit(k, "S.isActive", exact(False), "disabled", MAY if unknown else "must")
                active = False
                unknown = False
                pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
                continue
            found = self.hits(pos, pg_pick)
            if found is None:
                unknown = True
                p.emit(k, "S.isActive", ANY, "undecided", OPEN)
                pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
                continue
            if unknown or found != active:
                if not unknown:
                    p.note("next-frame")
                p.note(prim_rule)
                if self.prim in ("Cylinder", "Cone") and self.hide_parts:
                    p.note("caps-ignored")
                if not pg_pick:
                    p.note("pickable-group")
                if self.sensor_obj != ("ALL",) or self.pg_obj != ("ALL",):
                    p.note("object-type")
                p.emit(k, "S.isActive", exact(found), "active", MAY if unknown else "must")
            active = found
            unknown = False
            pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
        return p


class VolumePickSensor(Model):
    node = "VolumePickSensor"
    root = "Group"
    parts = {"S": "VolumePickSensor", "T1": "Transform", "T2": "Transform", "PG": "PickableGroup"}
    outputs = {"S.isActive": "SFBool"}
    covers = ("S.pickingGeometry", "S.pickTarget", "S.intersectionType", "S.enabled",
              "S.objectType", "S.matchCriterion", "S.isActive", "PG.pickable", "PG.objectType")
    rules = {
        "next-frame": Rule(
            "38.2.2", "What a frame sets up is reported at the start of the next frame; the scene "
            "as read is reported at the first frame.", "reading"),
        "active": Rule(
            "38.3.2", "isActive is TRUE while any vertex of a matching target lies inside the "
            "convex hull volume, and FALSE otherwise."),
        "disabled": Rule(
            "38.2.2", "When enabled is FALSE the sensor is not evaluated and reports inactive."),
        "volume": Rule(
            "38.4.5", "A VolumePickSensor picks if any vertex of the target geometry intersects "
            "the convex hull of the pickingGeometry's enclosing planes."),
        "pickable-group": Rule(
            "38.4.2", "PickableGroup.pickable FALSE prevents its children from being picked."),
        "object-type": Rule(
            "38.3.1", "objectType and matchCriterion filter PickableGroup targets; ALL matches "
            "any non-NONE objectType regardless of matchCriterion"
            " (finding PICK-MODEL-READINGS).", "reading"),
        "undecided": Rule(
            "38.4.5", "A target vertex near a hull plane or a bounding overlap without a vertex "
            "inside is not compared.", "open"),
    }

    def configure(self, rng: random.Random) -> None:
        self.shape = rng.choice(["box", "octahedron"])
        self.vol_half = tuple(xm.f32(rng.uniform(0.8, 1.6)) for _ in range(3))
        self.target_half = [tuple(xm.f32(rng.uniform(0.3, 0.7)) for _ in range(3)) for _ in range(2)]
        self.pos = [tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3)) for _ in range(2)]
        self.frame_t = tuple(xm.f32(rng.uniform(-1.0, 1.0)) for _ in range(3))
        axis = xm.normalize(tuple(rng.uniform(-1, 1) for _ in range(3)))
        self.frame_r = (*axis, xm.f32(rng.uniform(-3, 3)))
        s = rng.choice([1.0, 0.5, 2.0])
        self.frame_s = (s, s, s)
        self.enabled = rng.random() < 0.85
        self.sensor_obj, self.pg_obj, self.criterion = draw_object_filter(rng)
        self.pg_pickable = rng.random() < 0.75
        for k in range(1, self.clock.ticks):
            pick = rng.random()
            if pick < 0.10:
                i = rng.randrange(2)
                self.sends.append(Send(k, f"T{i + 1}.set_translation", "SFVec3f",
                                       tuple(xm.f32(rng.uniform(-2.5, 2.5)) for _ in range(3))))
            elif pick < 0.15:
                self.sends.append(Send(k, "S.set_enabled", "SFBool", rng.random() < 0.7))
            elif pick < 0.20:
                self.sends.append(Send(k, "PG.set_pickable", "SFBool", rng.random() < 0.7))

    def frame(self):
        return transform(self.frame_t, self.frame_r, self.frame_s)

    def hull_xml(self) -> str:
        hx, hy, hz = self.vol_half
        if self.shape == "box":
            pts = [(-hx, -hy, -hz), (hx, -hy, -hz), (hx, hy, -hz), (-hx, hy, -hz),
                   (-hx, -hy, hz), (hx, -hy, hz), (hx, hy, hz), (-hx, hy, hz)]
            idx = "0 3 2 1 -1 4 5 6 7 -1 0 1 5 4 -1 2 3 7 6 -1 0 4 7 3 -1 1 2 6 5"
        else:
            pts = [(hx, 0, 0), (-hx, 0, 0), (0, hy, 0), (0, -hy, 0), (0, 0, hz), (0, 0, -hz)]
            idx = "0 2 4 -1 2 1 4 -1 1 3 4 -1 3 0 4 -1 2 0 5 -1 1 2 5 -1 3 1 5 -1 0 3 5"
        return (f'<IndexedFaceSet containerField="pickingGeometry" coordIndex="{idx}">'
                f'<Coordinate point="{encode("MFVec3f", pts)}"/></IndexedFaceSet>')

    def xml(self, name: str) -> str:
        t1 = (f'<Transform DEF="{name}_T1" translation="{encode("SFVec3f", self.pos[0])}">'
              f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.target_half[0]))}"/>'
              f'</Shape></Transform>')
        pg = (f'<PickableGroup DEF="{name}_PG" pickable="{encode("SFBool", self.pg_pickable)}" '
              f'objectType=\'{encode("MFString", self.pg_obj)}\'>'
              f'<Transform DEF="{name}_T2" translation="{encode("SFVec3f", self.pos[1])}">'
              f'<Shape><Box size="{encode("SFVec3f", tuple(2 * h for h in self.target_half[1]))}"/>'
              f'</Shape></Transform></PickableGroup>')
        uses = (f'<Transform USE="{name}_T1" containerField="pickTarget"/> '
                f'<PickableGroup USE="{name}_PG" containerField="pickTarget"/>')
        frame = transform_attrs(self.frame_t, self.frame_r, self.frame_s)
        return (f'<Group DEF="{name}">{t1}{pg}<Transform {frame}>'
                f'<VolumePickSensor DEF="{name}_S" enabled="{encode("SFBool", self.enabled)}" '
                f'intersectionType="GEOMETRY" matchCriterion="{self.criterion}" '
                f'objectType=\'{encode("MFString", self.sensor_obj)}\'>'
                f'{self.hull_xml()}{uses}</VolumePickSensor></Transform></Group>')

    def planes(self):
        hx, hy, hz = self.vol_half
        if self.shape == "box":
            return [((1, 0, 0), hx), ((-1, 0, 0), hx), ((0, 1, 0), hy),
                    ((0, -1, 0), hy), ((0, 0, 1), hz), ((0, 0, -1), hz)]
        out = []
        for sx in (-1.0, 1.0):
            for sy in (-1.0, 1.0):
                for sz in (-1.0, 1.0):
                    n = xm.normalize((sx / hx, sy / hy, sz / hz))
                    d = n[0] * sx * hx
                    out.append((n, d))
        return out

    def hits(self, pos, pg_pickable):
        to_local = invert(self.frame())
        planes = self.planes()
        checks = []
        if match_object_type(self.sensor_obj, ("ALL",), self.criterion):
            checks.append((pos[0], self.target_half[0]))
        if pg_pickable and match_object_type(self.sensor_obj, self.pg_obj, self.criterion):
            checks.append((pos[1], self.target_half[1]))
        any_hit = False
        for c_world, half in checks:
            hx, hy, hz = half
            verts = [
                point(to_local, (c_world[0] + sx * hx, c_world[1] + sy * hy, c_world[2] + sz * hz))
                for sx in (-1.0, 1.0) for sy in (-1.0, 1.0) for sz in (-1.0, 1.0)
            ]
            # Check each vertex against all hull planes.
            verts_ambiguous = False
            box_hit = False
            for v in verts:
                dists = [xm.dot(n, v) - d for n, d in planes]
                if all(dist < -MARGIN for dist in dists):
                    box_hit = True
                    break
                if all(dist <= MARGIN for dist in dists):
                    verts_ambiguous = True
            if box_hit:
                any_hit = True
                continue
            if verts_ambiguous:
                return None
            # All 8 vertices are strictly outside; ensure AABB separation so no edge pokes through.
            separated = any(
                max(v[i] for v in verts) < -self.vol_half[i] - MARGIN
                or min(v[i] for v in verts) > self.vol_half[i] + MARGIN
                for i in range(3)
            )
            if not separated:
                return None
        return any_hit

    @staticmethod
    def apply(s, pos, enabled, pg_pickable):
        if s is None:
            return pos, enabled, pg_pickable
        if s.field == "S.set_enabled":
            return pos, bool(s.value), pg_pickable
        if s.field == "PG.set_pickable":
            return pos, enabled, bool(s.value)
        pos = list(pos)
        pos[int(s.field[1]) - 1] = s.value
        return pos, enabled, pg_pickable

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        pos, enabled, pg_pick = list(self.pos), self.enabled, self.pg_pickable
        by_tick = {s.tick: s for s in sends}
        p.initial["S.isActive"] = (exact(False), "active")
        active = False
        unknown = False
        for k in range(self.clock.ticks):
            if not enabled:
                if unknown or active:
                    p.emit(k, "S.isActive", exact(False), "disabled", MAY if unknown else "must")
                active = False
                unknown = False
                pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
                continue
            found = self.hits(pos, pg_pick)
            if found is None:
                unknown = True
                p.emit(k, "S.isActive", ANY, "undecided", OPEN)
                pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
                continue
            if unknown or found != active:
                if not unknown:
                    p.note("next-frame")
                p.note("volume")
                if not pg_pick:
                    p.note("pickable-group")
                if self.sensor_obj != ("ALL",) or self.pg_obj != ("ALL",):
                    p.note("object-type")
                p.emit(k, "S.isActive", exact(found), "active", MAY if unknown else "must")
            active = found
            unknown = False
            pos, enabled, pg_pick = self.apply(by_tick.get(k), pos, enabled, pg_pick)
        return p


MODELS = [LinePickSensor, PointPickSensor, PrimitivePickSensor, VolumePickSensor]

"""Picking (ISO/IEC 19775-1 clause 38), read from the clause.

LinePickSensor with intersectionType GEOMETRY, a one-segment IndexedLineSet
in a moved, turned and uniformly scaled Transform, and three Box
targets in Transforms of their own. Picking is set up in one frame and
reported at the start of the next (38.2.2); every face crossing is a picked
point, with the face's outward normal, in the sensor's coordinate system
(38.2.3); sort order follows the segment from its first vertex (38.4.1).

Not modelled: a segment that starts or ends inside a box or within 0.1% of a
face, a hit within 0.1% of a box edge, a segment parallel to a face it
touches (coplanar cases are in the scene suite); pickedGeometry (an MFNode)
and pickedTextureCoordinate; sortOrder ANY; intersectionType BOUNDS;
objectType, matchCriterion and enabled; other picking geometry and sensors.
"""

from __future__ import annotations

import itertools
import random

from . import x3dmath as xm
from .framework import ANY, MAY, OPEN, Model, Prediction, Rule, Send, encode, exact, one_of
from .pointing import compose, direction, invert, point, transform, transform_attrs

MARGIN = 1e-3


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
    outputs = {"S.isActive": "SFBool", "S.pickedPoint": "MFVec3f", "S.pickedNormal": "MFVec3f"}
    covers = ("S.pickingGeometry", "S.pickTarget", "S.sortOrder", "S.intersectionType",
              "S.isActive", "S.pickedPoint", "S.pickedNormal")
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
        """Per picked box, its crossings [(t, local point, local normal)], nearest
        box first; None when undecided."""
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
                            xm.normalize(direction(to_local, tuple(n)))))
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
        last = ((), ())    # the last result sent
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
            result = (pts, nrm)
            if self.sort == "ALL" and len(found) > 1:
                perms = list(itertools.permutations(found))
                want_p = one_of(*[[c[1] for box in perm for c in box] for perm in perms], atol=2e-4)
                want_n = one_of(*[[c[2] for box in perm for c in box] for perm in perms], atol=2e-4)
            else:
                want_p, want_n = exact(list(pts), atol=2e-4), exact(list(nrm), atol=2e-4)
            unordered = self.sort == "ALL"
            for field, want, values, before, rule in (
                    ("S.pickedPoint", want_p, pts, last[0], "point"),
                    ("S.pickedNormal", want_n, nrm, last[1], "normal")):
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


MODELS = [LinePickSensor]

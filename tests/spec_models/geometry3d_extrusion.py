"""Extrusion meshes (ISO/IEC 19775-1 §13.3.5), read from the clause.

Open, closed and concave crossSections in both directions; straight, bent,
closed and doubled spines; one, per-point or surplus scale and orientation
values; caps, ccw, convex and creaseAngle (§11.2.3).
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from ._geometry3d_detail import _clusters_mean, _cross, polygon_concave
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
    newell_normal,
)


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


MODELS = [Extrusion]

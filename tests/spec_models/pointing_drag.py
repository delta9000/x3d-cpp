"""Drag sensors (ISO/IEC 19775-1 §20.2.2, §20.4.1 to §20.4.3), read from the clause.

PlaneSensor, CylinderSensor and SphereSensor in the TouchSensor scenes: a
sensor beside a Box in nested Transforms, with an unsensed Box that can block
the bearing.
"""

from __future__ import annotations

import math

from . import x3dmath as xm
from ._pointing_detail import (
    PointingModel,
    attr,
    direction,
    draw_origin,
    draw_rotation,
    f32v,
    invert,
    mat_inv,
    mat_vec,
    point,
)
from .framework import (
    ANY,
    MAY,
    NEVER,
    OPEN,
    Rule,
    Send,
    exact,
    one_of,
)

DRAG_TOL = 2e-4


def axis_frame(rotation):
    """The map from the local sensor coordinate system (20.4.2: the local
    system with axisRotation applied) to the sensor node's own, and back.

    A drag works in the local sensor coordinate system; its outputs and offset
    are in the sensor's own (rule axis-frame): a vector s there is A s here.
    """
    a = xm.rotation_matrix(rotation)
    return a, mat_inv(a)


class DragModel(PointingModel):
    """What the three drag sensors share (20.2.2): activation records the
    press, each movement of an active sensor sends trackPoint_changed and the
    value, and a release with autoOffset TRUE stores the last value in offset.

    Offsets are tracked as candidates, one per reading of a release after no
    movement, so a stored value is predicted only as one of the values the
    readings allow.
    """

    drag = True
    value_field = ""
    value_type = ""
    hover_outputs = ()

    DRAG = {
        "over": Rule(
            "20.3.2", "isOver of a drag sensor follows the bearing as the TouchSensor clause "
            "defines it: sent when a movement brings the bearing onto or off the geometry.",
            "reading"),
        "auto-offset": Rule(
            "20.2.2", "On release with autoOffset TRUE, offset takes the last value sent during "
            "the drag and offset_changed is sent."),
        "no-auto-offset": Rule(
            "20.2.2", "With autoOffset FALSE the sensor never sets offset."),
        "disable-active": Rule(
            "20.4.2", "set_enabled FALSE to an active drag sensor deactivates it: isActive FALSE."),
        "unmoved-release": Rule(
            "20.2.2", "A release after no movement leaves offset as it was or sets it to the "
            "value a movement back to the press point would send.", "reading"),
        "press-output": Rule(
            "20.2.2", "Whether trackPoint_changed and the value are sent at the press is not "
            "stated; the clause speaks of each subsequent movement.", "open"),
        "off-geometry": Rule(
            "20.2.2", "A bearing that leaves the virtual geometry while dragging may be "
            "interpreted in a variety of ways.", "open"),
        "disable-offset": Rule(
            "20.2.2", "Whether deactivation by set_enabled FALSE applies autoOffset is not "
            "stated.", "open"),
        "offset-unknown": Rule(
            "20.2.2", "Values that depend on an offset the clause left undetermined are not "
            "compared until set_offset gives one.", "open"),
    }

    def start_state(self) -> dict:
        return {"offsets": [self.offset],
                "autoOffset": self.auto_offset, "last": None, "drag": None}

    def node_outputs(self) -> list[str]:
        return ["trackPoint_changed", self.value_field, "offset"]

    def lose_track(self, st):
        st["offsets"], st["last"] = None, None

    def script_sensor(self, rng, k, state):
        if state["held"] or rng.random() > 0.08:
            return
        if rng.random() < 0.6:
            self.sends.append(Send(k, "set_offset", self.offset_type, self.draw_offset(rng)))
        else:
            self.sends.append(Send(k, "set_autoOffset", "SFBool", rng.random() < 0.6))

    def on_send(self, p, k, st, s):
        if s.field == "set_offset":
            st["offsets"] = [s.value]
            p.emit(k, "offset", exact(s.value, tol=DRAG_TOL), "store")
            p.store(k, "offset", exact(s.value, tol=DRAG_TOL), "store")
            return True
        if s.field == "set_autoOffset":
            st["autoOffset"] = s.value
            p.store(k, "autoOffset", exact(s.value), "store")
            return True
        return False

    def on_press(self, p, k, st, hit):
        st["drag"] = self.begin(point(self.geometry_to_sensor, hit.local), st["ray"])
        st["last"] = None
        for name in ("trackPoint_changed", self.value_field):
            p.emit(k, name, ANY, "press-output", OPEN)

    def on_move(self, p, k, st, ray, hit):
        if not st["active"]:
            return
        why = st["drag"].get("open") or ("off-geometry" if ray is None else None)
        track = None if why else self.track(st["drag"], ray)
        if not isinstance(track, dict):
            for name in ("trackPoint_changed", self.value_field):
                p.emit(k, name, ANY, why or track or "off-geometry", OPEN)
            st["last"] = "unknown"
            return
        notes = self.frame_notes(track)
        for rule in notes:
            p.note(rule)
        p.emit(k, "trackPoint_changed", exact(track["point"], tol=DRAG_TOL), track["rule"])
        if st["offsets"] is None:
            p.emit(k, self.value_field, ANY, "offset-unknown", OPEN)
            st["last"] = "unknown"
            return
        values = [self.value(st["drag"], track, off) for off in st["offsets"]]
        for rule in notes:
            p.note(rule)
        p.emit(k, self.value_field, self.want_value(values), track["value_rule"])
        st["last"] = values

    def on_release(self, p, k, st, deactivated_by):
        last = st["last"]
        st["last"] = None
        if not st["autoOffset"]:
            p.emit(k, "offset", ANY, "no-auto-offset", NEVER)
            return
        if last == "unknown" or st["offsets"] is None:
            p.emit(k, "offset", ANY, "offset-unknown", OPEN)
            st["offsets"] = None
            return
        if last is None and st["drag"].get("open"):
            p.emit(k, "offset", ANY, "offset-unknown", OPEN)
            st["offsets"] = None
            return
        if last is None:
            candidates = list(st["offsets"])
            for off in st["offsets"]:
                candidates.append(self.value(st["drag"], None, off))
            st["offsets"] = self.dedupe(candidates)
            if st["offsets"] is None:
                p.emit(k, "offset", ANY, "offset-unknown", OPEN)
                return
            for rule in self.offset_notes(st["offsets"]):
                p.note(rule)
            p.emit(k, "offset", self.want_offset(st["offsets"]), "unmoved-release", MAY)
            p.store(k, "offset", self.want_offset(st["offsets"]), "unmoved-release")
            return
        st["offsets"] = self.dedupe(last)
        for rule in self.offset_notes(last):
            p.note(rule)
        p.emit(k, "offset", self.want_offset(last), "auto-offset")
        p.store(k, "offset", self.want_offset(last), "auto-offset")

    def disable_active(self, p, k, st):
        p.emit(k, "isActive", exact(False), "disable-active")
        p.emit(k, "isOver", ANY, "disable-over", MAY)
        p.emit(k, "offset", ANY, "disable-offset", OPEN)
        st["active"] = False
        st["offsets"] = None
        st["last"] = None

    def dedupe(self, candidates):
        out = []
        for v in candidates:
            if not any(self.same_offset(v, v2) for v2 in out):
                out.append(v)
        return out if len(out) <= 6 else None

    def frame_notes(self, track) -> tuple[str, ...]:
        """Readings a movement's trackPoint and value also rest on."""
        return ()

    def offset_notes(self, values) -> tuple[str, ...]:
        """Readings a stored offset also rests on."""
        return ()

    # A subclass supplies: offset_type, draw_offset, begin, track, value,
    # want_value, want_offset, same_offset.


class PlaneSensor(DragModel):
    node = "PlaneSensor"
    value_field = "translation_changed"
    offset_type = "SFVec3f"
    outputs = {"isOver": "SFBool", "isActive": "SFBool", "trackPoint_changed": "SFVec3f",
               "translation_changed": "SFVec3f", "offset": "SFVec3f"}
    stored = {"enabled": "SFBool", "offset": "SFVec3f", "autoOffset": "SFBool"}
    covers = ("enabled", "autoOffset", "axisRotation", "minPosition", "maxPosition", "offset",
              "isOver", "isActive", "trackPoint_changed", "translation_changed")
    rules = {
        **PointingModel.COMMON,
        **DragModel.DRAG,
        "track": Rule(
            "20.4.2", "Each movement while active sends trackPoint_changed: the unclamped "
            "intersection of the bearing with the tracking plane, the plane parallel to the local "
            "sensor Z=0 plane through the press point."),
        "translation": Rule(
            "20.4.2", "Each movement while active sends translation_changed: the translation in "
            "the tracking plane from the press point to the new intersection, plus offset, each "
            "component clamped to [minPosition, maxPosition] unless min > max, and fixed at min "
            "when min = max."),
        "axis-frame": Rule(
            "20.4.2", "With a non-zero axisRotation, trackPoint_changed, translation_changed and "
            "offset are in the sensor node's own coordinate system: the tracking plane and the "
            "clamp work in the local sensor coordinate system, and the results are turned back "
            "by axisRotation (CS-AXIS-FRAME).", "reading"),
    }

    def configure_sensor(self, rng):
        self.axis = draw_rotation(rng, 0.65)
        self.frame = axis_frame(self.axis)
        self.auto_offset = rng.random() < 0.7
        self.offset = (0.0, 0.0, 0.0) if rng.random() < 0.6 else self.draw_offset(rng)
        lo, hi = [0.0, 0.0], [-1.0, -1.0]
        if rng.random() < 0.5:
            for c in range(2):
                kind = rng.choice(["free", "range", "range", "line"])
                if kind == "range":
                    lo[c], hi[c] = xm.f32(rng.uniform(-2, 0)), xm.f32(rng.uniform(0, 2))
                elif kind == "line":
                    lo[c] = hi[c] = xm.f32(rng.uniform(-1, 1))
                else:
                    lo[c], hi[c] = xm.f32(rng.uniform(0, 1)), xm.f32(rng.uniform(-1, 0))
        self.min_pos, self.max_pos = tuple(lo), tuple(hi)
        self.explicit_auto = rng.random() < 0.3

    def draw_offset(self, rng):
        return f32v([rng.uniform(-1, 1) for _ in range(3)])

    def sensor_xml(self, name):
        attrs = [f'DEF="{name}"' + self.enabled_attr()]
        if self.axis[3] != 0.0:
            attrs.append(attr("axisRotation", "SFRotation", self.axis))
        if not self.auto_offset or self.explicit_auto:
            attrs.append(attr("autoOffset", "SFBool", self.auto_offset))
        if any(self.offset):
            attrs.append(attr("offset", "SFVec3f", self.offset))
        if self.min_pos != (0.0, 0.0):
            attrs.append(attr("minPosition", "SFVec2f", self.min_pos))
        if self.max_pos != (-1.0, -1.0):
            attrs.append(attr("maxPosition", "SFVec2f", self.max_pos))
        return f"<PlaneSensor {' '.join(attrs)}/>"

    # ---- the tracking plane

    def begin(self, press, ray):
        return {"press": press}

    def to_sensor(self, ray):
        origin, dirn = ray
        o = point(invert(self.sensor_to_world), origin)
        d = direction(invert(self.sensor_to_world), dirn)
        return o, d

    def track(self, drag, ray):
        o, d = self.to_sensor(ray)
        to_axis = self.frame[1]
        os_, ds = mat_vec(to_axis, o), mat_vec(to_axis, d)
        s0 = mat_vec(to_axis, drag["press"])
        if abs(ds[2]) < 0.2 * xm.norm(ds):
            return None
        t = (s0[2] - os_[2]) / ds[2]
        if t <= 0:
            return None
        st = xm.add(os_, xm.scale(ds, t))
        return {"rule": "track", "value_rule": "translation", "at": (st, s0),
                "point": mat_vec(self.frame[0], st)}

    def clamp(self, u):
        out = list(u)
        for c in range(2):
            lo, hi = self.min_pos[c], self.max_pos[c]
            if lo > hi:
                continue
            out[c] = lo if lo == hi else min(max(out[c], lo), hi)
        return tuple(out)

    def value(self, drag, track, off):
        fwd, inv = self.frame
        if track is None:
            delta = (0.0, 0.0, 0.0)
        else:
            st, s0 = track["at"]
            delta = xm.sub(st, s0)
        u = self.clamp(xm.add(delta, mat_vec(inv, off)))
        return mat_vec(fwd, u)

    def want_value(self, values):
        return one_of(*values, tol=DRAG_TOL)

    def want_offset(self, values):
        return one_of(*values, tol=DRAG_TOL)

    def same_offset(self, a, b):
        return all(abs(x - y) <= 1e-9 for x, y in zip(a, b))

    def frame_notes(self, track):
        return ("axis-frame",) if self.axis[3] != 0.0 else ()

    def offset_notes(self, values):
        return self.frame_notes(None)

    def drag_ray(self, rng, state):
        """Aim at the tracking plane through the press point, or anywhere."""
        if state.get("press") is None or rng.random() < 0.2:
            return self.wild_ray(rng)
        press = point(self.geometry_to_sensor, state["press"].local)
        a = xm.rotation_matrix(self.axis)
        u, v = rng.uniform(-2, 2), rng.uniform(-2, 2)
        target_local = xm.add(press, mat_vec(a, (u, v, 0.0)))
        target = point(self.sensor_to_world, target_local)
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))


def quat_rotation(q):
    """An SFRotation for a unit quaternion."""
    w, x, y, z = q
    w = max(-1.0, min(1.0, w))
    n = math.sqrt(x * x + y * y + z * z)
    if n < 1e-12:
        return (0.0, 1.0, 0.0, 0.0)
    return (x / n, y / n, z / n, 2 * math.acos(w))


def angle_about_y(a, b) -> float:
    """The right-handed angle about +Y that turns the XZ direction of a to that of b."""
    return math.atan2(a[2] * b[0] - a[0] * b[2], a[0] * b[0] + a[2] * b[2])


def wrap(angle: float) -> float:
    return (angle + math.pi) % (2 * math.pi) - math.pi


def near_root(o, d, radius, dims):
    """The nearest positive distance along o + t d to |p restricted to dims| = radius."""
    a = sum(d[i] * d[i] for i in dims)
    b = 2 * sum(o[i] * d[i] for i in dims)
    c = sum(o[i] * o[i] for i in dims) - radius * radius
    disc = b * b - 4 * a * c
    # disc / 4a = r^2 - h^2 for a line passing h from the axis. Within 5% of
    # the radius the bearing grazes, and rounding moves the intersection far.
    if a < 1e-12 or disc < 0.4 * a * radius * radius:
        return None
    root = math.sqrt(disc)
    for t in sorted(((-b - root) / (2 * a), (-b + root) / (2 * a))):
        if t > 0:
            return t, ((-b - root) / (2 * a)) > 0
    return None


WRAP_MARGIN = 0.3


class CylinderSensor(DragModel):
    node = "CylinderSensor"
    value_field = "rotation_changed"
    offset_type = "SFFloat"
    outputs = {"isOver": "SFBool", "isActive": "SFBool", "trackPoint_changed": "SFVec3f",
               "rotation_changed": "SFRotation", "offset": "SFFloat"}
    stored = {"enabled": "SFBool", "offset": "SFFloat", "autoOffset": "SFBool"}
    covers = ("enabled", "autoOffset", "axisRotation", "diskAngle", "minAngle", "maxAngle",
              "offset", "isOver", "isActive", "trackPoint_changed", "rotation_changed")
    rules = {
        **PointingModel.COMMON,
        **DragModel.DRAG,
        "disk-track": Rule(
            "20.4.1", "When the press bearing is within diskAngle of the sensor Y axis, each "
            "movement sends trackPoint_changed: the intersection with the disk."),
        "disk-rotation": Rule(
            "20.4.1", "In disk mode rotation_changed is the rotation about +Y from the press "
            "point's direction to the new intersection's, plus offset, clamped to [minAngle, "
            "maxAngle] unless min > max."),
        "cylinder-track": Rule(
            "20.4.1", "Otherwise each movement sends trackPoint_changed: the intersection with "
            "the cylinder about the sensor Y axis through the press point."),
        "cylinder-rotation": Rule(
            "20.4.1", "In cylinder mode rotation_changed is the right-handed rotation about +Y "
            "from the press point to the new intersection, plus offset, clamped as in disk mode."),
        "disk-plane": Rule(
            "20.4.1", "The disk lies in the plane parallel to the local sensor Y=0 plane through "
            "the press point: the clause places it in the Y=0 plane and coincident with the "
            "initial intersection, which agree only for a press at Y=0 (CS-DISK-PLANE).",
            "reading"),
        "axis-frame": Rule(
            "20.4.1", "With a non-zero axisRotation, trackPoint_changed is in the sensor node's "
            "own coordinate system and rotation_changed turns about the sensor Y axis as "
            "expressed there (CS-AXIS-FRAME).", "reading"),
        "cylinder-axis": Rule(
            "20.4.1", "The cylinder's axis is the Y axis of the local sensor coordinate system "
            "(the clause's 'parent group's local coordinate system' predates axisRotation).",
            "reading"),
        "offset-angle": Rule(
            "20.2.2", "offset holds the last rotation angle, or the same angle a full turn "
            "away when it is more than a half turn.", "reading"),
        "mode-edge": Rule(
            "20.4.1", "A press bearing within 0.02 rad of diskAngle, a press point or "
            "intersection near the axis, or a press on the far side of its own cylinder is not "
            "compared.", "open"),
        "wrap": Rule(
            "20.4.1", "Whether a drag carried past a half turn keeps accumulating or wraps "
            "is not stated.", "open"),
    }

    def configure_sensor(self, rng):
        self.axis = draw_rotation(rng, 0.65)
        if self.axis[3] == 0.0:
            self.axis = (0.0, 1.0, 0.0, 0.0)
        self.frame = axis_frame(self.axis)
        self.auto_offset = rng.random() < 0.7
        self.offset = 0.0 if rng.random() < 0.6 else self.draw_offset(rng)
        self.disk_angle = (math.pi / 12 if rng.random() < 0.5
                           else xm.f32(rng.uniform(0.0, math.pi / 2)))
        self.min_angle, self.max_angle = 0.0, -1.0
        kind = rng.random()
        if kind < 0.3:
            self.min_angle, self.max_angle = (xm.f32(rng.uniform(-2.5, 0)),
                                              xm.f32(rng.uniform(0, 2.5)))
        elif kind < 0.4:
            self.min_angle = self.max_angle = xm.f32(rng.uniform(-1, 1))
        self.explicit_auto = rng.random() < 0.3

    def draw_offset(self, rng):
        if rng.random() < 0.3:      # near a half turn, where offset-angle applies
            return xm.f32(math.copysign(rng.uniform(2.5, 3.5), rng.random() - 0.5))
        return xm.f32(rng.uniform(-1.5, 1.5))

    def sensor_xml(self, name):
        attrs = [f'DEF="{name}"' + self.enabled_attr()]
        if self.axis[3] != 0.0:
            attrs.append(attr("axisRotation", "SFRotation", self.axis))
        if not self.auto_offset or self.explicit_auto:
            attrs.append(attr("autoOffset", "SFBool", self.auto_offset))
        if self.offset:
            attrs.append(attr("offset", "SFFloat", self.offset))
        if self.disk_angle != math.pi / 12:
            attrs.append(attr("diskAngle", "SFFloat", self.disk_angle))
        if (self.min_angle, self.max_angle) != (0.0, -1.0):
            attrs.append(attr("minAngle", "SFFloat", self.min_angle))
            attrs.append(attr("maxAngle", "SFFloat", self.max_angle))
        return f"<CylinderSensor {' '.join(attrs)}/>"

    def to_axis(self):
        return self.frame[1]

    def to_sensor_ray(self, ray):
        inv = invert(self.sensor_to_world)
        to_axis = self.to_axis()
        return (mat_vec(to_axis, point(inv, ray[0])),
                mat_vec(to_axis, direction(inv, ray[1])))

    def begin(self, press, ray):
        p0 = mat_vec(self.to_axis(), press)
        o, d = self.to_sensor_ray(ray)
        bearing = math.acos(min(1.0, abs(d[1]) / xm.norm(d)))
        radius = math.hypot(p0[0], p0[2])
        if abs(bearing - self.disk_angle) < 0.02 or radius < 0.05:
            return {"open": "mode-edge"}
        drag = {"p0": p0, "disk": bearing < self.disk_angle, "radius": radius, "prev": 0.0}
        if not drag["disk"]:
            hit = near_root(o, d, radius, (0, 2))
            if hit is None:
                return {"open": "mode-edge"}
            t, _ = hit
            front = xm.add(o, xm.scale(d, t))
            if xm.norm(xm.sub(front, p0)) > 1e-3 * (1 + radius):
                return {"open": "mode-edge"}      # the press is on the far side
        return drag

    def track(self, drag, ray):
        o, d = self.to_sensor_ray(ray)
        p0 = drag["p0"]
        if drag["disk"]:
            if abs(d[1]) < 0.2 * xm.norm(d):
                return None
            t = (p0[1] - o[1]) / d[1]
            if t <= 0:
                return None
            at = xm.add(o, xm.scale(d, t))
            if math.hypot(at[0], at[2]) < 0.05:
                return "mode-edge"
            rules = ("disk-track", "disk-rotation")
        else:
            hit = near_root(o, d, drag["radius"], (0, 2))
            if hit is None:
                return None
            at = xm.add(o, xm.scale(d, hit[0]))
            rules = ("cylinder-track", "cylinder-rotation")
        step = wrap(angle_about_y(p0, at) - drag["prev"])
        angle = drag["prev"] + step
        if abs(step) > math.pi - 2 * WRAP_MARGIN or abs(angle) > math.pi - WRAP_MARGIN:
            return "wrap"
        drag["prev"] = angle
        return {"rule": rules[0], "value_rule": rules[1], "angle": angle,
                "disk": drag["disk"], "point": mat_vec(self.frame[0], at)}

    def clamp(self, angle):
        if self.min_angle > self.max_angle:
            return angle
        return min(max(angle, self.min_angle), self.max_angle)

    def value(self, drag, track, off):
        return self.clamp((track["angle"] if track else 0.0) + off)

    def rotation(self, angle):
        return (*mat_vec(self.frame[0], (0.0, 1.0, 0.0)), angle)

    def frame_notes(self, track):
        notes = []
        if self.axis[3] != 0.0:
            notes.append("axis-frame")
        if track["disk"]:
            notes.append("disk-plane")
        elif self.axis[3] != 0.0:
            notes.append("cylinder-axis")
        return tuple(notes)

    def offset_notes(self, values):
        return ("offset-angle",) if any(abs(a) > math.pi - 0.2 for a in values) else ()

    def want_value(self, values):
        return one_of(*[self.rotation(a) for a in values], tol=DRAG_TOL)

    def want_offset(self, values):
        out = []
        for a in values:
            out.append(a)
            if abs(a) > math.pi - 0.2:
                out.append(a - math.copysign(2 * math.pi, a))
        return one_of(*out, tol=DRAG_TOL)

    def same_offset(self, a, b):
        return abs(a - b) <= 1e-9

    def dedupe(self, candidates):
        grown = []
        for a in candidates:
            grown.append(a)
            if abs(a) > math.pi - 0.2:
                grown.append(a - math.copysign(2 * math.pi, a))
        return super().dedupe(grown)

    def drag_ray(self, rng, state):
        """Aim at the press point turned about the sensor Y axis, on or off its cylinder."""
        if state.get("press") is None or rng.random() < 0.2:
            return self.wild_ray(rng)
        a, to_axis = self.frame
        p0 = mat_vec(to_axis, point(self.geometry_to_sensor, state["press"].local))
        phi = rng.uniform(-1.5, 1.5)
        grow = 1.0 if rng.random() < 0.6 else rng.uniform(0.5, 1.5)
        c, sn = math.cos(phi), math.sin(phi)
        x, z = p0[0] * grow, p0[2] * grow
        target_s = (x * c + z * sn, p0[1] + rng.uniform(-0.5, 0.5) * (rng.random() < 0.5),
                    -x * sn + z * c)
        target = point(self.sensor_to_world, mat_vec(a, target_s))
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))


class SphereSensor(DragModel):
    node = "SphereSensor"
    value_field = "rotation_changed"
    offset_type = "SFRotation"
    outputs = {"isOver": "SFBool", "isActive": "SFBool", "trackPoint_changed": "SFVec3f",
               "rotation_changed": "SFRotation", "offset": "SFRotation"}
    stored = {"enabled": "SFBool", "offset": "SFRotation", "autoOffset": "SFBool"}
    covers = ("enabled", "autoOffset", "offset", "isOver", "isActive", "trackPoint_changed",
              "rotation_changed")
    rules = {
        **PointingModel.COMMON,
        **DragModel.DRAG,
        "sphere-track": Rule(
            "20.4.3", "Each movement while active sends trackPoint_changed: the intersection of "
            "the bearing with the sphere about the local origin through the press point."),
        "sphere-rotation": Rule(
            "20.4.3", "rotation_changed is the rotation that turns the press point's direction "
            "onto the new intersection's, composed after offset."),
        "far-side": Rule(
            "20.4.3", "A press point on the far side of its own sphere, or near the origin, is "
            "not compared.", "open"),
    }

    def configure_sensor(self, rng):
        self.auto_offset = rng.random() < 0.7
        self.offset = (0.0, 1.0, 0.0, 0.0) if rng.random() < 0.6 else self.draw_offset(rng)
        self.explicit_auto = rng.random() < 0.3

    def draw_offset(self, rng):
        return draw_rotation(rng, 0.0)

    def sensor_xml(self, name):
        attrs = [f'DEF="{name}"' + self.enabled_attr()]
        if not self.auto_offset or self.explicit_auto:
            attrs.append(attr("autoOffset", "SFBool", self.auto_offset))
        if self.offset[3] != 0.0:
            attrs.append(attr("offset", "SFRotation", self.offset))
        return f"<SphereSensor {' '.join(attrs)}/>"

    def to_sensor_ray(self, ray):
        inv = invert(self.sensor_to_world)
        return point(inv, ray[0]), direction(inv, ray[1])

    def begin(self, press, ray):
        radius = xm.norm(press)
        if radius < 0.05:
            return {"open": "far-side"}
        o, d = self.to_sensor_ray(ray)
        hit = near_root(o, d, radius, (0, 1, 2))
        if hit is None:
            return {"open": "far-side"}
        front = xm.add(o, xm.scale(d, hit[0]))
        if xm.norm(xm.sub(front, press)) > 1e-3 * (1 + radius):
            return {"open": "far-side"}
        return {"p0": press, "radius": radius}

    def track(self, drag, ray):
        o, d = self.to_sensor_ray(ray)
        hit = near_root(o, d, drag["radius"], (0, 1, 2))
        if hit is None:
            return None
        at = xm.add(o, xm.scale(d, hit[0]))
        a, b = xm.normalize(drag["p0"]), xm.normalize(at)
        axis = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
        c = max(-1.0, min(1.0, xm.dot(a, b)))
        if c < -0.95:
            return "off-geometry"
        rel = (0.0, 1.0, 0.0, 0.0) if xm.norm(axis) < 1e-9 else (*axis, math.acos(c))
        return {"rule": "sphere-track", "value_rule": "sphere-rotation", "rel": rel,
                "point": at}

    def value(self, drag, track, off):
        if track is None:
            return off
        return quat_rotation(xm.quat_mul(xm.quat(track["rel"]), xm.quat(off)))

    def want_value(self, values):
        return one_of(*values, tol=DRAG_TOL)

    def want_offset(self, values):
        return one_of(*values, tol=DRAG_TOL)

    def same_offset(self, a, b):
        ma, mb = xm.rotation_matrix(a), xm.rotation_matrix(b)
        return all(abs(x - y) <= 1e-9 for x, y in zip(ma, mb))

    def drag_ray(self, rng, state):
        """Aim at the press point turned about a random axis through the origin."""
        if state.get("press") is None or rng.random() < 0.2:
            return self.wild_ray(rng)
        p0 = point(self.geometry_to_sensor, state["press"].local)
        turn = draw_rotation(rng, 0.0)
        turn = (*turn[:3], turn[3] * 0.4)
        target = point(self.sensor_to_world, xm.rotate(xm.quat(turn), p0))
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))

MODELS = [PlaneSensor, CylinderSensor, SphereSensor]

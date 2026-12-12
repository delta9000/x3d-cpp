"""Pointing device sensors (ISO/IEC 19775-1 clause 20), read from the clause.

Each case is one sensor in a Transform beside a Box (in a second, nested
Transform when drawn so), and sometimes an unsensed Box that can stand in the
way. The pointer is a world-space ray (x3d_scene_run's "pointer" action); the
model intersects it with the boxes itself, so every hit point, normal and
texture coordinate is computed from the clause and from 13.3.1, not read back.

Inputs per tick: at most one pointer move and one button edge, written in that
order; a set_ event only in a tick with no pointer input, since 4.4.8.3 makes
the order of simultaneous events insignificant. Rays that pass within a small
margin of a box edge, or hit two boxes at nearly the same distance, are drawn
again, so whether a ray hits is never decided by rounding.
"""

from __future__ import annotations

import math
import random

from . import x3dmath as xm
from .framework import (
    ANY,
    MAY,
    MUST,
    NEVER,
    OPEN,
    Model,
    Prediction,
    Rule,
    Send,
    act,
    encode,
    exact,
    one_of,
)

# ------------------------------------------------------------ affine maps
# An affine map is (L, t): a row-major 3x3 linear part and a translation.

IDENTITY = ((1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0), (0.0, 0.0, 0.0))


def mat_mul(a, b):
    return tuple(sum(a[3 * r + i] * b[3 * i + c] for i in range(3))
                 for r in range(3) for c in range(3))


def mat_vec(m, v):
    x, y, z = v
    return (m[0] * x + m[1] * y + m[2] * z,
            m[3] * x + m[4] * y + m[5] * z,
            m[6] * x + m[7] * y + m[8] * z)


def mat_inv(m):
    a, b, c, d, e, f, g, h, i = m
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    return tuple(x / det for x in (
        e * i - f * h, c * h - b * i, b * f - c * e,
        f * g - d * i, a * i - c * g, c * d - a * f,
        d * h - e * g, b * g - a * h, a * e - b * d))


def transform(translation, rotation, scale):
    """10.4.4 Transform with centre and scaleOrientation at their defaults: T x R x S."""
    # Right multiplication by the diagonal scale just scales each column.
    lin = tuple(r * s for r, s in zip(xm.rotation_matrix(rotation), tuple(scale) * 3))
    return (lin, tuple(translation))


def compose(a, b):
    """a after b."""
    return (mat_mul(a[0], b[0]), xm.add(mat_vec(a[0], b[1]), a[1]))


def invert(a):
    inv = mat_inv(a[0])
    return (inv, xm.scale(mat_vec(inv, a[1]), -1.0))


def point(a, p):
    return xm.add(mat_vec(a[0], p), a[1])


def direction(a, d):
    return mat_vec(a[0], d)


# ------------------------------------------------------------------ boxes


def slab(origin, dirn, half, grow=0.0):
    """Entry distance and entry face of a ray into an axis-aligned box, or None.

    The face is (axis, sign). `grow` widens the box by that fraction of each
    half size, to test whether the answer survives rounding.
    """
    lo, hi, face = -math.inf, math.inf, None
    for axis in range(3):
        h = half[axis] * (1.0 + grow)
        o, d = origin[axis], dirn[axis]
        if d == 0.0:
            if abs(o) > h:
                return None
            continue
        t1, t2 = (-h - o) / d, (h - o) / d
        sign = -1 if t1 < t2 else 1
        near, far = min(t1, t2), max(t1, t2)
        if near > lo:
            lo, face = near, (axis, sign)
        hi = min(hi, far)
    if lo > hi or lo <= 0.0 or face is None:
        return None
    return lo, face


def box_texcoord(p, half, face):
    """13.3.1: each face shows the whole texture upright as seen from outside;
    the top face with -Z up, the bottom face with +Z up."""
    axis, sign = face
    u = [(p[i] + half[i]) / (2 * half[i]) for i in range(3)]
    if axis == 2:
        return (u[0], u[1]) if sign > 0 else (1 - u[0], u[1])
    if axis == 0:
        return (1 - u[2], u[1]) if sign > 0 else (u[2], u[1])
    return (u[0], 1 - u[2]) if sign > 0 else (u[0], u[2])


class Box:
    """A Box placed by an affine map from its own coordinates to the world."""

    def __init__(self, size, to_world):
        self.size = size
        self.half = tuple(s / 2 for s in size)
        self.to_world = to_world
        self.from_world = invert(to_world)

    def hit(self, origin, dirn, grow=0.0):
        o = point(self.from_world, origin)
        d = direction(self.from_world, dirn)
        found = slab(o, d, self.half, grow)
        if found is None:
            return None
        t, face = found
        return t, face, xm.add(o, xm.scale(d, t))


MARGIN = 2e-3      # relative: a ray this close to an edge is drawn again


class Pick:
    """What a world ray indicates: the sensed box, nothing, or another box."""

    def __init__(self, over: bool, t=None, face=None, local=None, robust=True):
        self.over, self.t, self.face, self.local, self.robust = over, t, face, local, robust


def pick(sensed: Box, others: list[Box], origin, dirn) -> Pick:
    hits = []
    robust = True
    for box in [sensed, *others]:
        h = box.hit(origin, dirn)
        lo, hi = box.hit(origin, dirn, -MARGIN), box.hit(origin, dirn, MARGIN)
        if (lo is None) != (hi is None) or (h and lo and h[1] != lo[1]):
            robust = False
        hits.append(h)
    near = [(h[0], i) for i, h in enumerate(hits) if h is not None]
    if not near:
        return Pick(False, robust=robust)
    near.sort()
    if len(near) > 1 and near[1][0] - near[0][0] < MARGIN * (1 + near[0][0]):
        robust = False
    t, index = near[0]
    if index != 0:
        return Pick(False, robust=robust)
    _, face, local = hits[0]
    return Pick(True, t, face, local, robust)


# ------------------------------------------------------------------ scene


def f32v(v):
    return tuple(xm.f32(x) for x in v)


def draw_rotation(rng: random.Random, p_identity: float):
    if rng.random() < p_identity:
        return (0.0, 0.0, 1.0, 0.0)
    axis = xm.normalize((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1)))
    return f32v((*axis, rng.uniform(-math.pi, math.pi)))


def attr(name: str, ftype: str, value) -> str:
    return f'{name}="{encode(ftype, value)}"'


def transform_attrs(translation, rotation, scale) -> str:
    parts = []
    if any(translation):
        parts.append(attr("translation", "SFVec3f", translation))
    if rotation[3] != 0.0:
        parts.append(attr("rotation", "SFRotation", rotation))
    if scale != (1.0, 1.0, 1.0):
        parts.append(attr("scale", "SFVec3f", scale))
    return " ".join(parts)


# Pointer origins lie in front of the scene, beyond every box.
def draw_origin(rng: random.Random):
    return f32v((rng.uniform(-2, 2), rng.uniform(-2, 2), rng.uniform(6.5, 12)))


def ray_text(origin, dirn) -> str:
    return "pointer " + " ".join(xm.fmt32(x) for x in (*origin, *dirn))


def parse_ray(text: str):
    nums = [float(x) for x in text.split()[1:]]
    return tuple(nums[:3]), tuple(nums[3:])


class PointingModel(Model):
    """A pointing device sensor beside a Box, driven by a pointer and a button.

    Subclasses add the node's own outputs through the hooks below.
    """

    solo = True
    hover_outputs: tuple[str, ...] = ()   # outputs that follow the pointer while over
    over_kind = "determined"
    drag = False

    COMMON = {
        "over": Rule(
            "20.4.4", "isOver TRUE is sent when a movement brings the bearing onto the sensor's "
            "geometry, and FALSE when a movement takes it off or another geometry obstructs it; "
            "only then."),
        "press": Rule(
            "20.2.3", "Pressing the button while the bearing indicates the sensor's geometry "
            "activates the sensor: isActive TRUE."),
        "release": Rule(
            "20.4.4", "Releasing the button deactivates an active sensor: isActive FALSE."),
        "no-activation": Rule(
            "20.2.1", "A press while the bearing does not indicate the geometry, and its release, "
            "send no isActive event."),
        "disabled": Rule(
            "20.4.4", "A disabled sensor does not track the pointer or send events."),
        "pressed-disabled": Rule(
            "20.2.1", "A sensor not enabled when the button was pressed does not activate before "
            "the button is released, even if enabled meanwhile."),
        "hover-held": Rule(
            "20.2.1", "While the button is held after a press that activated no sensor, an "
            "enabled sensor still tracks the pointer (isOver and hit events); 20.2.1 bars only "
            "its activation.", "reading"),
        "enable-quiet": Rule(
            "20.4.4", "Enabling a sensor sends nothing by itself; isOver changes only when the "
            "pointer moves."),
        "store": Rule(
            "4.4.2.2", "An event sent to an inputOutput field is stored and sent on as its "
            "_changed event."),
        "pointer-first": Rule(
            "20.2.3", "A pointer move and a button change in one tick act in that order: the "
            "press or release happens at the new position.", "reading"),
        "undetermined": Rule(
            "20.2.3", "Outcomes that depend on an over state the clause left undetermined are "
            "not compared until a release and a move settle it.", "open"),
        "disable-over": Rule(
            "20.4.4", "Whether disabling a sensor the pointer is over sends isOver FALSE is not "
            "stated; the over state after re-enabling is not known until a move.", "open"),
        "same-tick": Rule(
            "4.4.8.3", "An event to the sensor in the tick of a pointer change is applied in an "
            "order the standard leaves open.", "open"),
    }

    # ---- configuration

    def configure(self, rng: random.Random) -> None:
        self.outer = (f32v([rng.uniform(-1, 1) for _ in range(3)]) if rng.random() < 0.7
                      else (0.0, 0.0, 0.0),
                      draw_rotation(rng, 0.3),
                      f32v([rng.uniform(0.5, 1.5) for _ in range(3)]) if rng.random() < 0.5
                      else (1.0, 1.0, 1.0))
        self.child = None
        if rng.random() < 0.5:
            s = xm.f32(rng.uniform(0.5, 1.25))
            self.child = (f32v([rng.uniform(-0.5, 0.5) for _ in range(3)]),
                          draw_rotation(rng, 0.3), (s, s, s))
        self.size = f32v([rng.uniform(0.5, 2.0) for _ in range(3)])
        self.blocker = None
        if rng.random() < 0.35:
            self.blocker = (f32v((rng.uniform(-1.5, 1.5), rng.uniform(-1.5, 1.5),
                                  rng.uniform(2.0, 4.0))),
                            f32v([rng.uniform(0.3, 1.5) for _ in range(3)]))
        self.enabled = rng.random() < 0.9
        self.explicit_enabled = rng.random() < 0.3
        self.configure_sensor(rng)
        self.build()
        self.script(rng)

    def configure_sensor(self, rng: random.Random) -> None:
        """Draw the sensor's own fields."""

    def build(self) -> None:
        """The boxes in world space, and the map from sensor to world coordinates."""
        self.sensor_to_world = transform(*self.outer)
        geometry = self.sensor_to_world
        if self.child:
            geometry = compose(geometry, transform(*self.child))
        self.geometry_to_sensor = transform(*self.child) if self.child else IDENTITY
        self.sensed = Box(self.size, geometry)
        self.others = []
        if self.blocker:
            self.others.append(Box(self.blocker[1], transform(self.blocker[0],
                                                              (0, 0, 1, 0), (1, 1, 1))))

    def pick(self, ray) -> Pick:
        if ray is None:
            return Pick(False)
        return pick(self.sensed, self.others, *ray)

    def surface_ray(self, rng: random.Random):
        """A ray from in front of the scene to a point on the sensed box."""
        axis = rng.randrange(3)
        sign = rng.choice((-1, 1))
        p = [rng.uniform(-0.9, 0.9) * h for h in self.sensed.half]
        p[axis] = sign * self.sensed.half[axis]
        target = point(self.sensed.to_world, p)
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))

    def wild_ray(self, rng: random.Random):
        target = (rng.uniform(-3, 3), rng.uniform(-3, 3), rng.uniform(-3, 3))
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))

    def drag_ray(self, rng: random.Random, state: dict):
        """A ray for a move during a drag; drag sensors aim at their virtual geometry."""
        return self.surface_ray(rng) if rng.random() < 0.6 else self.wild_ray(rng)

    def draw_ray(self, rng: random.Random, state: dict):
        for _ in range(20):
            if state["active"] and self.drag:
                ray = self.drag_ray(rng, state)
            else:
                ray = self.surface_ray(rng) if rng.random() < 0.6 else self.wild_ray(rng)
            if ray is not None and self.pick(ray).robust:
                return ray
        return None

    def script(self, rng: random.Random) -> None:
        """The pointer, button and event script, simulated just far enough to aim drags."""
        state = {"ray": None, "held": False, "active": False, "enabled": self.enabled,
                 "press": None}
        for k in range(self.clock.ticks):
            moved = edge = False
            if rng.random() < 0.45:
                if state["ray"] is not None and rng.random() < 0.1:
                    state["ray"] = None
                    self.sends.append(act(k, "pointer-away"))
                    moved = True
                else:
                    ray = self.draw_ray(rng, state)
                    if ray is not None:
                        state["ray"] = ray
                        self.sends.append(act(k, ray_text(*ray)))
                        moved = True
            if rng.random() < (0.2 if not state["held"] else 0.25):
                if not state["held"] and not self.pick(state["ray"]).over and rng.random() < 0.7 \
                        and not moved:
                    ray = None
                    for _ in range(20):
                        ray = self.surface_ray(rng)
                        if self.pick(ray).robust and self.pick(ray).over:
                            break
                        ray = None
                    if ray is not None:
                        state["ray"] = ray
                        self.sends.append(act(k, ray_text(*ray)))
                        moved = True
                state["held"] = not state["held"]
                self.sends.append(act(k, f"button {1 if state['held'] else 0}"))
                edge = True
                if state["held"] and state["enabled"] and self.pick(state["ray"]).over:
                    state["active"] = True
                    state["press"] = self.pick(state["ray"])
                    state["press_ray"] = state["ray"]
                if not state["held"]:
                    state["active"] = False
            if not moved and not edge:
                if rng.random() < 0.05:
                    value = rng.random() < 0.6
                    state["enabled"] = value
                    if not value:
                        state["active"] = False
                    self.sends.append(Send(k, "set_enabled", "SFBool", value))
                else:
                    self.script_sensor(rng, k, state)

    def script_sensor(self, rng: random.Random, k: int, state: dict) -> None:
        """Events to the sensor's own fields, in a tick with no pointer input."""

    # ---- scene

    def sensor_xml(self, name: str) -> str:
        raise NotImplementedError

    def xml(self, name: str) -> str:
        shape = f'<Shape><Box {attr("size", "SFVec3f", self.size)}/></Shape>'
        if self.child:
            shape = f"<Transform {transform_attrs(*self.child)}>{shape}</Transform>"
        text = (f"<Transform {transform_attrs(*self.outer)}>{self.sensor_xml(name)}"
                f"{shape}</Transform>")
        if self.blocker:
            text += (f'<Transform {attr("translation", "SFVec3f", self.blocker[0])}>'
                     f'<Shape><Box {attr("size", "SFVec3f", self.blocker[1])}/></Shape></Transform>')
        return text

    def enabled_attr(self) -> str:
        if not self.enabled or self.explicit_enabled:
            return " " + attr("enabled", "SFBool", self.enabled)
        return ""

    # ---- prediction hooks

    def node_outputs(self) -> list[str]:
        """Outputs besides isOver and isActive."""
        return [f for f in self.outputs if f not in ("isOver", "isActive")]

    def on_move(self, p: Prediction, k: int, st: dict, ray, hit: Pick) -> None:
        """Outputs of a move of an enabled sensor that tracks the pointer."""

    def on_press(self, p: Prediction, k: int, st: dict, hit: Pick) -> None:
        """Outputs and state at activation; isActive TRUE is already predicted."""

    def on_release(self, p: Prediction, k: int, st: dict, deactivated_by: str) -> None:
        """Outputs at deactivation; isActive FALSE is already predicted."""

    def on_send(self, p: Prediction, k: int, st: dict, s: Send) -> bool:
        """An event to the sensor's own fields; return True when handled."""
        return False

    def start_state(self) -> dict:
        return {}

    def lose_track(self, st: dict) -> None:
        """The sensor may have been activated or deactivated unseen."""

    # ---- 20.2 and the node clause

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        st = {"over": False, "active": False, "enabled": self.enabled, "held": False,
              "mode": "free", "ray": None, **self.start_state()}
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        quiet = self.node_outputs() + ["isOver", "isActive"]

        def all_fields(k, rule, presence):
            for name in quiet:
                p.emit(k, name, ANY, rule, presence)

        for k in range(self.clock.ticks):
            group = by_tick.get(k, [])
            moves = [s for s in group if s.field in ("pointer", "pointer-away")]
            edges = [s for s in group if s.field == "button"]
            events = [s for s in group if s.type != "act"]
            if st["mode"] == "murky":
                if edges and edges[0].value.endswith("0"):
                    st["mode"], st["held"], st["active"], st["over"] = "free", False, False, None
                all_fields(k, "undetermined", OPEN)
                if moves:
                    st["ray"] = None if moves[0].field == "pointer-away" else parse_ray(moves[0].value)
                for s in events:
                    self.track_send(p, k, st, s, quiet=True)
                continue
            if events and (moves or edges):
                all_fields(k, "same-tick", OPEN)
                st["mode"] = "murky"
                self.lose_track(st)
                continue
            together = bool(moves and edges)

            if moves:
                s = moves[0]
                ray = None if s.field == "pointer-away" else parse_ray(s.value)
                st["ray"] = ray
                hit = self.pick(ray)
                if not st["enabled"]:
                    all_fields(k, "disabled", NEVER)
                    st["over"] = None
                elif not hit.robust:
                    all_fields(k, "undetermined", OPEN)
                    st["over"] = None
                else:
                    if together:
                        p.note("pointer-first")
                    if st["mode"] != "free" and not st["active"]:
                        p.emit(k, "isActive", ANY, st["mode"], NEVER)
                        p.note("hover-held")
                    if st["over"] is None:
                        p.emit(k, "isOver", exact(hit.over), "over", MAY)
                    elif hit.over != st["over"]:
                        p.emit(k, "isOver", exact(hit.over), "over")
                    st["over"] = hit.over
                    self.on_move(p, k, st, ray, hit)

            if edges:
                down = edges[0].value.endswith("1")
                if down:
                    st["held"] = True
                    if not st["enabled"]:
                        p.emit(k, "isActive", ANY, "disabled", NEVER)
                        st["mode"] = "pressed-disabled"
                    elif st["over"] is None:
                        all_fields(k, "undetermined", OPEN)
                        st["mode"] = "murky"
                        self.lose_track(st)
                    elif st["over"]:
                        if together:
                            p.note("pointer-first")
                        p.emit(k, "isActive", exact(True), "press")
                        st["active"] = True
                        self.on_press(p, k, st, self.pick(st["ray"]))
                    else:
                        if together:
                            p.note("pointer-first")
                        p.emit(k, "isActive", ANY, "no-activation", NEVER)
                        st["mode"] = "no-activation"
                else:
                    st["held"] = False
                    if st["over"] is None and st["enabled"] and not moves:
                        # The pointer did not move, so 20.4.4 sends no isOver; a
                        # sensor whose over state is not settled may learn it here.
                        for name in ["isOver", *self.hover_outputs]:
                            p.emit(k, name, ANY, "undetermined", OPEN)
                    if st["active"]:
                        if together:
                            p.note("pointer-first")
                        p.emit(k, "isActive", exact(False), "release")
                        st["active"] = False
                        self.on_release(p, k, st, "release")
                    elif st["mode"] != "free":
                        p.emit(k, "isActive", ANY,
                               st["mode"] if st["enabled"] else "disabled", NEVER)
                    st["mode"] = "free"

            for s in events:
                self.track_send(p, k, st, s, quiet=False)
        return p

    def track_send(self, p: Prediction, k: int, st: dict, s: Send, quiet: bool) -> None:
        if s.field == "set_enabled":
            p.store(k, "enabled", exact(s.value), "store") if "enabled" in self.stored else None
            if quiet:
                st["enabled"] = s.value
                return
            if not s.value and st["enabled"]:
                if st["active"]:
                    self.disable_active(p, k, st)
                else:
                    p.emit(k, "isOver", ANY, "disable-over", MAY)
                if st["held"] and st["mode"] != "murky":
                    st["mode"] = "pressed-disabled"
                st["over"] = None
            elif s.value and not st["enabled"]:
                for name in self.node_outputs() + ["isOver", "isActive"]:
                    p.emit(k, name, ANY, "enable-quiet", NEVER)
            st["enabled"] = s.value
        elif not self.on_send(p, k, st, s):
            raise ValueError(f"{self.node}: unexpected send {s.field}")

    def disable_active(self, p: Prediction, k: int, st: dict) -> None:
        """set_enabled FALSE to an active sensor."""
        raise NotImplementedError


# -------------------------------------------------------------- TouchSensor


class TouchSensor(PointingModel):
    node = "TouchSensor"
    outputs = {"isOver": "SFBool", "isActive": "SFBool", "hitPoint_changed": "SFVec3f",
               "hitNormal_changed": "SFVec3f", "hitTexCoord_changed": "SFVec2f",
               "touchTime": "SFTime"}
    stored = {"enabled": "SFBool"}
    hover_outputs = ("hitPoint_changed", "hitNormal_changed", "hitTexCoord_changed")
    covers = ("enabled", "isOver", "isActive", "hitPoint_changed", "hitNormal_changed",
              "hitTexCoord_changed", "touchTime")
    rules = {
        **PointingModel.COMMON,
        "hit-point": Rule(
            "20.4.4", "Each movement while isOver is TRUE sends hitPoint_changed: the point on the "
            "geometry's surface in the sensor's coordinate system."),
        "hit-normal": Rule(
            "20.4.4", "Each movement while isOver is TRUE sends hitNormal_changed: the unit "
            "surface normal at the hit point, in the sensor's coordinate system."),
        "hit-texcoord": Rule(
            "13.3.1", "Each movement while isOver is TRUE sends hitTexCoord_changed: the Box "
            "texture coordinate of the hit point."),
        "touch": Rule(
            "20.4.4", "Releasing an active sensor while isOver is TRUE sends touchTime, the time "
            "of the release."),
        "release-off": Rule(
            "20.4.4", "Releasing an active sensor while the bearing is off its geometry sends no "
            "touchTime."),
        "touch-disable-active": Rule(
            "20.4.4", "Unlike the drag sensors, the TouchSensor clause does not say what "
            "disabling an active sensor sends.", "open"),
    }

    def sensor_xml(self, name: str) -> str:
        return f'<TouchSensor DEF="{name}"{self.enabled_attr()}/>'

    def on_move(self, p, k, st, ray, hit):
        if not hit.over:
            return
        sensor_point = point(self.geometry_to_sensor, hit.local)
        axis, sign = hit.face
        normal = [0.0, 0.0, 0.0]
        normal[axis] = float(sign)
        normal = xm.normalize(direction(self.geometry_to_sensor, normal))
        p.emit(k, "hitPoint_changed", exact(sensor_point, tol=1e-4), "hit-point")
        p.emit(k, "hitNormal_changed", exact(normal, tol=1e-4), "hit-normal")
        p.emit(k, "hitTexCoord_changed",
               exact(box_texcoord(hit.local, self.sensed.half, hit.face), tol=1e-4),
               "hit-texcoord")

    def on_release(self, p, k, st, deactivated_by):
        if st["over"]:
            p.emit(k, "touchTime", exact(self.clock.time(k)), "touch")
        elif st["over"] is False:
            p.emit(k, "touchTime", ANY, "release-off", NEVER)

    def disable_active(self, p, k, st):
        for name in self.node_outputs() + ["isOver", "isActive"]:
            p.emit(k, name, ANY, "touch-disable-active", OPEN)
        st["active"] = False
        st["mode"] = "murky"


# ------------------------------------------------------------ drag sensors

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


MODELS = [TouchSensor, PlaneSensor, CylinderSensor, SphereSensor]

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
    return tuple(m[3 * r] * v[0] + m[3 * r + 1] * v[1] + m[3 * r + 2] * v[2] for r in range(3))


def mat_inv(m):
    a, b, c, d, e, f, g, h, i = m
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    return tuple(x / det for x in (
        e * i - f * h, c * h - b * i, b * f - c * e,
        f * g - d * i, a * i - c * g, c * d - a * f,
        d * h - e * g, b * g - a * h, a * e - b * d))


def transform(translation, rotation, scale):
    """10.4.4 Transform with centre and scaleOrientation at their defaults: T x R x S."""
    lin = mat_mul(xm.rotation_matrix(rotation), (scale[0], 0.0, 0.0, 0.0, scale[1], 0.0,
                                                 0.0, 0.0, scale[2]))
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


MODELS = [TouchSensor]

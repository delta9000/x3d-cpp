"""TouchSensor (ISO/IEC 19775-1 §20.2, §20.4.4), read from the clause.

TouchSensor puts the sensor beside a Box (§13.3.1) in nested Transforms, with an
unsensed Box that can block the bearing. TouchPrimitive puts it beside a Box,
Sphere, Cone or Cylinder whose own Transform also has a centre, a scale that
differs by axis and a scaleOrientation, and authors the geometry in metres or
in units ten thousand times smaller or larger.
"""

from __future__ import annotations

import math

from . import x3dmath as xm
from ._pointing_detail import (
    MARGIN,
    Box,
    Pick,
    PointingModel,
    box_texcoord,
    compose,
    direction,
    draw_origin,
    draw_rotation,
    f32v,
    invert,
    pick,
    point,
    transform,
    transform_attrs,
)
from .framework import (
    ANY,
    NEVER,
    OPEN,
    Rule,
    encode,
    exact,
)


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


# ------------------------------------------------------ the 13.3 primitives

BACK = "back"       # the ray first meets a face from behind, through an open end


class BoxSolid(Box):
    """A Box with the normal and texture coordinate of a hit."""

    def normal(self, p, face):
        out = [0.0, 0.0, 0.0]
        out[face[0]] = float(face[1])
        return tuple(out)

    def texcoord(self, p, face):
        return box_texcoord(p, self.half, face), "box-texcoord"

    def surface_point(self, rng):
        axis = rng.randrange(3)
        p = [rng.uniform(-0.9, 0.9) * h for h in self.half]
        p[axis] = rng.choice((-1, 1)) * self.half[axis]
        return p


class Round:
    """A Sphere, Cone or Cylinder about the Y axis, centred on the origin.

    `parts` names the surfaces present: "side", and "top" or "bottom" for the
    caps. A Sphere is all side.
    """

    def __init__(self, kind, radius, height, parts, to_world):
        self.kind, self.radius, self.height, self.parts = kind, radius, height, parts
        self.to_world, self.from_world = to_world, invert(to_world)

    def side_radius(self, y, height, radius):
        """The side's radius at height y; its slope against y is constant."""
        return radius * (0.5 - y / height) if self.kind == "Cone" else radius

    def quadratic(self, o, d, r, h):
        """a, b, c of a t^2 + 2 b t + c, zero on the side's (infinite) surface."""
        if self.kind == "Sphere":
            return xm.dot(d, d), xm.dot(o, d), xm.dot(o, o) - r * r
        # side_radius as a linear function of t
        at = self.side_radius(o[1], h, r)
        slope = self.side_radius(o[1] + d[1], h, r) - at
        return (d[0] ** 2 + d[2] ** 2 - slope * slope,
                o[0] * d[0] + o[2] * d[2] - at * slope,
                o[0] ** 2 + o[2] ** 2 - at * at)

    def hit(self, origin, dirn, grow=0.0):
        o, d = point(self.from_world, origin), direction(self.from_world, dirn)
        r, h = self.radius * (1 + grow), self.height * (1 + grow)
        found = []
        if "side" in self.parts:
            a, b, c = self.quadratic(o, d, r, h)
            if a != 0.0 and b * b >= a * c:
                root = math.sqrt(b * b - a * c)
                for t in ((-b - root) / a, (-b + root) / a):
                    if self.kind == "Sphere" or abs(o[1] + t * d[1]) <= h / 2:
                        found.append((t, "side"))
        for part, y in (("top", h / 2), ("bottom", -h / 2)):
            if part in self.parts and d[1] != 0.0:
                t = (y - o[1]) / d[1]
                if math.hypot(o[0] + t * d[0], o[2] + t * d[2]) <= r:
                    found.append((t, part))
        found = [f for f in found if f[0] > 0.0]
        if not found:
            return None
        t, part = min(found)
        p = xm.add(o, xm.scale(d, t))
        if xm.dot(self.normal(p, part), d) >= 0.0:
            part = BACK
        return t, part, p

    def normal(self, p, face):
        if face == "top":
            return (0.0, 1.0, 0.0)
        if face == "bottom":
            return (0.0, -1.0, 0.0)
        if self.kind == "Sphere":
            return xm.normalize(p)
        rad = math.hypot(p[0], p[2]) or 1.0
        tilt = self.radius / self.height if self.kind == "Cone" else 0.0
        return xm.normalize((p[0] / rad, tilt, p[2] / rad))

    def texcoord(self, p, face):
        kind = self.kind.lower()
        if face != "side":
            v = p[2] if face == "bottom" else -p[2]
            return ((p[0] / (2 * self.radius) + 0.5, v / (2 * self.radius) + 0.5),
                    f"{kind}-cap-texcoord")
        s = (math.atan2(-p[0], -p[2]) / (2 * math.pi)) % 1.0
        t = (math.asin(max(-1.0, min(1.0, p[1] / self.radius))) / math.pi if self.kind == "Sphere"
             else p[1] / self.height)
        return (s, t + 0.5), f"{kind}-side-texcoord" if kind != "sphere" else "sphere-texcoord"

    def smooth(self, p):
        """Away from the axis, where S is undefined, and from the seam, where it jumps."""
        rad = math.hypot(p[0], p[2])
        return rad > 0.05 * self.radius and (p[2] > 0 or abs(p[0]) > 10 * MARGIN * rad)

    def surface_point(self, rng):
        part = rng.choice(self.parts)
        turn = rng.uniform(-math.pi, math.pi)
        if part == "side":
            y = rng.uniform(-0.45, 0.45) * self.height
            rad = (math.sqrt(self.radius ** 2 - y * y) if self.kind == "Sphere"
                   else self.side_radius(y, self.height, self.radius))
        else:
            y = self.height * (0.5 if part == "top" else -0.5)
            rad = self.radius * rng.uniform(0.1, 0.9)
        return (rad * math.sin(turn), y, rad * math.cos(turn))


class TouchPrimitive(TouchSensor):
    covers = ("isOver", "isActive", "hitPoint_changed", "hitNormal_changed",
              "hitTexCoord_changed", "touchTime")
    rules = {
        **{k: v for k, v in TouchSensor.rules.items() if k != "hit-texcoord"},
        "hit-normal": Rule(
            "20.4.4", "Each movement while isOver is TRUE sends hitNormal_changed: the unit "
            "surface normal at the hit point, in the sensor's coordinate system; it stays "
            "perpendicular to a surface that a Transform between them scales or shears."),
        "transform-order": Rule(
            "10.4.4", "The geometry's Transform applies translation, centre, rotation, "
            "scaleOrientation, scale and the inverses of the last and of the centre, so a hit "
            "point in the sensor's coordinates is that product of the point on the primitive."),
        "box-texcoord": Rule(
            "13.3.1", "hitTexCoord_changed on a Box is the hit face's, upright seen from outside."),
        "sphere-texcoord": Rule(
            "13.3.7", "hitTexCoord_changed on a Sphere has S growing counter-clockwise from above "
            "from 0 at the back (-Z), and T linear in latitude from the south pole to the north "
            "(finding GEOM-CURVED-PIXEL-READINGS).", "reading"),
        "cone-side-texcoord": Rule(
            "13.3.2", "hitTexCoord_changed on a Cone's side has S as on the Sphere and T from 0 at "
            "the base to 1 at the apex, in proportion to height "
            "(finding GEOM-CURVED-PIXEL-READINGS).", "reading"),
        "cone-cap-texcoord": Rule(
            "13.3.2", "hitTexCoord_changed on a Cone's base is (x/2r + 1/2, z/2r + 1/2)."),
        "cylinder-side-texcoord": Rule(
            "13.3.3", "hitTexCoord_changed on a Cylinder's side has S as on the Sphere and T from "
            "0 at the bottom to 1 at the top, in proportion to height "
            "(finding GEOM-CURVED-PIXEL-READINGS).", "reading"),
        "cylinder-cap-texcoord": Rule(
            "13.3.3", "hitTexCoord_changed on a Cylinder's caps is (x/2r + 1/2, 1/2 - z/2r) on the "
            "top and (x/2r + 1/2, z/2r + 1/2) on the bottom."),
    }

    def configure_sensor(self, rng):
        # The unit the geometry and the sensor's coordinates are written in; the
        # outer scale brings the scene back to metres.
        self.unit = rng.choice((1.0, 1.0, 1.0, 1e-4, 1e4))
        if self.unit != 1.0:
            s = xm.f32(1.0 / self.unit)
            self.outer = (*self.outer[:2], (s, s, s))
        u = self.unit
        self.child = (f32v([rng.uniform(-0.5, 0.5) * u for _ in range(3)]), draw_rotation(rng, 0.2),
                      f32v([rng.uniform(0.5, 1.5) for _ in range(3)]))
        self.centre = (f32v([rng.uniform(-0.5, 0.5) * u for _ in range(3)])
                       if rng.random() < 0.5 else (0.0, 0.0, 0.0))
        self.scale_orientation = draw_rotation(rng, 0.4)
        self.kind = rng.choice(("Box", "Sphere", "Cone", "Cone", "Cylinder", "Cylinder"))
        self.size = f32v([x * u for x in self.size])
        self.radius = xm.f32(rng.uniform(0.3, 1.0) * u)
        self.height = xm.f32(rng.uniform(0.5, 2.0) * u)
        whole = {"Box": (), "Sphere": ("side",), "Cone": ("side", "bottom"),
                 "Cylinder": ("side", "top", "bottom")}[self.kind]
        self.missing = tuple(part for part in whole if len(whole) > 1 and rng.random() < 0.15)
        if len(self.missing) == len(whole):
            self.missing = ()
        self.parts = tuple(part for part in whole if part not in self.missing)

    def child_map(self):
        t, r, s = self.child
        c, so = self.centre, self.scale_orientation
        back = (0.0, 0.0, 0.0)
        one = (1.0, 1.0, 1.0)
        none = (0.0, 0.0, 1.0, 0.0)
        out = transform(xm.add(t, c), r, one)
        for step in (transform(back, so, one), transform(back, none, s),
                     transform(back, (*so[:3], -so[3]), one),
                     transform(xm.scale(c, -1.0), none, one)):
            out = compose(out, step)
        return out

    def build(self):
        self.sensor_to_world = transform(*self.outer)
        self.geometry_to_sensor = self.child_map()
        to_world = compose(self.sensor_to_world, self.geometry_to_sensor)
        if self.kind == "Box":
            self.sensed = BoxSolid(self.size, to_world)
        else:
            self.sensed = Round(self.kind, self.radius,
                                2 * self.radius if self.kind == "Sphere" else self.height,
                                self.parts, to_world)
        self.others = []
        if self.blocker:
            self.others.append(Box(self.blocker[1],
                                   transform(self.blocker[0], *IDENTITY_TURN_AND_SCALE)))

    def pick(self, ray) -> Pick:
        if ray is None:
            return Pick(False)
        found = pick(self.sensed, self.others, *ray)
        # Whether a face seen from behind is indicated is not stated, and on a
        # face seen nearly edge-on the hit point magnifies rounding.
        if found.over:
            bearing = xm.normalize(direction(self.sensed.from_world, ray[1]))
            if (found.face == BACK
                    or xm.dot(self.sensed.normal(found.local, found.face), bearing) > -0.05
                    or found.face == "side" and not self.sensed.smooth(found.local)):
                found.robust = False
        return found

    def surface_ray(self, rng):
        target = point(self.sensed.to_world, self.sensed.surface_point(rng))
        origin = draw_origin(rng)
        return origin, f32v(xm.sub(target, origin))

    def geometry_xml(self) -> str:
        if self.kind == "Box":
            return f'<Box size="{encode("SFVec3f", self.size)}"/>'
        radius = "bottomRadius" if self.kind == "Cone" else "radius"
        text = f'<{self.kind} {radius}="{xm.fmt32(self.radius)}"'
        if self.kind != "Sphere":
            text += f' height="{xm.fmt32(self.height)}"'
        return text + "".join(f' {part}="false"' for part in self.missing) + "/>"

    def xml(self, name):
        attrs = transform_attrs(*self.child)
        if any(self.centre):
            attrs += f' center="{encode("SFVec3f", self.centre)}"'
        if self.scale_orientation[3]:
            attrs += f' scaleOrientation="{encode("SFRotation", self.scale_orientation)}"'
        text = (f"<Transform {transform_attrs(*self.outer)}>{self.sensor_xml(name)}"
                f"<Transform {attrs}><Shape>{self.geometry_xml()}</Shape></Transform></Transform>")
        if self.blocker:
            text += (f'<Transform translation="{encode("SFVec3f", self.blocker[0])}">'
                     f'<Shape><Box size="{encode("SFVec3f", self.blocker[1])}"/></Shape></Transform>')
        return text

    def on_move(self, p, k, st, ray, hit):
        if not hit.over:
            return
        where = point(self.geometry_to_sensor, hit.local)
        # A normal goes by the transposed inverse, to stay perpendicular.
        inv = invert(self.geometry_to_sensor)[0]
        n = self.sensed.normal(hit.local, hit.face)
        normal = xm.normalize(tuple(sum(inv[3 * i + c] * n[i] for i in range(3))
                                    for c in range(3)))
        texcoord, rule = self.sensed.texcoord(hit.local, hit.face)
        p.note("transform-order")
        p.emit(k, "hitPoint_changed", exact(where, atol=2e-4 * self.unit), "hit-point")
        p.emit(k, "hitNormal_changed", exact(normal, tol=1e-3), "hit-normal")
        p.emit(k, "hitTexCoord_changed", exact(texcoord, tol=5e-4), rule)


IDENTITY_TURN_AND_SCALE = ((0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0))

MODELS = [TouchSensor, TouchPrimitive]

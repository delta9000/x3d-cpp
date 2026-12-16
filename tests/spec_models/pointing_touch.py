"""TouchSensor (ISO/IEC 19775-1 §20.2, §20.4.4), read from the clause.

A sensor beside a Box (§13.3.1) in nested Transforms, with an unsensed Box that
can block the bearing.
"""

from __future__ import annotations

from . import x3dmath as xm
from ._pointing_detail import (
    PointingModel,
    box_texcoord,
    direction,
    point,
)
from .framework import (
    ANY,
    NEVER,
    OPEN,
    Rule,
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

MODELS = [TouchSensor]

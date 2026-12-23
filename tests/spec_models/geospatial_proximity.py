"""GeoProximitySensor (ISO/IEC 19775-1 25.3.8), read from the clause.

A ProximitySensor whose box stands tangent to the ellipsoid at geoCenter, or
at center, the field's name since version 3.3. Each case is one sensor within
metres of its GeoOrigin, where the bound Viewpoint stands; the viewer moves as
in ProximitySensor's model (envsensors.py).
"""

from __future__ import annotations

import random
from dataclasses import replace

from . import x3dmath as xm
from ._pointing_detail import attr, f32v, invert, point, transform
from .envsensors import ProximitySensor, quat_rotation
from .framework import Rule, Want, encode
from .geospatial import SERIES_ERROR, geo_coordinate_want
from .geospatial_placement import Place


def axes_rotation(x: tuple, y: tuple, z: tuple) -> tuple:
    """The SFRotation that turns the coordinate axes onto x, y and z."""
    trace = x[0] + y[1] + z[2]
    q = (1.0 + trace, y[2] - z[1], z[0] - x[2], x[1] - y[0])
    if trace < 0.0:                 # near a half turn: from the largest diagonal entry
        i = max(range(3), key=lambda n: (x, y, z)[n][n])
        j, k = (i + 1) % 3, (i + 2) % 3
        m = (x, y, z)               # m[column][row]
        v = [0.0, 0.0, 0.0]
        v[i] = 1.0 + m[i][i] - m[j][j] - m[k][k]
        v[j], v[k] = m[j][i] + m[i][j], m[k][i] + m[i][k]
        q = (m[j][k] - m[k][j], *v)
    return quat_rotation(xm.normalize(q))


class GeoProximitySensor(ProximitySensor):
    node = "GeoProximitySensor"
    outputs = {**ProximitySensor.outputs, "geoCoord_changed": "SFVec3d"}
    stored = {"enabled": "SFBool", "size": "SFVec3f"}
    covers = ("enabled", "center", "geoCenter", "geoSystem", "geoOrigin", "size", "isActive",
              "enterTime", "exitTime", "position_changed", "orientation_changed",
              "centerOfRotation_changed", "geoCoord_changed")
    rules = {
        **ProximitySensor.rules,
        "geo-coord": Rule(
            "25.3.8", "geoCoord_changed comes with every position_changed and gives the same "
            "position in the frame of geoSystem."),
        "world-pose": Rule(
            "25.3.8", "position_changed is the viewer's world position, in the local coordinates "
            "of the GeoOrigin, and orientation_changed its orientation there, not in the box's "
            "tangent frame (finding GEOPROX-POSE-FRAME).", "reading"),
    }
    fixed_center = True

    def draw_frame(self, rng: random.Random) -> None:
        self.place = Place.draw(rng)
        osys, origin = self.place.origin
        # A point metres from the origin, in the sensor's own frame.
        near = xm.add(osys.to_gc(origin), tuple(rng.uniform(-3, 3) for _ in range(3)))
        self.coords = tuple(float(xm.fmt64(c)) for c in self.place.system.from_gc(near))
        self.center_field = rng.choice(["geoCenter", "geoCenter", "center"])
        self.frame_t = f32v(self.place.local(self.coords))
        self.frame_r = axes_rotation(*self.place.tangent(self.coords))
        self.frame = transform(self.frame_t, self.frame_r, (1.0, 1.0, 1.0))
        self.to_sensor = invert(self.frame)
        self.center = (0.0, 0.0, 0.0)

    def xml(self, name: str) -> str:
        enabled = "" if self.enabled else ' enabled="false"'
        return (f'<Group><Viewpoint DEF="{name}_VP" position="0 0 0"/>'
                f'<NavigationInfo DEF="{name}_Nav" type=\'"NONE"\'/>'
                f'<GeoProximitySensor DEF="{name}" {self.place.attribute()} '
                f'{self.center_field}="{encode("SFVec3d", self.coords)}" '
                f'{attr("size", "SFVec3f", self.size)}{enabled}>{self.place.origin_xml()}'
                '</GeoProximitySensor></Group>')

    def predict(self, sends):
        p = super().predict(sends)
        osys, origin = self.place.origin
        base = osys.to_gc(origin)
        metres = 1e-4 + SERIES_ERROR[self.place.system.kind] + SERIES_ERROR[osys.kind]
        turn = xm.quat(self.frame_r)
        for outs in p.events.values():
            for i, out in enumerate(list(outs)):
                values = out.want.values
                if out.field == "position_changed":
                    world = tuple(point(self.frame, v) for v in values)
                    outs[i] = replace(out, want=Want(world, atol=metres),
                                      also=(*out.also, "world-pose") if values else out.also)
                    geo = geo_coordinate_want(self.place.system, tuple(
                        xm.add(base, v) for v in world), metres) if values else out.want
                    outs.append(replace(out, field="geoCoord_changed", want=geo,
                                        also=(*out.also, "geo-coord") if values else out.also))
                elif out.field == "orientation_changed" and values:
                    world = tuple(quat_rotation(xm.quat_mul(turn, xm.quat(v))) for v in values)
                    outs[i] = replace(out, want=replace(out.want, values=world),
                                      also=(*out.also, "world-pose"))
        return p


MODELS = [GeoProximitySensor]

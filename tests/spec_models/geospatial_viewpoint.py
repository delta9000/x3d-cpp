"""GeoViewpoint (ISO/IEC 19775-1 clause 25.3.11), read from the camera the host is given.

GeoViewpointCamera binds and unbinds a GeoViewpoint beside a Viewpoint under a
TELEPORT transition, edits its fields and travels between the binds.
GeoViewpointFraming looks at boxes on the ground with viewAll. The coordinate
conversions are those of geospatial.py.
"""

from __future__ import annotations

import random

from . import x3dmath as xm
from .framework import FrameCheck, Model, Prediction, Rule, Send, act, encode
from .geospatial import geo_coordinate_want
from .geospatial_placement import ORIGIN_FIELDS, FRAME_RULES, Place
from .grouping_tree import near
from .viewing import ViewAllFraming, ViewpointCamera

VIEW_RULES = ViewpointCamera.rules


def camera_check(rule: str, expected: str, test) -> FrameCheck:
    return FrameCheck("", rule, expected, test, "camera")


class GeoViewpointCamera(Model):
    node = "GeoViewpoint"
    root = "Group"
    parts = {"A": "Viewpoint", "G": "GeoViewpoint", "O": "GeoOrigin"}
    covers = (*(f"G.{f}" for f in ("position", "orientation", "fieldOfView", "nearDistance",
                                   "farDistance", "retainUserOffsets", "speedFactor", "geoSystem",
                                   "geoOrigin")), *(f"O.{f}" for f in ORIGIN_FIELDS["GeoOrigin"]))
    rules = {
        "pose": Rule("25.3.11", "The viewer is at position with +Y the ellipsoid's normal, -Z "
                     "towards the north pole and +X east, turned by orientation."),
        "speed": Rule("25.3.11", "Travel is at (elevation / 10) speedFactor metres per second, "
                      "the recommended speed.", "reading"),
        "reset": VIEW_RULES["reset"],
        "retain": VIEW_RULES["retain"],
        "plain": Rule("23.3.1", "With the GeoViewpoint unbound the view is the Viewpoint's again."),
        "perspective": Rule("25.3.11", "fieldOfView behaves as the Viewpoint's."),
        "near": VIEW_RULES["near"],
        "far": VIEW_RULES["far"],
        "clip-open": VIEW_RULES["clip-open"],
        **{name: rule for name, rule in FRAME_RULES.items() if name != "no-origin"},
    }
    solo = True
    navigation = True
    ticks = 20
    feed_ticks = tuple(range(20))
    clocks = [(8, 0.0), (16, 0.0)]
    TYPES = {"position": "SFVec3d", "orientation": "SFRotation", "fieldOfView": "SFFloat",
             "nearDistance": "SFFloat", "farDistance": "SFFloat", "retainUserOffsets": "SFBool"}

    def value(self, rng: random.Random, field: str):
        if field == "position":
            place = self.place
            coords = place.system.from_gd(place.lat + rng.uniform(-0.02, 0.02),
                                          place.lon + rng.uniform(-0.02, 0.02),
                                          rng.uniform(200.0, 3000.0))
            return tuple(float(xm.fmt64(c)) for c in coords)
        if field == "orientation":
            axis = rng.choice(((0.0, 1.0, 0.0), (1.0, 0.0, 0.0), (0.6, 0.8, 0.0)))
            return (*axis, rng.randint(-10, 10) / 8)
        return rng.choice({"fieldOfView": (0.5, 0.75, 1.25), "nearDistance": (-1.0, 0.5, 2.0),
                           "farDistance": (-1.0, 4096.0, 65536.0),
                           "retainUserOffsets": (False, True)}[field])

    def configure(self, rng: random.Random) -> None:
        self.place = Place.draw(rng)
        self.start = {f: self.value(rng, f) for f in self.TYPES}
        self.factor = rng.choice((0.25, 0.5, 1.0, 2.0))
        self.sends.append(Send(1, "G.set_bind", "SFBool", True))
        bound, moving = True, False
        for k in range(2, self.clock.ticks):
            pick = rng.random()
            if moving:
                self.sends.append(act(k, "nav-move 0 0 0"))
                moving = False
            elif pick < 0.35 and k < self.clock.ticks - 1 and bound:
                self.sends.append(act(k, f"nav-move {rng.choice((1, -1))} 0 0"))
                moving = True
            elif pick < 0.6:
                bound = not bound
                node = "G" if bound else "A"
                self.sends.append(Send(k, f"{node}.set_bind", "SFBool", True))
            else:
                field = rng.choice(list(self.TYPES))
                self.sends.append(Send(k, f"G.{field}", self.TYPES[field], self.value(rng, field)))

    def xml(self, name: str) -> str:
        attrs = "".join(f' {f}="{encode(self.TYPES[f], v)}"' for f, v in self.start.items())
        origin = self.place.origin_xml().replace("<GeoOrigin", f'<GeoOrigin DEF="{name}_O"')
        return (f'<Group DEF="{name}"><NavigationInfo type=\'"FLY"\' '
                f'transitionType=\'"TELEPORT"\'/><Viewpoint DEF="{name}_A" position="1 2 3"/>'
                f'<GeoViewpoint DEF="{name}_G" {self.place.attribute()}{attrs} '
                f'speedFactor="{xm.fmt32(self.factor)}">{origin}</GeoViewpoint></Group>')

    def pose(self, f: dict) -> tuple[tuple, tuple, tuple]:
        """The eye, the view direction and the up vector."""
        east, up, south = self.place.tangent(f["position"])
        turn = xm.quat(f["orientation"])

        def out(v):
            x, y, z = xm.rotate(turn, v)
            return tuple(x * e + y * u + z * s for e, u, s in zip(east, up, south))

        return self.place.local(f["position"]), out((0.0, 0.0, -1.0)), out((0.0, 1.0, 0.0))

    def predict(self, sends) -> Prediction:
        p = Prediction()
        fields = dict(self.start)
        bound = False
        # Travel is along the view direction, so one number gives the offset.
        ahead_by, stored, why, move = 0.0, 0.0, "pose", 0.0
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in range(self.clock.ticks):
            for s in by_tick.get(k, []):
                if s.field == "nav-move":
                    move = float(s.value.split()[1])
                    continue
                node, field = s.field.split(".")
                if field != "set_bind":
                    fields[field] = s.value
                elif node == "A":
                    stored, bound = ahead_by, False
                elif not bound:
                    bound = True
                    keep = fields["retainUserOffsets"]
                    ahead_by, why = (stored, "retain") if keep else (0.0, "reset")
            if not bound:
                p.frames[k] = [camera_check("plain", "at 1 2 3",
                                            lambda c: near(c["position"], (1.0, 2.0, 3.0), 1.0))]
                continue
            eye, ahead, up = self.pose(fields)
            if move:
                height = self.height(xm.add(eye, xm.scale(ahead, ahead_by)))
                ahead_by += move * height / 10 * self.factor / self.clock.fps
                why = "speed"
            p.frames[k] = self.checks(fields, eye, ahead, up, ahead_by, why)
        return p

    def height(self, local: tuple) -> float:
        """The height above the ellipsoid of a point of the local frame."""
        osys, coords = self.place.origin
        return self.place.height(xm.add(local, osys.to_gc(coords)))

    def checks(self, f, eye, ahead, up, ahead_by, why) -> list[FrameCheck]:
        at = xm.add(eye, xm.scale(ahead, ahead_by))
        # The runner writes six digits of a position.
        reach = self.place.error() + 1e-5 * xm.norm(at) + 2e-4 * abs(ahead_by)
        out = [camera_check(rule, f"at {at}", lambda c: xm.norm(xm.sub(c["position"], at)) <= reach)
               for rule in dict.fromkeys((why, "pose", *self.place.rules()))]
        out.append(camera_check("pose", f"facing {ahead}, up {up}", lambda c:
                                near(c["direction"], ahead, 8.0) and near(c["up"], up, 8.0)))
        angle = f["fieldOfView"]
        out.append(camera_check("perspective", f"fieldOfView {angle}", lambda c:
                                not c["ortho"] and near([c["fieldOfView"]], [angle], 1.0)))
        for key, rule, want in (("nearPlane", "near", f["nearDistance"]),
                                ("farPlane", "far", f["farDistance"])):
            if want <= 0:
                out.append(camera_check("clip-open", "any distance", lambda c: None))
            else:
                out.append(camera_check(rule, f"{key} {want}", lambda c, key=key, want=want:
                                        near([c[key]], [want], want)))
        return out


class GeoViewpointFraming(ViewAllFraming):
    """viewAll on a GeoViewpoint, whose centerOfRotation is a coordinate of its geoSystem."""

    node = "GeoViewpoint"
    further = True
    parts = {"T": "Transform", "V": "GeoViewpoint"}
    covers = ("V.viewAll", "V.centerOfRotation")
    stored = {"V.centerOfRotation": "SFVec3d", "V.fieldOfView": "SFFloat"}
    rules = {**{name: rule for name, rule in ViewAllFraming.rules.items() if name != "fit-ortho"},
             "center": Rule("25.3.11", "centerOfRotation is set to the centre of the box, in the "
                            "node's spatial reference frame.")}
    VIEWS = "V"

    def configure(self, rng: random.Random) -> None:
        self.geo = Place.draw(rng)
        super().configure(rng)
        self.place = ((0.0, 0.0, 0.0), (0.0, 1.0, 0.0, 0.0))    # the node is not in the Transform
        self.at = self.geo.coordinate(rng)

    def view_xml(self, name: str) -> str:
        on = encode("SFBool", self.way == "bind")
        return (f'<GeoViewpoint DEF="{name}_V" {self.geo.attribute()} fieldOfView="{self.angle}" '
                f'viewAll="{on}" position="{encode("SFVec3d", self.at)}" '
                f'orientation="{encode("SFRotation", self.pose[1])}" nearDistance="{self.near}" '
                f'farDistance="{self.far}">{self.geo.origin_xml()}</GeoViewpoint>')

    def eye(self) -> tuple[tuple, float]:
        eye = self.geo.local(self.at)
        return eye, self.geo.error() + 1e-5 * xm.norm(eye)

    def center(self, middle: tuple):
        osys, coords = self.geo.origin
        return geo_coordinate_want(self.geo.system, (xm.add(middle, osys.to_gc(coords)),),
                                   self.geo.error())


MODELS = [GeoViewpointCamera, GeoViewpointFraming]

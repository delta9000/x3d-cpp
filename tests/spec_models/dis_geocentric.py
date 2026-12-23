"""DIS entities on the globe (ISO/IEC 19775-1 28.2.3 with 25.2.3).

The models of dis_network.py again, with `geoCoords` set: an EspduTransform whose
own coordinates start at a point of the globe, given in a random spatial
reference frame, and a DISEntityManager that hears entities at geocentric
locations. The local axes there are those of 25.3.3: x east, y up, z south.
"""

from __future__ import annotations

import math

from . import x3dmath as xm
from .dis_network import (EntityArrivals, EntityReader, EntityWriter, Placement, vector)
from .framework import FrameCheck, Rule, Send
from .geospatial import gc_to_gd, gd_to_gc, random_region, random_system

GLOBE = Rule("28.2.3", "The entity's coordinates are relative to geoCoords, and its DIS location is "
             "geocentric: from the Earth's centre, x to longitude 0, z to the north pole.", "reading")
COMPASS = Rule("28.2.3", "The entity's x, y and z point east, up and south at geoCoords, and DIS "
               "directions are geocentric.", "reading")


def on_globe(system, coords) -> Placement:
    """The tangent frame at a coordinate, in geocentric axes."""
    gc = system.to_gc(coords)
    lat, lon, _ = gc_to_gd(gc, system.ellipsoid)
    lat, lon = math.radians(lat), math.radians(lon)
    east = (-math.sin(lon), math.cos(lon), 0.0)
    up = (math.cos(lat) * math.cos(lon), math.cos(lat) * math.sin(lon), math.sin(lat))
    south = (math.sin(lat) * math.cos(lon), math.sin(lat) * math.sin(lon), -math.cos(lat))
    return Placement(tuple(zip(east, up, south)), gc)


def printed(a, b):
    """Equal to a metre and a half, single precision at the Earth's radius, and
    the six digits in which the runner prints a feed."""
    return abs(a - b) < 1.5 + 5.0 * 10.0 ** (math.floor(math.log10(max(abs(b), 1.0))) - 6)


class Anchored:
    """geoCoords in a random frame near a random place."""

    def anchor(self, rng):
        self.lat, self.lon = random_region(rng)
        self.system = random_system(rng, self.lat, self.lon)
        self.coords = self.near(rng)

    def near(self, rng):
        value = self.system.from_gd(self.lat + rng.uniform(-0.1, 0.1), self.lon + rng.uniform(-0.1, 0.1),
                                    rng.uniform(-50, 9000))
        return tuple(float(xm.fmt64(c)) for c in value)

    def geo(self):
        return (f" geoSystem='{self.system.attribute()}' "
                f'geoCoords="{" ".join(xm.fmt64(c) for c in self.coords)}"')


class GeocentricWriter(Anchored, EntityWriter):
    """An entity that is moved by geoCoords as well as by translation."""

    covers = (*EntityWriter.covers, "geoCoords", "geoSystem")
    rules = {**EntityWriter.rules, "globe": GLOBE, "axes": COMPASS,
             "orientation": Rule("28.2.3", "The rotation goes out as the Euler angles of the body's "
                                 "axes against the geocentric ones.", "reading")}
    position = "globe", {"atol": 0.02, "rtol": 0.0}

    def draw(self, rng):
        self.anchor(rng)
        super().draw(rng)
        for tick in rng.sample(range(1, 24), 3):
            self.sends.append(Send(tick, "set_geoCoords", "SFVec3d", self.near(rng)))

    def common(self, mode, more=""):
        return super().common(mode, more + self.geo())

    def placement(self, values):
        return on_globe(self.system, values.get("geoCoords", self.coords))


class GeocentricReader(Anchored, EntityReader):
    """A remote entity near the geoCoords of its EspduTransform, up to 30 km away."""

    covers = (*EntityReader.covers, "geoCoords", "geoSystem")
    rules = {**EntityReader.rules, "globe": GLOBE, "axes": COMPASS,
             "orientation": Rule("28.2.3", "The Euler angles are against the geocentric axes, and "
                                 "arrive as a rotation from the local ones.", "reading"),
             "drawn": Rule("28.2.3", "The entity's geometry is drawn at its geocentric location, "
                           "as that of a GeoLocation without a GeoOrigin.", "reading")}
    position = "globe", 0.02
    feed_ticks = tuple(range(0, 40, 5))

    def draw(self, rng):
        self.anchor(rng)
        self.frame = on_globe(self.system, self.coords)
        self.reach = rng.choice((20.0, 20.0, 3e4))
        super().draw(rng)

    def far(self, rng, size=20.0):
        return self.frame.point(vector(rng, self.reach))

    def common(self, mode, more=""):
        return super().common(mode, more + self.geo())

    def xml(self, name):
        shape = f'<Shape DEF="{name}_Body"><Box/></Shape>'
        return super().xml(name).removesuffix("/>") + f">{shape}</EspduTransform>"

    def predict(self, sends):
        p = super().predict(sends)
        for tick in self.feed_ticks:
            want = p.stored.get(tick, {}).get("translation")
            if want is None:
                continue
            place = self.frame.point(want[0].values[0])

            def check(seen, place=place):
                return "origin" in seen and all(map(printed, seen["origin"], place))
            p.frames.setdefault(tick, []).append(FrameCheck("Body", "drawn", f"drawn at {place}", check))
        return p


class GeocentricArrivals(EntityArrivals):
    """A manager that hears entities all over the globe."""

    rules = {**EntityArrivals.rules, "place": Rule(
        "28.3.3", "An entity heard more than 1000 km from the origin has a geocentric location and "
        "is drawn there, as a GeoLocation without a GeoOrigin.", "reading")}
    close = staticmethod(printed)

    @staticmethod
    def slack(place, first):
        """The entity's translation is single precision, from where it was first
        heard, and is turned into the geocentric axes in single precision."""
        return math.dist(place, first) * 2.0 ** -21

    def far(self, rng):
        if rng.random() < 0.7 or not self.shown:
            self.region = (rng.uniform(-89, 89), rng.uniform(-180, 180))
        lat, lon = self.region
        place = gd_to_gc(lat, lon, rng.uniform(-100, 20000))
        return place, place


MODELS = [GeocentricWriter, GeocentricReader, GeocentricArrivals]

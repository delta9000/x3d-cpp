"""Geospatial component (ISO/IEC 19775-1 clause 25), read from the clause.

25.2.3 names the spatial reference frames a geoSystem field selects, 25.2.4
what a coordinate means in each, and 25.2.2 and 25.2.5 how a browser turns
one into a local coordinate: geocentric, in double precision, less the
GeoOrigin's geocentric coordinate, then cast to single precision. 25.3.7
gives GeoPositionInterpolator, which interpolates within its own frame and
sends the result both as given and as a local coordinate. GeoTouchSensor
(25.3.9) is a TouchSensor beside a Box within metres of its GeoOrigin that also
gives the hit point back in the frame of its own geoSystem.

The conversions are the textbook ones, written here from their definitions:
geodetic to geocentric on an ellipsoid of Table 25.3, the transverse Mercator
of UTM as Krueger's series in the third flattening, and Web Mercator.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass

from . import x3dmath as xm
from ._pointing_detail import point
from .framework import ANY, NEVER, OPEN, Prediction, Rule, Send, Want, encode, exact
from .interpolation import KeyframeModel, random_fraction, random_keys
from .pointing_touch import TouchSensor

# Table 25.3: semi-major axis (m) and inverse flattening.
ELLIPSOIDS = {
    "AA": (6377563.396, 299.3249646), "AM": (6377340.189, 299.3249646),
    "AN": (6378160.0, 298.25), "BN": (6377483.865, 299.1528128),
    "BR": (6377397.155, 299.1528128), "CC": (6378206.4, 294.9786982),
    "CD": (6378249.145, 293.465), "EA": (6377276.345, 300.8017),
    "EB": (6377298.556, 300.8017), "EC": (6377301.243, 300.8017),
    "ED": (6377295.664, 300.8017), "EE": (6377304.063, 300.8017),
    "EF": (6377309.613, 300.8017), "FA": (6378155.0, 298.3),
    "HE": (6378200.0, 298.3), "HO": (6378270.0, 297.0),
    "ID": (6378160.0, 298.247), "IN": (6378388.0, 297.0),
    "KA": (6378245.0, 298.3), "RF": (6378137.0, 298.257222101),
    "SA": (6378160.0, 298.25), "WD": (6378135.0, 298.26),
    "WE": (6378137.0, 298.257223563),
}
UTM_K0, UTM_E0, UTM_N0_SOUTH = 0.9996, 500000.0, 10000000.0
S_STEPS = 2.5e-7                    # two float32 steps of a fraction below 1
F32_STEP = 1.2e-7                   # one float32 step, relative
# Metres a conversion may differ by: the UTM series to n^4 is good to well
# under a micrometre in latitude, plus rounding, near the central meridian.
SERIES_ERROR = {"GD": 1e-6, "GC": 1e-6, "WM": 1e-6, "UTM": 1e-5}


def gd_to_gc(lat: float, lon: float, h: float, ell: str = "WE") -> tuple:
    a, inv_f = ELLIPSOIDS[ell]
    f = 1.0 / inv_f
    e2 = f * (2.0 - f)
    phi, lam = math.radians(lat), math.radians(lon)
    n = a / math.sqrt(1.0 - e2 * math.sin(phi) ** 2)
    return ((n + h) * math.cos(phi) * math.cos(lam),
            (n + h) * math.cos(phi) * math.sin(lam),
            (n * (1.0 - e2) + h) * math.sin(phi))


def gc_to_gd(gc: tuple, ell: str = "WE") -> tuple:
    """(latitude, longitude, height) of a geocentric point away from the poles.

    Fixed point of tan(latitude) = (z + e2 N sin(latitude)) / p.
    """
    a, inv_f = ELLIPSOIDS[ell]
    f = 1.0 / inv_f
    e2 = f * (2.0 - f)
    x, y, z = gc
    p = math.hypot(x, y)
    phi = math.atan2(z, p * (1.0 - e2))
    for _ in range(20):
        n = a / math.sqrt(1.0 - e2 * math.sin(phi) ** 2)
        phi = math.atan2(z + e2 * n * math.sin(phi), p)
    n = a / math.sqrt(1.0 - e2 * math.sin(phi) ** 2)
    return math.degrees(phi), math.degrees(math.atan2(y, x)), p / math.cos(phi) - n


def _krueger(ell: str):
    a, inv_f = ELLIPSOIDS[ell]
    f = 1.0 / inv_f
    n = f / (2.0 - f)
    big_a = a / (1.0 + n) * (1.0 + n * n / 4.0 + n ** 4 / 64.0)
    alpha = (n / 2 - 2 * n ** 2 / 3 + 5 * n ** 3 / 16 + 41 * n ** 4 / 180,
             13 * n ** 2 / 48 - 3 * n ** 3 / 5 + 557 * n ** 4 / 1440,
             61 * n ** 3 / 240 - 103 * n ** 4 / 140, 49561 * n ** 4 / 161280)
    beta = (n / 2 - 2 * n ** 2 / 3 + 37 * n ** 3 / 96 - n ** 4 / 360,
            n ** 2 / 48 + n ** 3 / 15 - 437 * n ** 4 / 1440,
            17 * n ** 3 / 480 - 37 * n ** 4 / 840, 4397 * n ** 4 / 161280)
    delta = (2 * n - 2 * n ** 2 / 3 - 2 * n ** 3 + 116 * n ** 4 / 45,
             7 * n ** 2 / 3 - 8 * n ** 3 / 5 - 227 * n ** 4 / 45,
             56 * n ** 3 / 15 - 136 * n ** 4 / 35, 4279 * n ** 4 / 630)
    e = 2.0 * math.sqrt(n) / (1.0 + n)
    return big_a, alpha, beta, delta, e


def central_meridian(zone: int) -> float:
    return -183.0 + 6.0 * zone


def gd_to_utm(lat: float, lon: float, zone: int, south: bool, ell: str = "WE") -> tuple:
    """(northing, easting) of a geodetic point in a UTM zone."""
    big_a, alpha, _, _, e = _krueger(ell)
    phi, dlam = math.radians(lat), math.radians(lon - central_meridian(zone))
    t = math.sinh(math.atanh(math.sin(phi)) - e * math.atanh(e * math.sin(phi)))
    xi = math.atan2(t, math.cos(dlam))
    eta = math.atanh(math.sin(dlam) / math.sqrt(1.0 + t * t))
    north = xi + sum(a * math.sin(2 * j * xi) * math.cosh(2 * j * eta)
                     for j, a in enumerate(alpha, 1))
    east = eta + sum(a * math.cos(2 * j * xi) * math.sinh(2 * j * eta)
                     for j, a in enumerate(alpha, 1))
    return ((UTM_N0_SOUTH if south else 0.0) + UTM_K0 * big_a * north,
            UTM_E0 + UTM_K0 * big_a * east)


def utm_to_gd(northing: float, easting: float, zone: int, south: bool,
              ell: str = "WE") -> tuple:
    """(latitude, longitude) in degrees of a UTM coordinate."""
    big_a, _, beta, delta, _ = _krueger(ell)
    xi = (northing - (UTM_N0_SOUTH if south else 0.0)) / (UTM_K0 * big_a)
    eta = (easting - UTM_E0) / (UTM_K0 * big_a)
    xi1 = xi - sum(b * math.sin(2 * j * xi) * math.cosh(2 * j * eta)
                   for j, b in enumerate(beta, 1))
    eta1 = eta - sum(b * math.cos(2 * j * xi) * math.sinh(2 * j * eta)
                     for j, b in enumerate(beta, 1))
    chi = math.asin(math.sin(xi1) / math.cosh(eta1))
    phi = chi + sum(d * math.sin(2 * j * chi) for j, d in enumerate(delta, 1))
    lam = math.atan2(math.sinh(eta1), math.cos(xi1))
    return math.degrees(phi), central_meridian(zone) + math.degrees(lam)


WM_RADIUS = ELLIPSOIDS["WE"][0]


def gd_to_wm(lat: float, lon: float) -> tuple:
    return (WM_RADIUS * math.radians(lon),
            WM_RADIUS * math.log(math.tan(math.pi / 4 + math.radians(lat) / 2)))


def wm_to_gd(x: float, y: float) -> tuple:
    return math.degrees(math.atan(math.sinh(y / WM_RADIUS))), math.degrees(x / WM_RADIUS)


@dataclass(frozen=True)
class GeoSystem:
    """One geoSystem field value (25.2.3) and how its coordinates convert (25.2.4)."""

    kind: str                       # GD, UTM, GC or WM
    strings: tuple[str, ...]
    ellipsoid: str = "WE"
    longitude_first: bool = False
    zone: int = 0
    south: bool = False
    easting_first: bool = False
    lon360: bool = False            # GD longitudes written in 0..360

    @property
    def rule(self) -> str:
        """The rule the conversion to a local coordinate follows."""
        if self.ellipsoid != "WE":
            return "ellipsoid"
        return {"GD": "local-gd", "UTM": "local-utm", "GC": "local-gc", "WM": "local-wm"}[self.kind]

    def to_gc(self, v) -> tuple:
        if self.kind == "GC":
            return tuple(v)
        if self.kind == "WM":
            lat, lon = wm_to_gd(v[0], v[1])
            return gd_to_gc(lat, lon, v[2])
        if self.kind == "UTM":
            north, east = (v[1], v[0]) if self.easting_first else (v[0], v[1])
            lat, lon = utm_to_gd(north, east, self.zone, self.south, self.ellipsoid)
            return gd_to_gc(lat, lon, v[2], self.ellipsoid)
        lat, lon = (v[1], v[0]) if self.longitude_first else (v[0], v[1])
        return gd_to_gc(lat, lon, v[2], self.ellipsoid)

    def from_gd(self, lat: float, lon: float, h: float) -> tuple:
        """The coordinate, in this frame, of a WGS84 geodetic point."""
        if self.kind == "GC":
            return gd_to_gc(lat, lon, h)
        if self.kind == "WM":
            return (*gd_to_wm(lat, lon), h)
        if self.kind == "UTM":
            north, east = gd_to_utm(lat, lon, self.zone, self.south, self.ellipsoid)
            return (east, north, h) if self.easting_first else (north, east, h)
        if self.lon360 and lon < 0:
            lon += 360.0
        return (lon, lat, h) if self.longitude_first else (lat, lon, h)

    def from_gc(self, gc: tuple) -> tuple:
        """The coordinate, in this frame, of a geocentric point."""
        return tuple(gc) if self.kind == "GC" else self.from_gd(*gc_to_gd(gc, self.ellipsoid))

    def attribute(self) -> str:
        return " ".join(f'"{s}"' for s in self.strings)


def random_system(rng: random.Random, lat: float, lon: float) -> GeoSystem:
    """A geoSystem that can express the region around (lat, lon) without wrapping."""
    pick = rng.random()
    if pick < 0.4:
        strings = [rng.choice(["GD", "GD", "GDC"])]
        ell = "WE"
        if rng.random() < 0.5:
            ell = rng.choice(["WE", "WE", *ELLIPSOIDS])
            strings.append(ell)
        first = rng.choice([None, None, "latitude_first", "longitude_first"])
        if first:
            strings.append(first)
        rng.shuffle(strings[1:]) if len(strings) > 2 else None
        return GeoSystem("GD", tuple(strings), ell, first == "longitude_first",
                         lon360=abs(lon) > 150 or (lon > 0 and rng.random() < 0.3))
    if pick < 0.7:
        zone = int((lon + 180.0) // 6.0) % 60 + 1
        south = lat < 0
        strings = ["UTM", f"Z{zone}"]
        options = []
        if south:
            options.append("S")
        ell = "WE"
        if rng.random() < 0.3:
            ell = rng.choice(list(ELLIPSOIDS))
            options.append(ell)
        first = rng.choice([None, None, "northing_first", "easting_first"])
        if first:
            options.append(first)
        rng.shuffle(options)
        return GeoSystem("UTM", tuple(strings + options), ell, zone=zone, south=south,
                         easting_first=first == "easting_first")
    if pick < 0.88:
        return GeoSystem("GC", (rng.choice(["GC", "GC", "GCC"]),))
    return GeoSystem("WM", ("WM",))


def random_region(rng: random.Random) -> tuple[float, float]:
    """A point at most 2.5 degrees from its UTM zone's central meridian."""
    zone = rng.randint(1, 60)
    lat = rng.uniform(-75.0, 75.0)
    return lat, central_meridian(zone) + rng.uniform(-2.5, 2.5)


class GeoPositionInterpolator(KeyframeModel):
    """25.3.7: key values in a spatial reference frame, interpolated within it."""

    node = "GeoPositionInterpolator"
    value_type = "SFVec3d"
    outputs = {"geovalue_changed": "SFVec3d", "value_changed": "SFVec3f"}
    stored = {"geovalue_changed": "SFVec3d", "value_changed": "SFVec3f", "key": "MFFloat",
              "keyValue": "MFVec3d"}
    covers = ("set_fraction", "key", "keyValue", "geovalue_changed", "value_changed",
              "geoOrigin", "geoSystem")

    rules = {
        **KeyframeModel.rules,
        "initial": Rule(
            "19.3.1", "Read before any input, geovalue_changed is keyValue[0] and "
            "value_changed its local coordinate; with no key values both are (0, 0, 0).",
            "reading"),
        "local-gd": Rule(
            "25.2.5", "value_changed is the geocentric coordinate of the "
            "geodetic (WGS84) value, less the GeoOrigin's, cast to single precision."),
        "local-utm": Rule(
            "25.2.5", "value_changed is the geocentric coordinate of the UTM "
            "value (scale 0.9996 on the zone's central meridian, false easting 500 km, false "
            "northing 10000 km with \"S\"), less the GeoOrigin's."),
        "local-gc": Rule(
            "25.2.5", "value_changed is the geocentric value less the "
            "GeoOrigin's geocentric coordinate."),
        "local-wm": Rule(
            "25.2.4", "A Web Mercator coordinate is the spherical (pseudo-)Mercator of EPSG:3857 "
            "on the WGS84 semi-major axis; its elevation is above the WGS84 ellipsoid.",
            "reading"),
        "ellipsoid": Rule(
            "25.2.3", "A coordinate on another ellipsoid of Table 25.3 converts to geocentric "
            "with that ellipsoid's shape and the same centre and axes (no datum shift).",
            "reading"),
        "rotate-y-up": Rule(
            "25.3.6", "rotateYUp turns local up onto +Y but leaves the heading about it unsaid.",
            "open"),
    }

    ticks = 24

    def configure(self, rng: random.Random) -> None:
        self.lat, self.lon = random_region(rng)
        self.system = random_system(rng, self.lat, self.lon)
        self.origin = None
        self.rotate_y_up = False
        if rng.random() < 0.65:
            olat = self.lat + rng.uniform(-0.05, 0.05)
            olon = self.lon + rng.uniform(-0.05, 0.05)
            osys = random_system(rng, self.lat, self.lon)
            self.origin = (osys, osys.from_gd(olat, olon, rng.uniform(-50.0, 500.0)))
            self.rotate_y_up = rng.random() < 0.1
        n = rng.choice([0, 1, 2, 2, 3, 3, 4, 5])
        self.key = random_keys(rng, n)
        self.key_value = self.random_frames(rng, n, 1)
        ticks = self.clock.ticks
        key, key_value = self.key, self.key_value
        rekey = {rng.randrange(1, ticks) for _ in range(rng.choice([0, 0, 0, 1, 2]))}
        for k in range(ticks):
            if k in rekey:
                n2 = rng.choice([0, 1, 2, 3, 4])
                key = random_keys(rng, n2)
                key_value = self.random_frames(rng, n2, 1)
                self.sends.append(Send(k, "set_key", "MFFloat", key))
                if rng.random() < 0.9:
                    self.sends.append(Send(k, "set_keyValue", "MFVec3d", key_value))
                if rng.random() < 0.85:
                    continue
            if rng.random() < 0.6:
                self.sends.append(Send(k, "set_fraction", "SFFloat",
                                       xm.f32(random_fraction(rng, key))))

    def random_value(self, rng: random.Random):
        """A key value within about 15 km of the region's centre, in the node's frame."""
        lat = self.lat + rng.uniform(-0.12, 0.12)
        lon = self.lon + rng.uniform(-0.12, 0.12)
        value = self.system.from_gd(lat, lon, rng.uniform(-100.0, 3000.0))
        return tuple(float(xm.fmt64(c)) for c in value)

    def interpolate(self, a, b, s):
        return xm.lerp(a, b, s)

    def magnitude(self) -> float:
        return 1.0

    initial_empty = (0.0, 0.0, 0.0)

    def xml(self, name: str) -> str:
        child = ""
        if self.origin:
            osys, coords = self.origin
            y_up = ' rotateYUp="true"' if self.rotate_y_up else ""
            child = (f"<GeoOrigin containerField=\"geoOrigin\" geoSystem='{osys.attribute()}' "
                     f'geoCoords="{encode("SFVec3d", coords)}"{y_up}/>')
        return (f'<GeoPositionInterpolator DEF="{name}" key="{encode("MFFloat", self.key)}" '
                f'keyValue="{encode("MFVec3d", self.key_value)}" '
                f"geoSystem='{self.system.attribute()}'>{child}</GeoPositionInterpolator>")

    # ---- precision
    # The fraction s is single precision, and so may be its arithmetic: a
    # component of the interpolant may be off by two float32 steps of s times
    # the component's difference between the two keys.

    def pair_at(self, key: list[float], key_value: list, t: float) -> tuple:
        """The key values whose interpolant f(t) is, or (v, v) at and past the keys."""
        n = len(key)
        if t < key[0]:
            return key_value[0], key_value[0]
        if t > key[-1]:
            return key_value[n - 1], key_value[n - 1]
        if t in key:
            return key_value[key.index(t)], key_value[n - 1 - key[::-1].index(t)]
        i = max(j for j in range(n) if key[j] < t)
        return key_value[i], key_value[i + 1]

    def geo_want(self, values: tuple, a, b, key_value: list) -> Want:
        """A key value or interpolant; at a key the arithmetic may still run
        through a neighbouring key, so allow double rounding on the largest."""
        big = [max(abs(v[c]) for v in key_value) for c in range(3)]
        atol = tuple(S_STEPS * abs(y - x) + 1e-15 * max(m, 1.0)
                     for x, y, m in zip(a, b, big))
        return Want(tuple(values), atol=atol)

    # ---- the local coordinate of 25.2.5

    def unrounded(self, geo) -> tuple:
        gc = self.system.to_gc(geo)
        if self.origin:
            osys, coords = self.origin
            gc = xm.sub(gc, osys.to_gc(coords))
        return gc

    def local_want(self, values: tuple, a, b) -> Want:
        """value_changed: each geo value as a local coordinate, cast to single precision."""
        series = max(SERIES_ERROR[self.system.kind],
                     SERIES_ERROR[self.origin[0].kind] if self.origin else 0.0)
        la, lb = self.unrounded(a), self.unrounded(b)
        locals_ = tuple(tuple(xm.f32(c) for c in self.unrounded(v)) for v in values)
        # One step for a value on the tie between two floats, half a step for the
        # shortest decimal the runner prints.
        atol = tuple(1.5 * F32_STEP * max(abs(x), abs(y)) + S_STEPS * abs(y - x) + series
                     for x, y in zip(la, lb))
        return Want(locals_, atol=atol)

    def local_rule(self, p: Prediction) -> str:
        """Credit the origin's frame, and return the rule for the node's own."""
        if self.origin and self.origin[0].rule != self.system.rule:
            p.note(self.origin[0].rule)
        return self.system.rule

    def predict(self, sends: list[Send]) -> Prediction:
        p = Prediction()
        key, key_value = list(self.key), list(self.key_value)
        if key_value:
            first = key_value[0]
            p.initial["geovalue_changed"] = (self.geo_want((first,), first, first, key_value),
                                             "initial")
            if not self.rotate_y_up:
                p.initial["value_changed"] = (self.local_want((first,), first, first), "initial")
        else:
            p.initial["geovalue_changed"] = (exact((0.0, 0.0, 0.0)), "initial")
            p.initial["value_changed"] = (exact((0.0, 0.0, 0.0)), "initial")
        by_tick: dict[int, list[Send]] = {}
        for s in sends:
            by_tick.setdefault(s.tick, []).append(s)
        for k in sorted(by_tick):
            fraction = None
            rekeyed = False
            for s in by_tick[k]:
                if s.field == "set_key":
                    key, rekeyed = list(s.value), True
                    p.store(k, "key", exact(key), "store")
                elif s.field == "set_keyValue":
                    key_value, rekeyed = list(s.value), True
                    p.store(k, "keyValue", exact(key_value, tol=1e-15), "store")
                else:
                    fraction = s.value
            if fraction is None:
                continue
            if rekeyed:
                p.emit(k, "geovalue_changed", ANY, "same-time", OPEN)
                p.emit(k, "value_changed", ANY, "same-time", OPEN)
            elif not key:
                p.emit(k, "geovalue_changed", ANY, "no-keys", NEVER)
                p.emit(k, "value_changed", ANY, "no-keys", NEVER)
            elif not self.counted(key, key_value):
                p.emit(k, "geovalue_changed", ANY, "uncounted", OPEN)
                p.emit(k, "value_changed", ANY, "uncounted", OPEN)
            else:
                want, rule = self.evaluate(key, key_value, fraction)
                a, b = self.pair_at(key, key_value, fraction)
                p.emit(k, "geovalue_changed", self.geo_want(want.values, a, b, key_value), rule)
                if self.rotate_y_up:
                    p.emit(k, "value_changed", ANY, "rotate-y-up", OPEN)
                else:
                    p.note(rule)
                    local_rule = self.local_rule(p)
                    p.emit(k, "value_changed", self.local_want(want.values, a, b), local_rule)
        return p


def geo_coordinate_want(system: GeoSystem, gcs: tuple, metres: float) -> Want:
    """Any of some geocentric points, given in `system` to within `metres`."""
    values = tuple(system.from_gc(gc) for gc in gcs)
    atol = (metres,) * 3
    if system.kind == "WM":             # its scale grows with latitude
        stretch = 1.0 / math.cos(math.radians(gc_to_gd(gcs[0])[0]))
        atol = (metres * stretch, metres * stretch, metres)
    elif system.kind == "GD":
        east = 1 if not system.longitude_first else 0
        degree = metres / 1.1e5
        spread = [degree, degree, metres]
        spread[east] /= math.cos(math.radians(values[0][1 - east]))
        atol = tuple(spread)
        # Whether a longitude is written in -180..180 or 0..360 is not stated.
        values = tuple(tuple(c + (turn if i == east else 0.0) for i, c in enumerate(value))
                       for value in values for turn in (0.0, 360.0, -360.0))
    return Want(values, atol=atol)


class GeoTouchSensor(TouchSensor):
    """25.3.9: a TouchSensor that also says where on Earth the hit point is."""

    node = "GeoTouchSensor"
    outputs = {**TouchSensor.outputs, "hitGeoCoord_changed": "SFVec3d"}
    hover_outputs = (*TouchSensor.hover_outputs, "hitGeoCoord_changed")
    covers = (*TouchSensor.covers, "hitGeoCoord_changed", "geoOrigin", "geoSystem")

    rules = {
        **TouchSensor.rules,
        "hit-gd": Rule(
            "25.2.4", "hitGeoCoord_changed in GD is latitude, longitude (or the reverse with "
            "\"longitude_first\") in degrees and the height above the ellipsoid in metres."),
        "hit-utm": Rule(
            "25.2.4", "hitGeoCoord_changed in UTM is northing, easting (or the reverse with "
            "\"easting_first\") in the zone and hemisphere geoSystem names, and the height."),
        "hit-gc": Rule(
            "25.2.5", "hitGeoCoord_changed in GC is the hit point plus the GeoOrigin's "
            "geocentric coordinate, in double precision."),
        "hit-wm": Rule(
            "25.2.4", "hitGeoCoord_changed in Web Mercator is the EPSG:3857 easting and northing "
            "and the height above the WGS84 ellipsoid.", "reading"),
        "hit-ellipsoid": Rule(
            "25.2.3", "hitGeoCoord_changed on another ellipsoid of Table 25.3 is found with that "
            "ellipsoid's shape and the same centre and axes (no datum shift).", "reading"),
    }

    def configure_sensor(self, rng: random.Random) -> None:
        # An ancestor Transform would move the Earth with the sensor, so the
        # only Transform is the one between the sensor and the Box.
        self.outer = ((0.0, 0.0, 0.0), (0.0, 0.0, 1.0, 0.0), (1.0, 1.0, 1.0))
        lat, lon = random_region(rng)
        self.system = random_system(rng, lat, lon)
        osys = random_system(rng, lat, lon)
        coords = osys.from_gd(lat, lon, rng.uniform(-50.0, 3000.0))
        self.origin = (osys, tuple(float(xm.fmt64(c)) for c in coords))

    def sensor_xml(self, name: str) -> str:
        osys, coords = self.origin
        return (f"<GeoTouchSensor DEF=\"{name}\" geoSystem='{self.system.attribute()}'"
                f"{self.enabled_attr()}><GeoOrigin containerField=\"geoOrigin\" "
                f"geoSystem='{osys.attribute()}' geoCoords=\"{encode('SFVec3d', coords)}\"/>"
                "</GeoTouchSensor>")

    def on_move(self, p, k, st, ray, hit):
        super().on_move(p, k, st, ray, hit)
        if not hit.over:
            return
        osys, coords = self.origin
        gc = xm.add(osys.to_gc(coords), point(self.geometry_to_sensor, hit.local))
        metres = 5e-5 + max(SERIES_ERROR[self.system.kind], SERIES_ERROR[osys.kind])
        want = geo_coordinate_want(self.system, (gc,), metres)
        rule = "hit-" + ("ellipsoid" if self.system.ellipsoid != "WE" else self.system.kind.lower())
        p.emit(k, "hitGeoCoord_changed", want, rule)


MODELS = [GeoPositionInterpolator, GeoTouchSensor]

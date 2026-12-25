"""Geospatial geometry and placement (ISO/IEC 19775-1 clause 25), read from the clause.

GeoCoordinate points (25.3.1) and GeoElevationGrid vertices (25.3.2) become
geocentric coordinates in double precision, less the GeoOrigin's, and are then
cast to single precision (25.2.5). GeoLocation (25.3.3) stands its children
upright at a coordinate, and GeoTransform (25.3.10) turns, scales and moves
children built in world coordinates about one. The conversions are those of
geospatial.py. Every case lies within 2.5 degrees of its UTM zone's central
meridian and between 75 degrees south and north.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass

from . import x3dmath as xm
from .framework import Rule, encode, exact
from .geometry import Check, Corner, MeshModel, MeshPrediction, Primitive, grid, random_unit
from .geometry3d_elevation_grid import GRID_RULES, ElevationGrid
from .geospatial import SERIES_ERROR, GeoSystem, gc_to_gd, random_region, random_system

FRAME_RULES = {
    "gd": Rule("25.2.4", "A GD coordinate is latitude, longitude (or the reverse with "
               "\"longitude_first\") in degrees and the height above the ellipsoid."),
    "utm": Rule("25.2.4", "A UTM coordinate is northing, easting (or the reverse with "
                "\"easting_first\") in the zone and hemisphere geoSystem names, and the height."),
    "gc": Rule("25.2.4", "A GC coordinate is the geocentric position in metres."),
    "wm": Rule("25.2.4", "A Web Mercator coordinate is the spherical (pseudo-)Mercator of "
               "EPSG:3857 on the WGS84 semi-major axis; its elevation is above the WGS84 "
               "ellipsoid.", "reading"),
    "ellipsoid": Rule("25.2.3", "A coordinate on another ellipsoid of Table 25.3 converts with "
                      "that ellipsoid's shape and the same centre and axes (no datum shift).",
                      "reading"),
    "origin": Rule("25.2.5", "With a GeoOrigin a position is the geocentric coordinate less the "
                   "origin's geocentric coordinate."),
    "no-origin": Rule("25.2.2", "Without a GeoOrigin a position is the geocentric coordinate, in "
                      "single precision."),
}


def frame_rule(system: GeoSystem) -> str:
    return "ellipsoid" if system.ellipsoid != "WE" else system.kind.lower()


@dataclass
class Place:
    """A region of the Earth, the node's geoSystem there and an optional GeoOrigin."""

    lat: float
    lon: float
    system: GeoSystem
    origin: tuple[GeoSystem, tuple] | None

    @classmethod
    def draw(cls, rng: random.Random, origin_share: float = 1.0) -> Place:
        lat, lon = random_region(rng)
        system = random_system(rng, lat, lon)
        origin = None
        if rng.random() < origin_share:
            osys = random_system(rng, lat, lon)
            coords = osys.from_gd(lat + rng.uniform(-0.02, 0.02), lon + rng.uniform(-0.02, 0.02),
                                  rng.uniform(-50.0, 500.0))
            origin = osys, tuple(float(xm.fmt64(c)) for c in coords)
        return cls(lat, lon, system, origin)

    def coordinate(self, rng: random.Random, spread: float = 0.02) -> tuple:
        """A coordinate of the node's frame within `spread` degrees of the region's centre."""
        value = self.system.from_gd(self.lat + rng.uniform(-spread, spread),
                                    self.lon + rng.uniform(-spread, spread),
                                    rng.uniform(-100.0, 3000.0))
        return tuple(float(xm.fmt64(c)) for c in value)

    def local(self, coordinate: tuple) -> tuple:
        """25.2.5, before the cast to single precision."""
        gc = self.system.to_gc(coordinate)
        if self.origin:
            osys, coords = self.origin
            gc = xm.sub(gc, osys.to_gc(coords))
        return gc

    def tangent(self, coordinate: tuple) -> tuple[tuple, tuple, tuple]:
        """The unit vectors east, up and south at a coordinate, up being the
        normal of the frame's ellipsoid."""
        lat, lon, _ = gc_to_gd(self.system.to_gc(coordinate), self.system.ellipsoid)
        phi, lam = math.radians(lat), math.radians(lon)
        east = (-math.sin(lam), math.cos(lam), 0.0)
        up = (math.cos(phi) * math.cos(lam), math.cos(phi) * math.sin(lam), math.sin(phi))
        south = (math.sin(phi) * math.cos(lam), math.sin(phi) * math.sin(lam), -math.cos(phi))
        return east, up, south

    def height(self, gc: tuple) -> float:
        """The height above the frame's ellipsoid of a geocentric point."""
        return gc_to_gd(gc, self.system.ellipsoid)[2]

    def error(self) -> float:
        """Metres a position may differ by: the UTM series and the cast to single precision."""
        used = [self.system] + ([self.origin[0]] if self.origin else [])
        return max(SERIES_ERROR[s.kind] for s in used) + (4e-3 if self.origin else 0.6)

    def rules(self) -> tuple[str, ...]:
        """The rules a local coordinate rests on."""
        if not self.origin:
            return frame_rule(self.system), "no-origin"
        return tuple(dict.fromkeys(
            (frame_rule(self.system), "origin", frame_rule(self.origin[0]))))

    def attribute(self) -> str:
        return f"geoSystem='{self.system.attribute()}'"

    def origin_xml(self) -> str:
        if not self.origin:
            return ""
        osys, coords = self.origin
        return (f"<GeoOrigin containerField=\"geoOrigin\" geoSystem='{osys.attribute()}' "
                f'geoCoords="{encode("SFVec3d", coords)}"/>')


ORIGIN_FIELDS = {"GeoOrigin": ("geoCoords", "geoSystem")}


class GeoCoordinatePoints(MeshModel):
    """A PointSet on a GeoCoordinate."""

    node = "GeoCoordinate"
    covers = ("point", "geoSystem", "geoOrigin")
    also_covers = ORIGIN_FIELDS
    texture = False
    rules = {
        "points": Rule("25.3.1", "Each coordinate of point is one vertex, in the order given, "
                       "transformed into the geocentric representation."),
        **FRAME_RULES,
    }

    def configure(self, rng: random.Random) -> None:
        self.place = Place.draw(rng, 0.85)
        self.position_tol = self.place.error()
        self.points = [self.place.coordinate(rng) for _ in range(rng.randint(1, 6))]

    def geometry_xml(self) -> str:
        return (f'<PointSet><GeoCoordinate {self.place.attribute()} '
                f'point="{encode("MFVec3d", self.points)}">{self.place.origin_xml()}'
                '</GeoCoordinate></PointSet>')

    def predict(self) -> MeshPrediction:
        local = [self.place.local(q) for q in self.points]
        return MeshPrediction(
            topology="POINTS", extra_rule="points",
            primitives=[Primitive([Corner(q)], "points", also=self.place.rules())
                        for q in local])


class GeoElevationGrid(ElevationGrid):
    """25.3.2: the grid of 13.3.4 laid out in a spatial reference frame.

    Its rows run south to north, where ElevationGrid's run along +Z, so the
    vertex order that faces up is the reverse of ElevationGrid's.
    """

    node = "GeoElevationGrid"
    covers = (*ElevationGrid.covers, "yScale", "geoGridOrigin", "geoSystem", "geoOrigin")
    also_covers = ORIGIN_FIELDS
    rules = {
        **GRID_RULES,
        "triangles": Rule(
            "25.3.2", "Vertex [i,j] stands i xSpacing east and j zSpacing north of "
            "geoGridOrigin at elevation height[i + j xDimension] yScale; each quadrilateral is "
            "two triangles split along the seam from vertex [i,j] to the opposite one, as "
            "13.3.4 does."),
        "faces-up": Rule(
            "25.3.2", "With ccw TRUE the front faces up, away from the Earth, and with ccw FALSE "
            "down, as an ElevationGrid's faces +Y and -Y.", "reading"),
        "normal-vertex": Rule(
            "25.3.2", "With normalPerVertex TRUE a Normal node's vector i + j xDimension goes to "
            "vertex [i,j]; as an ElevationGrid's, it has +Y up, here with +X east and -Z "
            "north at the vertex (finding GEOGRID-NORMAL-FRAME).", "reading"),
        "normal-quad": Rule(
            "25.3.2", "With normalPerVertex FALSE a Normal node's vector i + j (xDimension-1) "
            "goes to quadrilateral [i,j], with +Y up, +X east and -Z north at its initial "
            "vertex (finding GEOGRID-NORMAL-FRAME).", "reading"),
        "wm-spacing": Rule(
            "25.3.2", "In Web Mercator the spacings are metres of the projection's x (east) and "
            "y (north), as they are eastings and northings in UTM.", "reading"),
        "undefined": Rule(
            "13.3.4", "Fewer heights than xDimension x zDimension, too few colours, normals or "
            "texture coordinates, an authored normal facing against ccw, and a vertex where "
            "creaseAngle does not split the faces cleanly leave the result undefined.", "open"),
        **FRAME_RULES,
    }

    def configure(self, rng: random.Random) -> None:
        self.place = Place.draw(rng, 0.9)
        while self.place.system.kind == "GC":        # the clause gives no spacing there
            self.place = Place.draw(rng, 0.9)
        self.corner = (*self.place.coordinate(rng, 0.01)[:2], 0.0)
        super().configure(rng)
        self.place_spacings(rng)
        self.heights = [h * 16.0 for h in self.heights]       # -96 to 96 m
        self.y_scale = rng.choice([1.0, 1.0, 1.0, 0.0, 0.5, 2.0])
        self.position_tol = self.place.error()
        # A normal turns by at most the position error over the shortest edge.
        self.normal_tol = 1e-4 if self.place.origin else 2e-2
        self.position_rules = ("faces-up", *self.place.rules(),
                               *(("wm-spacing",) if self.place.system.kind == "WM" else ()))

    def place_spacings(self, rng: random.Random) -> None:
        if self.place.system.kind == "GD":
            self.x_spacing = rng.choice([0.004, 0.0075, 0.01])
            self.z_spacing = rng.choice([0.002, 0.0035, 0.005])
        else:
            self.x_spacing = rng.choice([250.0, 400.0, 512.5])
            self.z_spacing = rng.choice([250.0, 300.0, 512.5])

    def size_attrs(self) -> str:
        scale = "" if self.y_scale == 1.0 else f' yScale="{self.y_scale!r}"'
        return (f'{super().size_attrs()}{scale} {self.place.attribute()} '
                f'geoGridOrigin="{encode("SFVec3d", self.corner)}"')

    def extra_xml(self) -> str:
        return self.place.origin_xml()

    def upward(self, ids: list[int]) -> list[int]:
        return list(reversed(ids))

    def placed_normal(self, vector: tuple, vertex: int) -> tuple:
        axes = self.place.tangent(self.coordinate_at(vertex))
        return tuple(sum(v * axis[r] for v, axis in zip(vector, axes)) for r in range(3))

    def coordinate_at(self, vertex: int) -> tuple:
        system = self.place.system
        first_east = system.longitude_first or system.easting_first or system.kind == "WM"
        i, j = vertex % self.x_dim, vertex // self.x_dim
        steps = (i * self.x_spacing, j * self.z_spacing)
        a, b = steps if first_east else reversed(steps)
        x, y, _ = self.corner
        return x + a, y + b, self.heights[vertex] * self.y_scale

    def point(self, i: int, j: int) -> tuple:
        return self.place.local(self.coordinate_at(i + j * self.x_dim))


def world_point(q: tuple):
    """A Check pick: where the item's world matrix (column-major) puts q."""
    def pick(item: dict):
        m = item["world"]
        return tuple(m[r] * q[0] + m[4 + r] * q[1] + m[8 + r] * q[2] + m[12 + r]
                     for r in range(3))
    return pick


def moved(name: str, q: tuple, to: tuple, atol: float, rule: str) -> Check:
    return Check(name, "SFVec3f", exact(to, atol=atol), rule, world_point(q))


class GeoLocationPlacement(MeshModel):
    """A Shape inside a GeoLocation."""

    node = "GeoLocation"
    covers = ("geoCoords", "geoSystem", "geoOrigin", "children")
    also_covers = ORIGIN_FIELDS
    texture = False
    rules = {
        "located": Rule("25.3.3", "The children's origin is at geoCoords, less the GeoOrigin's "
                        "geocentric coordinate."),
        "east": Rule("25.3.3", "The children's +X points east, one unit being one metre."),
        "up": Rule("25.3.3", "The children's +Y points up, along the normal of the ellipsoid's "
                   "tangent plane."),
        "north": Rule("25.3.3", "The children's -Z points to the north pole along the ground."),
        **{r: rule for r, rule in FRAME_RULES.items() if r not in ("origin", "no-origin")},
    }

    def configure(self, rng: random.Random) -> None:
        self.place = Place.draw(rng)
        self.coords = self.place.coordinate(rng)

    def geometry_xml(self) -> str:
        return "<Box/>"

    def xml(self, name: str) -> str:
        return (f'<GeoLocation {self.place.attribute()} '
                f'geoCoords="{encode("SFVec3d", self.coords)}">{self.place.origin_xml()}'
                f'{super().xml(name)}</GeoLocation>')

    def predict(self) -> MeshPrediction:
        at, tol = self.place.local(self.coords), self.place.error()
        east, up, south = self.place.tangent(self.coords)
        checks = [moved("position", (0, 0, 0), at, tol, "located")]
        checks += [moved(f"position ({frame_rule(s)})", (0, 0, 0), at, tol, frame_rule(s))
                   for s in {self.place.system, self.place.origin[0]}]

        def axis(column: int):
            return lambda item: tuple(item["world"][4 * column:4 * column + 3])
        checks += [Check(f"{rule} axis", "SFVec3f", exact(v, tol=1e-6), rule, axis(c))
                   for c, (rule, v) in enumerate((("east", east), ("up", up), ("north", south)))]
        return MeshPrediction(checks_only=True, checks=checks)


class Placement:
    """The fields of 10.4.4 Transform: T C R SR S -SR -C, C the centre."""

    def __init__(self, rng: random.Random):
        def angle():
            return xm.f32(rng.uniform(-3.0, 3.0))
        self.rotation = (*random_unit(rng), angle()) if rng.random() < 0.8 else None
        self.scale = tuple(rng.choice([0.5, 1.0, 1.5, 2.0]) for _ in range(3)) \
            if rng.random() < 0.7 else None
        self.scale_orientation = (*random_unit(rng), angle()) \
            if self.scale and rng.random() < 0.6 else None
        self.translation = tuple(grid(rng, -40, 40, 4) for _ in range(3)) \
            if rng.random() < 0.8 else None

    def attrs(self) -> str:
        fields = (("rotation", "SFRotation", self.rotation), ("scale", "SFVec3f", self.scale),
                  ("scaleOrientation", "SFRotation", self.scale_orientation),
                  ("translation", "SFVec3f", self.translation))
        return "".join(f' {name}="{encode(ftype, v)}"' for name, ftype, v in fields
                       if v is not None)

    def about(self, offset: tuple) -> tuple:
        """Where a point `offset` from the centre goes, measured from the centre."""
        still = (0.0, 0.0, 1.0, 0.0)
        lean = xm.quat(self.scale_orientation or still)
        q = xm.rotate(xm.quat_conj(lean), offset)
        q = tuple(a * b for a, b in zip(q, self.scale or (1.0, 1.0, 1.0)))
        q = xm.rotate(xm.quat(self.rotation or still), xm.rotate(lean, q))
        return xm.add(q, self.translation or (0.0, 0.0, 0.0))


# Points watched, from the centre in the transform's own axes.
OFFSETS = ((0.0, 0.0, 0.0), (10.0, 0.0, 0.0), (0.0, 10.0, 0.0), (0.0, 0.0, 10.0))


class GeoTransformPlacement(MeshModel):
    """A Shape inside a GeoTransform."""

    node = "GeoTransform"
    covers = ("geoCenter", "geoSystem", "geoOrigin", "rotation", "scale", "scaleOrientation",
              "translation", "children")
    also_covers = ORIGIN_FIELDS
    texture = False
    rules = {
        "centre": Rule("25.3.10", "The transform works about geoCenter: the point there moves "
                       "only by translation."),
        "tangent": Rule("25.3.10", "rotation, scale, scaleOrientation and translation act as "
                        "10.4.4 states, in axes whose X-Z plane is tangent to the ellipsoid at "
                        "geoCenter with +X east and +Y up, on children in world coordinates.",
                        "reading"),
        **{r: rule for r, rule in FRAME_RULES.items() if r not in ("origin", "no-origin")},
    }

    def configure(self, rng: random.Random) -> None:
        self.place = Place.draw(rng)
        self.coords = self.place.coordinate(rng)
        self.placement = Placement(rng)

    def geometry_xml(self) -> str:
        return "<Box/>"

    def xml(self, name: str) -> str:
        return (f'<GeoTransform {self.place.attribute()} '
                f'geoCenter="{encode("SFVec3d", self.coords)}"{self.placement.attrs()}>'
                f'{self.place.origin_xml()}{super().xml(name)}</GeoTransform>')

    def predict(self) -> MeshPrediction:
        centre = self.place.local(self.coords)
        axes = self.place.tangent(self.coords)

        def world(offset):
            q = centre
            for amount, axis in zip(offset, axes):
                q = xm.add(q, xm.scale(axis, amount))
            return q
        # The matrix acts on coordinates kilometres from the origin.
        tol = 2.0 * self.place.error() + 1e-6 * xm.norm(centre)
        checks = []
        for offset in OFFSETS:
            to = world(self.placement.about(offset))
            rules = ("tangent",) if any(offset) else \
                ("centre", *sorted({frame_rule(self.place.system),
                                    frame_rule(self.place.origin[0])}))
            checks += [moved(f"centre + {offset} ({rule})", world(offset), to, tol, rule)
                       for rule in rules]
        return MeshPrediction(checks_only=True, checks=checks)


MODELS = [GeoCoordinatePoints, GeoElevationGrid, GeoLocationPlacement, GeoTransformPlacement]

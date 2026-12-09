"""Ray intersections and fragment colours for the Geometry3D curved primitives."""

from __future__ import annotations

import math
from dataclasses import dataclass
from functools import lru_cache

from . import x3dmath as xm
from .framework import Rule
from .lighting import g, text, turn
from .pixels import SIZE, PixelModel
from .texturing import Properties, Texture

SPAN = 4.0
LIGHT = xm.normalize((0.25, 0.375, 1.0))
BACKGROUND = (0.0625, 0.125, 0.25)
AMBIENT = 0.5
TEXELS = (
    (255, 60, 90), (110, 250, 80), (100, 110, 255), (245, 205, 50),
    (100, 210, 240), (230, 90, 250), (50, 245, 190), (255, 160, 90),
    (245, 215, 190), (60, 160, 255), (255, 90, 35), (140, 250, 70),
    (210, 235, 55), (255, 120, 160), (145, 85, 255), (70, 210, 125),
)
TEXTURE = Texture(
    4, 4, 3, TEXELS, properties=Properties(
        minification="NEAREST_PIXEL", magnification="NEAREST_PIXEL",
        given=frozenset({"minificationFilter", "magnificationFilter"}),
    ),
)


@dataclass(frozen=True)
class Hit:
    part: str
    point: tuple[float, float, float]
    normal: tuple[float, float, float]


def roots(a: float, b: float, c: float) -> tuple[float, ...]:
    """Solve a d² + 2 b d + c = 0 for the ray parameter d."""
    if abs(a) < 1e-12:
        return () if abs(b) < 1e-12 else (-c / (2 * b),)
    discriminant = b * b - a * c
    if discriminant < 0:
        return ()
    q = -(b + math.copysign(math.sqrt(discriminant), b))
    return ((-b / a,) if q == 0 else (q / a, c / q))


def texel(s: float, t: float) -> tuple[int, int]:
    return min(3, max(0, math.floor(4 * s))), min(3, max(0, math.floor(4 * t)))


class Curved(PixelModel):
    """One convex surface viewed orthographically from outside."""

    node: str
    radius_field = "radius"
    parts: tuple[str, ...]
    clause: str

    def configure(self, rng):
        self.radius = g(rng, 0.875, 1.375)
        self.height = g(rng, 1.5, 2.375)
        # Rotate around Y to expose the back seam. Tilt around X to expose
        # a cap, a side and cap together, or part of a pole.
        self.spin = (0, 1, 0, xm.f32(rng.choice([0, 0.75, 2.8, math.pi, -2.8])))
        self.tilt = (1, 0, 0, xm.f32(rng.choice([-1.5, -0.625, 0, 0.625, 1.5])))
        self.enabled = {part for part in self.parts if rng.random() < 0.8}
        if self.node == "Sphere":
            self.enabled = {"side"}
        self.textured = rng.random() < 0.75
        # A low directional term keeps the analytic surface approximation
        # within the rounding budget. The ambient term gives the texture a
        # separate, stronger signal even where the curved surface faces away.
        lo, hi = {
            "Cone": (0.0234375, 0.03125),
            "Sphere": (0.03125, 0.046875),
            "Cylinder": (0.046875, 0.0625),
        }[self.node]
        self.intensity = g(rng, lo, hi, 128 if self.node == "Cone" else 64)

    def local_ray(self, x, y):
        # Raster coordinates are top-down. The viewpoint's near direction is -Z.
        world = (SPAN * ((x + 0.5) / SIZE - 0.5),
                 SPAN * (0.5 - (y + 0.5) / SIZE), 6.0)

        def local(v):
            return turn(self.spin, turn(self.tilt, v, inverse=True), inverse=True)

        return local(world), local((0, 0, -1))

    def scene(self):
        attrs = [f'{self.radius_field}="{xm.fmt32(self.radius)}"']
        if self.node != "Sphere":
            attrs += [f'height="{xm.fmt32(self.height)}"']
            attrs += [f'{part}="{str(part in self.enabled).lower()}"' for part in self.parts]
        return (
            '<X3D profile="Full" version="4.0"><Scene>'
            '<OrthoViewpoint position="0 0 6" fieldOfView="-2 -2 2 2"/>'
            '<NavigationInfo headlight="false"/>'
            f'<Background skyColor="{text(BACKGROUND)}"/>'
            f'<DirectionalLight global="true" direction="{text(xm.scale(LIGHT, -1))}" '
            f'intensity="{xm.fmt32(self.intensity)}" ambientIntensity="{AMBIENT}"/>'
            f'<Transform rotation="{text(self.tilt)}"><Transform rotation="{text(self.spin)}">'
            '<Shape><Appearance><Material diffuseColor="1 1 1" ambientIntensity="1"/>'
            f'{TEXTURE.element("texture") if self.textured else ""}</Appearance>'
            f'<{self.node} {" ".join(attrs)}/></Shape></Transform></Transform>'
            '</Scene></X3D>'
        )

    def pixels(self):
        return [(x, y) for y in range(9, SIZE - 8, 4) for x in range(9, SIZE - 8, 4)]

    def intersect(self, origin, direction, broken=None):
        """Nearest outward-facing point of an enabled part along the ray."""
        x, y, z = origin
        dx, dy, dz = direction
        half = self.height / 2
        slope = self.radius / self.height if self.node == "Cone" else 0.0
        candidates = []

        if "side" in self.enabled or broken == "side":
            if self.node == "Sphere":
                distances = roots(xm.dot(direction, direction), xm.dot(origin, direction),
                                  xm.dot(origin, origin) - self.radius ** 2)
            else:
                width = slope * (half - y) if slope else self.radius
                dw = -slope * dy
                distances = roots(dx * dx + dz * dz - dw * dw,
                                  x * dx + z * dz - width * dw, x * x + z * z - width * width)
            for distance in distances:
                point = xm.add(origin, xm.scale(direction, distance))
                if self.node == "Sphere":
                    normal = xm.normalize(point)
                else:
                    if not -half < point[1] < half:
                        continue
                    normal = xm.normalize((point[0], slope * math.hypot(point[0], point[2]), point[2]))
                if distance > 0 and xm.dot(normal, direction) < 0:
                    candidates.append((distance, Hit("side", point, normal)))

        for part, sign in (("top", 1), ("bottom", -1)):
            if part not in self.parts or (part not in self.enabled and broken != part) or sign * dy >= 0:
                continue
            distance = (sign * half - y) / dy
            point = xm.add(origin, xm.scale(direction, distance))
            if distance > 0 and math.hypot(point[0], point[2]) < self.radius:
                candidates.append((distance, Hit(part, point, (0, sign, 0))))

        return min(candidates, key=lambda item: item[0])[1] if candidates else None

    def coordinates(self, hit, broken=None):
        x, y, z = hit.point
        if hit.part == "side":
            s = (math.atan2(-x, -z) / math.tau) % 1.0
            if broken == "wrap":
                s = (s + 0.5) % 1.0
            if broken == "wrap-direction":
                s = (-s) % 1.0
            if self.node == "Sphere":
                t = math.asin(max(-1, min(1, y / self.radius))) / math.pi + 0.5
                if broken == "latitude":
                    t = (1 + y / self.radius) / 2
            else:
                t = y / self.height + 0.5
                if broken == "height-texture":
                    t = 1 - t
        else:
            s = (1 + x / self.radius) / 2
            t = (1 + (-z if hit.part == "top" else z) / self.radius) / 2
            if broken == "cap-orientation":
                t = 1 - t
        return s, t

    def unstable(self, x, y, hit):
        """Skip edges and texel transitions where tessellation affects coverage."""
        for dx, dy in ((-0.75, -0.75), (-0.75, 0), (-0.75, 0.75),
                       (0, -0.75), (0, 0.75),
                       (0.75, -0.75), (0.75, 0), (0.75, 0.75)):
            neighbour = self.intersect(*self.local_ray(x + dx, y + dy))
            if hit is None:
                if neighbour is not None:
                    return True
            elif neighbour is None or hit.part != neighbour.part:
                return True
            elif self.textured and texel(*self.coordinates(hit)) != texel(*self.coordinates(neighbour)):
                return True
        if hit is None and self.node != "Sphere":
            # A ray entering through an omitted cap can graze the inside of
            # the ideal side without crossing it. The inscribed tessellation
            # can cross that ray close to the rim, so leave the colour open.
            origin, direction = self.local_ray(x, y)
            if direction[1] != 0:
                for y_rim, radius in ((-self.height / 2, self.radius),
                                      (self.height / 2, self.radius if self.node == "Cylinder" else 0)):
                    depth = (y_rim - origin[1]) / direction[1]
                    px, _, pz = xm.add(origin, xm.scale(direction, depth))
                    if depth > 0 and abs(math.hypot(px, pz) - radius) < SPAN / SIZE:
                        return True
        if hit is not None and hit.part == "side":
            # The seam converges to a singular point at the poles and apex.
            radial = math.hypot(hit.point[0], hit.point[2])
            if radial < 0.25 * self.radius:
                return True
            direction = self.local_ray(x, y)[1]
            if xm.dot(hit.normal, direction) > -0.35:
                return True
        if hit is not None and self.textured:
            s, t = self.coordinates(hit)
            return min(abs(c * 4 - round(c * 4)) for c in (s, t)) < 0.08
        return False

    @lru_cache(maxsize=4096)
    def sample(self, x, y):
        # The harness evaluates the same ray again for every falsification.
        ray = self.local_ray(x, y)
        hit = self.intersect(*ray)
        return ray, hit, self.unstable(x, y, hit)

    def colour(self, x, y, broken=None):
        ray, nominal, unstable = self.sample(x, y)
        if unstable:
            return None
        hit = nominal if broken not in self.parts else self.intersect(*ray, broken)
        if hit is None:
            return BACKGROUND

        normal = hit.normal
        if broken == "smooth-normal" and hit.part == "side":
            normal = (0, 0, 1)
        if broken == "cap-normal" and hit.part != "side":
            normal = (0, 0, 1)
        normal = turn(self.tilt, turn(self.spin, normal))
        diffuse = self.intensity * max(0.0, xm.dot(normal, LIGHT))
        if broken == "diffuse-dot":
            diffuse = self.intensity
        if self.textured:
            i, j = texel(*self.coordinates(hit, broken))
            return xm.scale(TEXELS[4 * j + i], (AMBIENT + diffuse) / 255)
        return (AMBIENT + diffuse,) * 3


def primitive_rules(clause, caps=()):
    rules = {
        "smooth-normal": Rule(clause, "The curved side is lit with the normal of its analytic surface.", "reading"),
        "diffuse-dot": Rule("17.2.2.5", "Diffuse light uses the nonnegative dot product of the normal and light direction."),
        "wrap": Rule(clause, "The side's texture begins at the seam on the negative Z axis."),
        "wrap-direction": Rule(clause, "The texture advances counterclockwise around the side when seen from above."),
    }
    if caps:
        for part in ("side", *caps):
            rules[part] = Rule(clause, f"The {part} is omitted when its field is false.")
        rules["height-texture"] = Rule(clause, "The side's T coordinate increases linearly from base to top.", "reading")
        rules["cap-orientation"] = Rule(clause, "The cap has its texture upright when tilted towards the specified Z direction.")
        rules["cap-normal"] = Rule(clause, "The cap has a flat normal facing out along the Y axis.")
    else:
        rules["latitude"] = Rule(clause, "The sphere's T coordinate increases linearly with latitude.", "reading")
    return rules


class SpherePixels(Curved):
    node = "Sphere"
    parts = ("side",)
    clause = "13.3.7"
    covers = {"Sphere": ("radius",)}
    rules = primitive_rules(clause)


class CylinderPixels(Curved):
    node = "Cylinder"
    parts = ("side", "top", "bottom")
    clause = "13.3.3"
    covers = {"Cylinder": ("radius", "height", "side", "top", "bottom")}
    rules = primitive_rules(clause, ("top", "bottom"))


class ConePixels(Curved):
    node = "Cone"
    parts = ("side", "bottom")
    radius_field = "bottomRadius"
    clause = "13.3.2"
    covers = {"Cone": ("bottomRadius", "height", "side", "bottom")}
    rules = primitive_rules(clause, ("bottom",))


class CreasePixels(PixelModel):
    """Two equal quads meeting along the Y axis in an IndexedFaceSet."""

    covers = {"IndexedFaceSet": ("creaseAngle",)}
    rules = {
        "sharp": Rule("11.2.3", "The edge between the two faces is sharp below the crease threshold."),
        "smooth": Rule("11.2.3", "When the crease is smoothed, equal faces contribute equally to the shared normal.",
                       "reading"),
    }

    def configure(self, rng):
        self.rise = g(rng, 0.5, 0.875)
        self.crease = rng.choice((0.0, 2.0))

    def scene(self):
        points = (-1, -1, -self.rise, 0, -1, 0, 1, -1, -self.rise,
                  -1, 1, -self.rise, 0, 1, 0, 1, 1, -self.rise)
        return (
            '<X3D profile="Full" version="4.0"><Scene>'
            '<OrthoViewpoint position="0 0 6" fieldOfView="-2 -2 2 2"/>'
            '<NavigationInfo headlight="false"/>'
            f'<DirectionalLight direction="{text(xm.scale(LIGHT, -1))}"/>'
            '<Shape><Appearance><Material diffuseColor="1 1 1" ambientIntensity="0"/></Appearance>'
            f'<IndexedFaceSet creaseAngle="{self.crease}" coordIndex="0 1 4 3 -1 1 2 5 4 -1">'
            f'<Coordinate point="{text(points)}"/></IndexedFaceSet></Shape></Scene></X3D>'
        )

    def pixels(self):
        return [(x, y) for x in (18, 24, 29, 34, 39, 45) for y in (25, 38)]

    def colour(self, x, y, broken=None):
        world_x = SPAN * ((x + 0.5) / SIZE - 0.5)
        face_normal = xm.normalize((math.copysign(self.rise, world_x), 0, 1))
        smooth = self.crease > 2 * math.atan(self.rise)
        if (smooth and broken == "smooth") or (not smooth and broken == "sharp"):
            smooth = not smooth
        if smooth:
            # The shared normal is +Z by symmetry. Normals interpolate
            # linearly along each face before evaluating per-pixel lighting.
            distance = abs(world_x)
            normal = xm.normalize(xm.add(xm.scale(face_normal, distance),
                                        (0, 0, 1 - distance)))
        else:
            normal = face_normal
        return (max(0, xm.dot(normal, LIGHT)),) * 3


MODELS = [SpherePixels, CylinderPixels, ConePixels, CreasePixels]

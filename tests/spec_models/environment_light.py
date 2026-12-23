"""EnvironmentLight (ISO/IEC 19775-1 4.1 draft 17.4.2), read from the clause.

Nine tilted squares in two groups face a Viewpoint of any orientation, under
one or two EnvironmentLights at the scene root or in one of the groups. The
diffuse part comes from diffuseCoefficients, from a ComposedCubeMapTexture of
small PixelTextures, or from both; the specular part from a cube of six colours.

The draft gives no lighting equation. It points at the glTF irradiance
coefficients and at Ramamoorthi and Hanrahan, "An Efficient Representation for
Irradiance Environment Maps", whose equations 1 to 11 the model uses. Every rule
about the size of a term is therefore a reading.
"""

from __future__ import annotations

import copy
import functools
import math
import random
from dataclasses import dataclass, replace

from . import x3dmath as xm
from .framework import Rule
from .lighting import Frame, colour, g, random_frame, text, turn, unit
from .pbr import decode_srgb, encode_srgb
from .pixels import SIZE, PixelModel

DISTANCE = 10.0                 # viewpoint to the plane of the squares' centres
SPACING = 2.0
HALF_VIEW = 3.0                 # half the height of the view at that plane
FACES = ("front", "back", "left", "right", "top", "bottom")
# Of each face (34.2.1): outwards, and the image's right and up seen from the centre.
AXES = {
    "front": ((0, 0, -1), (1, 0, 0), (0, 1, 0)), "back": ((0, 0, 1), (-1, 0, 0), (0, 1, 0)),
    "left": ((-1, 0, 0), (0, 0, -1), (0, 1, 0)), "right": ((1, 0, 0), (0, 0, 1), (0, 1, 0)),
    "top": ((0, 1, 0), (1, 0, 0), (0, 0, 1)), "bottom": ((0, -1, 0), (1, 0, 0), (0, 0, -1)),
}
COSINE = (1.0, *[2 / 3] * 3, *[1 / 4] * 5)      # the paper's A_l / pi for l = 0, 1, 2
FINE = 24                       # integration points along a face


def harmonics(d) -> tuple[float, ...]:
    """The real spherical harmonics to l = 2, m rising within each l (equation 3)."""
    x, y, z = d
    return (0.282095, 0.488603 * y, 0.488603 * z, 0.488603 * x, 1.092548 * x * y,
            1.092548 * y * z, 0.315392 * (3 * z * z - 1), 1.092548 * x * z,
            0.546274 * (x * x - y * y))


@functools.lru_cache(maxsize=4096)
def cube_coefficients(cube, broken: str | None = None):
    """Irradiance / pi coefficients of six square images of constant-colour pixels."""
    sums = [[0.0] * 3 for _ in range(9)]
    for face, image in zip(FACES, cube):
        if broken == "cube-orientation":
            face = {"left": "right", "right": "left"}.get(face, face)
        n = math.isqrt(len(image))
        fine = n if broken == "cube-solid-angle" else FINE
        forward, right, up = AXES[face]
        for i in range(fine):
            for j in range(fine):
                u, v = 2 * (i + 0.5) / fine - 1, 2 * (j + 0.5) / fine - 1
                direction = tuple(f + u * r + v * t for f, r, t in zip(forward, right, up))
                length = xm.norm(direction)
                weight = 4 / fine ** 2 / length ** 3
                pixel = image[j * n // fine * n + i * n // fine]
                light = [b / 255 if broken == "cube-decode" else decode_srgb(b / 255) for b in pixel]
                for k, y in enumerate(harmonics(xm.scale(direction, 1 / length))):
                    band = 1 if broken == "cosine" else COSINE[k]
                    for c in range(3):
                        sums[k][c] += light[c] * y * weight * band
    return tuple(tuple(s) for s in sums)


@dataclass(frozen=True)
class Environment:
    place: str                              # root, or the group A or B
    frame: Frame
    rotation: tuple
    color: tuple
    intensity: float
    ambient: float
    on: bool
    is_global: bool
    coefficients: tuple | None              # nine RGB coefficients of irradiance
    cube: tuple | None                      # six images, each a tuple of RGB pixels
    specular: tuple | None                  # six RGB colours

    def element(self) -> str:
        def cube(images, field):
            faces = "".join(
                f'<PixelTexture containerField="{face}Texture" image="{math.isqrt(len(image))} '
                f'{math.isqrt(len(image))} 3 {" ".join("0x%02X%02X%02X" % p for p in image)}"/>'
                for face, image in zip(FACES, images))
            return f'<ComposedCubeMapTexture containerField="{field}">{faces}</ComposedCubeMapTexture>'

        flags = f'on="{str(self.on).lower()}" global="{str(self.is_global).lower()}"'
        listed = ("" if self.coefficients is None else
                  f' diffuseCoefficients="{" ".join(text(c) for c in self.coefficients)}"')
        body = (f'<EnvironmentLight {flags} color="{text(self.color)}" '
                f'intensity="{xm.fmt32(self.intensity)}" ambientIntensity="{xm.fmt32(self.ambient)}" '
                f'rotation="{text(self.rotation)}"{listed}>'
                + (cube(self.cube, "diffuseTexture") if self.cube else "")
                + (cube([(c,) for c in self.specular], "specularTexture") if self.specular else "")
                + "</EnvironmentLight>")
        return body if self.frame.trivial else f"{self.frame.open_tag()}{body}</Transform>"

    def reaches(self, group: str, broken) -> bool:
        # A light in a Transform of its own has no shape beside it to light.
        beside = self.frame.trivial and self.place in ("root", group)
        if not self.on and broken != "on":
            return False
        return self.is_global or beside or broken == "scope"

    def local(self, d, broken):
        """A world direction in the environment's own frame."""
        if broken != "ancestor-rotation":
            d = turn(self.frame.rotation, d, inverse=True)
        return d if broken == "rotation" else turn(self.rotation, d, inverse=True)

    def irradiance(self, d, broken):
        """Irradiance / pi of a surface that faces world direction d."""
        d = self.local(d, broken)
        listed = self.coefficients
        if self.cube and (listed is None or broken == "override"):
            table = cube_coefficients(
                self.cube, broken if broken in ("cube-orientation", "cube-solid-angle", "cube-decode",
                                                "cosine") else None)
        elif listed is None:
            return (0.0, 0.0, 0.0)
        else:
            table = [xm.scale(c, 1 if broken == "per-pi" else 1 / math.pi) for c in listed]
        y = harmonics((d[1], d[0], d[2]) if broken == "basis" else d)
        out = tuple(sum(t[c] * w for t, w in zip(table, y)) for c in range(3))
        return out if broken == "negative" else tuple(max(0.0, c) for c in out)

    def mirrored(self, d, broken):
        """The specular cube's colour along a world direction; None near a face's edge."""
        d = self.local(d, broken)
        size = sorted(abs(c) for c in d)
        if size[1] > 0.93 * size[2]:
            return None
        for face, image in zip(FACES, self.specular):
            if xm.dot(AXES[face][0], d) == size[2]:
                return tuple(b / 255 for b in image)
        return None


@dataclass(frozen=True)
class Square:
    group: str
    tilt: tuple
    physical: bool
    color: tuple
    specular: tuple = (0.0, 0.0, 0.0)
    ambient: float = 0.2
    metallic: float = 0.0
    roughness: float = 1.0

    def material(self) -> str:
        if self.physical:
            return (f'<PhysicalMaterial baseColor="{text(self.color)}" metallic="{self.metallic}" '
                    f'roughness="{self.roughness}"/>')
        return (f'<Material diffuseColor="{text(self.color)}" specularColor="{text(self.specular)}" '
                f'ambientIntensity="{self.ambient}"/>')


def specular_share(f0: float, roughness: float, nv: float) -> float:
    """The part of a uniform environment a GGX surface mirrors: Karis' fit of its integral."""
    r = [roughness * a + b for a, b in ((-1, 1), (-0.0275, 0.0425), (-0.572, 1.04), (0.022, -0.04))]
    a = min(r[0] ** 2, 2 ** (-9.28 * nv)) * r[0] + r[1]
    return f0 * (-1.04 * a + r[2]) + 1.04 * a + r[3]


class EnvironmentLitSquares(PixelModel):
    """Diffuse irradiance and reflections of EnvironmentLights on flat squares."""

    covers = {"EnvironmentLight": ("color", "intensity", "ambientIntensity", "on", "global", "rotation",
                                   "diffuseCoefficients", "diffuseTexture", "specularTexture")}
    rules = {
        "basis": Rule("17.4.2", "diffuseCoefficients holds nine RGB triples in the order "
                      "l = 0, 1, 2 with m rising, on the paper's real basis.", "reading"),
        "per-pi": Rule("17.4.2", "The coefficients are of irradiance, as glTF names them: a diffuse "
                       "surface reflects its colour times irradiance / pi "
                       "(finding ENVIRONMENT-LIGHT-IRRADIANCE).", "reading"),
        "override": Rule("17.4.2", "diffuseCoefficients override diffuseTexture."),
        "cosine": Rule("17.4.2", "The environment map is converted to irradiance: the light from a "
                       "whole hemisphere, weighted by the cosine, to l = 2.", "reading"),
        "cube-orientation": Rule("34.2.1", "Each face of the environment map lights from its own side."),
        "cube-solid-angle": Rule("17.4.2", "A pixel of the map counts by the solid angle it covers, so a "
                                 "map of one colour gives that colour at any size.", "reading"),
        "cube-decode": Rule("17.4.2", "The map's pixels are sRGB-encoded radiance.", "reading"),
        "rotation": Rule("17.4.2", "rotation turns the environment."),
        "ancestor-rotation": Rule("17.4.2", "The environment turns with the light's ancestors.", "reading"),
        "colour": Rule("17.3.1", "color multiplies the light."),
        "intensity": Rule("17.3.1", "intensity multiplies the diffuse and specular parts."),
        "ambient": Rule("17.2.2.4", "ambientIntensity adds light from no direction."),
        "on": Rule("17.3.1", "A light with on FALSE gives no light."),
        "scope": Rule("17.2.1.2", "With global FALSE the light reaches its parent's descendants only."),
        "negative": Rule("17.4.2", "Coefficients that sum below zero give no light.", "reading"),
        "phong-display": Rule("17.4.2", "A Material's diffuse colour is multiplied by the "
                              "sRGB-encoded irradiance / pi, as a texture is, which may exceed 1.", "reading"),
        "specular": Rule("17.4.2", "The specular map is seen along the reflected view ray.", "reading"),
        "specular-share": Rule("17.4.2", "The specular layer of a PhysicalMaterial reflects its share of "
                               "the environment and the diffuse base gets the rest, so no surface "
                               "outshines a uniform environment.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.eye = (*unit(rng), g(rng, -3, 3, 32))
        self.squares = [self.random_square(rng, i) for i in range(9)]
        self.lights = [self.random_light(rng) for _ in range(rng.choice((1, 1, 2)))]

    @staticmethod
    def random_square(rng, i) -> Square:
        angle = rng.uniform(0, math.tau)
        tilt = (xm.f32(math.cos(angle)), xm.f32(math.sin(angle)), 0.0, g(rng, 0, 1, 32))
        base = Square(rng.choice("AB"), tilt, rng.random() < 0.5, colour(rng, 0.25, 1))
        if base.physical:
            return replace(base, metallic=rng.choice((0.0, 0.0, 0.5, 1.0)), roughness=g(rng, 0, 1, 8))
        return replace(base, specular=rng.choice(((0.0, 0.0, 0.0), colour(rng, 0.25, 0.75))),
                       ambient=g(rng, 0, 1, 8))

    @staticmethod
    def random_light(rng) -> Environment:
        def rgb():
            return tuple(rng.choice((0, 40, 90, 150, 200, 255)) for _ in range(3))

        coefficients = cube = None
        source = rng.random()
        if source < 0.65:
            coefficients = tuple(
                tuple(xm.f32(math.pi * rng.uniform(lo, hi)) for _ in range(3))
                for lo, hi in ((0.6, 2.0), *[(-0.6, 0.6)] * 3, *[(-0.3, 0.3)] * 5))
        if source > 0.45:
            n = rng.choice((1, 1, 2, 3))
            cube = tuple(tuple(rgb() for _ in range(n * n)) for _ in range(6))
        own = rng.random() < 0.4
        return Environment(
            rng.choice(("root", "A", "B")), random_frame(rng, 3, 3, (0.5, 1, 2)) if own else Frame(),
            rng.choice(((0.0, 0.0, 1.0, 0.0), (*unit(rng), g(rng, -3, 3, 32)))),
            rng.choice(((1.0, 1.0, 1.0), colour(rng, 0.25, 1))), g(rng, 0.25, 1.25),
            rng.choice((0.0, g(rng, 0, 0.5))), rng.random() < 0.9, rng.random() < 0.6,
            coefficients, cube, tuple(rgb() for _ in range(6)) if rng.random() < 0.5 else None)

    def scene(self) -> str:
        groups = {name: "" for name in ("root", "A", "B")}
        for i, s in enumerate(self.squares):
            place = turn(self.eye, (SPACING * (i % 3 - 1), SPACING * (i // 3 - 1), 0.0))
            groups[s.group] += (
                f'<Transform translation="{text(place)}"><Transform rotation="{text(self.eye)}">'
                f'<Transform rotation="{text(s.tilt)}"><Shape><Appearance>{s.material()}</Appearance>'
                '<IndexedFaceSet coordIndex="0 1 2 3 -1"><Coordinate point="-0.7 -0.7 0 0.7 -0.7 0 '
                '0.7 0.7 0 -0.7 0.7 0"/></IndexedFaceSet></Shape></Transform></Transform></Transform>')
        for light in self.lights:
            groups[light.place] += light.element()
        position = turn(self.eye, (0.0, 0.0, DISTANCE))
        return (f'<X3D profile="Full" version="4.1"><Scene><NavigationInfo headlight="false"/>'
                f'<Viewpoint position="{text(position)}" orientation="{text(self.eye)}" '
                f'fieldOfView="{xm.fmt32(2 * math.atan(HALF_VIEW / DISTANCE))}"/>{groups["root"]}'
                f'<Group>{groups["A"]}</Group><Group>{groups["B"]}</Group></Scene></X3D>')

    def pixels(self):
        at = [round((SPACING * (i - 1) / HALF_VIEW + 1) * SIZE / 2 - 0.5) for i in range(3)]
        return [(x, y) for y in at for x in at]

    def simpler(self):
        variants = []

        def put(**fields):
            candidate = copy.copy(self)
            for name, value in fields.items():
                setattr(candidate, name, value)
            variants.append(candidate)

        if len(self.lights) > 1:
            for light in self.lights:
                put(lights=[light])
        elif self.lights:
            light = self.lights[0]
            for change in ({"specular": None}, {"frame": Frame()}, {"rotation": (0.0, 0.0, 1.0, 0.0)},
                           {"ambient": 0.0}, {"color": (1.0, 1.0, 1.0)}, {"intensity": 1.0},
                           {"cube": None}, {"coefficients": None}):
                if getattr(light, *change) != next(iter(change.values())):
                    put(lights=[replace(light, **change)])
        return variants

    def colour(self, x, y, broken=None):
        px = HALF_VIEW * (2 * (x + 0.5) / SIZE - 1)
        py = HALF_VIEW * (1 - 2 * (y + 0.5) / SIZE)
        column, row = round(px / SPACING) + 1, round(py / SPACING) + 1
        s = self.squares[3 * row + column]
        # In the viewer's frame, from here to the world by self.eye.
        normal = turn(s.tilt, (0.0, 0.0, 1.0))
        centre = (SPACING * (column - 1), SPACING * (row - 1), 0.0)
        eye = (0.0, 0.0, DISTANCE)
        ray = (px, py, -DISTANCE)
        reach = xm.dot(xm.sub(centre, eye), normal) / xm.dot(ray, normal)
        view = xm.normalize(xm.scale(ray, -reach))
        nv = xm.dot(normal, view)
        mirror = xm.sub(xm.scale(normal, 2 * nv), view)
        normal, mirror = turn(self.eye, normal), turn(self.eye, mirror)

        total = [0.0] * 3
        for light in self.lights:
            if not light.reaches(s.group, broken):
                continue
            facing = light.irradiance(normal, broken)
            seen = None
            if light.specular:
                seen = light.mirrored(normal if broken == "specular" else mirror, broken)
                if seen is None:
                    return None
            tint = (1.0,) * 3 if broken == "colour" else light.color
            power = 1.0 if broken == "intensity" else light.intensity
            ambient = 0.0 if broken == "ambient" else light.ambient
            if s.physical:
                along = light.irradiance(mirror, broken)
                if seen is not None:
                    along = xm.lerp([decode_srgb(c) for c in seen], along, s.roughness)
                share = 0 if broken == "specular-share" else specular_share(0.04, s.roughness, nv)
            for c in range(3):
                if s.physical:
                    base = s.color[c] * (1 - s.metallic)
                    f0 = 0.04 * (1 - s.metallic) + s.color[c] * s.metallic
                    direct = (base * (1 - share) * facing[c]
                              + specular_share(f0, s.roughness, nv) * along[c])
                    around = base
                else:
                    shown = facing[c]
                    if broken != "phong-display":
                        shown = encode_srgb(shown)
                    direct = s.color[c] * shown + (s.specular[c] * seen[c] if seen else 0.0)
                    around = s.color[c] * s.ambient
                total[c] += tint[c] * (power * direct + ambient * around)
        return tuple(encode_srgb(c) if s.physical else c for c in total)


MODELS = [EnvironmentLitSquares]

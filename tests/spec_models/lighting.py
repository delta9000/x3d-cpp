"""Lighting component (ISO/IEC 19775-1 clause 17), read from the clause.

One flat face under random lights, materials, fog and transforms, seen through
a Viewpoint. 17.2.2.3 to 17.2.2.5 give the colour of every fragment in closed
form, so a pixel's colour follows from the ray through its centre.
"""

from __future__ import annotations

import copy
import functools
import math
import random
from dataclasses import dataclass, field

from . import x3dmath as xm
from .framework import Rule
from .pixels import SIZE, PixelModel

IDENTITY = (0.0, 0.0, 1.0, 0.0)


def g(rng: random.Random, lo: float, hi: float, step: int = 16) -> float:
    """A float32-exact value on a grid of 1 / step in [lo, hi]."""
    return rng.randint(round(lo * step), round(hi * step)) / step


def colour(rng: random.Random, lo: float = 0.0, hi: float = 1.0):
    return tuple(g(rng, lo, hi) for _ in range(3))


def unit(rng: random.Random):
    while True:
        v = (g(rng, -1, 1, 8), g(rng, -1, 1, 8), g(rng, -1, 1, 8))
        if 0.3 < xm.norm(v):
            return v


def text(values) -> str:
    return " ".join(xm.fmt32(v) for v in values)


@functools.lru_cache(maxsize=1024)
def _matrix(rotation, inverse: bool = False):
    q = xm.quat(rotation)
    return xm.quat_matrix(xm.quat_conj(q) if inverse else q)


def turn(rotation, v, inverse: bool = False):
    """v turned by an SFRotation, or by its inverse."""
    m = _matrix(rotation, inverse)
    return (m[0] * v[0] + m[1] * v[1] + m[2] * v[2],
            m[3] * v[0] + m[4] * v[1] + m[5] * v[2],
            m[6] * v[0] + m[7] * v[1] + m[8] * v[2])


@dataclass(frozen=True)
class Frame:
    """A Transform: uniform scale, then rotation, then translation (10.4.4)."""

    translation: tuple = (0.0, 0.0, 0.0)
    rotation: tuple = IDENTITY
    scale: float = 1.0

    @property
    def trivial(self) -> bool:
        return self == Frame()

    def point(self, p):
        return xm.add(turn(self.rotation, xm.scale(p, self.scale)), self.translation)

    def direction(self, v):
        return turn(self.rotation, v)

    def local(self, p):
        """The point whose image under this transform is p."""
        return xm.scale(turn(self.rotation, xm.sub(p, self.translation), inverse=True),
                        1.0 / self.scale)

    def then(self, inner: "Frame") -> "Frame":
        """The transform of a child Transform `inner` nested in this one."""
        q = xm.quat_mul(xm.quat(self.rotation), xm.quat(inner.rotation))
        w = max(-1.0, min(1.0, q[0]))
        s = math.sqrt(max(0.0, 1 - w * w))
        rotation = IDENTITY if s < 1e-12 else (q[1] / s, q[2] / s, q[3] / s, 2 * math.acos(w))
        return Frame(self.point(inner.translation), rotation, self.scale * inner.scale)

    def open_tag(self) -> str:
        return (f'<Transform translation="{text(self.translation)}" '
                f'rotation="{text(self.rotation)}" scale="{text([self.scale] * 3)}">')


def random_frame(rng: random.Random, reach: float, turn: float, scales=(1.0,)) -> Frame:
    rotation = IDENTITY if turn == 0 else (*unit(rng), g(rng, -turn, turn, 32))
    return Frame((g(rng, -reach, reach, 8), g(rng, -reach, reach, 8), g(rng, -reach, reach, 8)),
                 rotation, rng.choice(scales))


@dataclass
class Light:
    kind: str                       # DirectionalLight | PointLight | SpotLight
    color: tuple = (1.0, 1.0, 1.0)
    intensity: float = 1.0
    ambient: float = 0.0
    on: bool = True
    is_global: bool = False
    direction: tuple = (0.0, 0.0, -1.0)
    location: tuple = (0.0, 0.0, 0.0)
    attenuation: tuple = (1.0, 0.0, 0.0)
    radius: float = 100.0
    beam: float = math.pi * 3 / 16
    cutoff: float = math.pi / 2
    frame: Frame = field(default_factory=Frame)    # its own Transform, where it has one
    place: str = "outside"                          # where it sits in the scene; see PLACES
    given: frozenset = frozenset()                  # fields written; the rest take their default

    @property
    def under_group(self) -> bool:
        """Whether the shape's own Transform is among its ancestors."""
        return self.place in ("sibling", "nested")

    @property
    def parent_holds_shape(self) -> bool:
        """Whether the shape is a child or descendant of the light's parent group."""
        return self.place in ("sibling", "ancestor")

    def element(self) -> str:
        values = {
            "color": text(self.color), "intensity": xm.fmt32(self.intensity),
            "ambientIntensity": xm.fmt32(self.ambient), "on": "true" if self.on else "false",
            "global": "true" if self.is_global else "false",
            "direction": text(self.direction), "location": text(self.location),
            "attenuation": text(self.attenuation), "radius": xm.fmt32(self.radius),
            "beamWidth": xm.fmt32(self.beam), "cutOffAngle": xm.fmt32(self.cutoff),
        }
        attrs = " ".join(f'{k}="{v}"' for k, v in values.items() if k in self.given)
        body = f"<{self.kind} {attrs}/>"
        if self.place in ("root", "sibling", "ancestor"):
            return body
        if self.frame.trivial:
            return f"<Group>{body}</Group>"
        return f"{self.frame.open_tag()}{body}</Transform>"


# Where a light sits, and so which group is its parent (17.2.1.2):
#   root      a child of the scene itself: no parent group
#   outside   in a Group or Transform of its own, beside the shape's Transform
#   ancestor  in a Group that also holds the shape's Transform, so the shape is
#             a descendant of the light's parent
#   sibling   a child of the shape's Transform, beside the Shape
#   nested    in a Group or Transform of its own inside the shape's Transform
PLACES = ("root", "outside", "outside", "ancestor", "sibling", "sibling", "nested")


LIGHT_DEFAULTS = {
    # 17.4.1 to 17.4.3: the fields a light takes when the scene does not give them.
    "DirectionalLight": {"is_global": False},
    "PointLight": {"is_global": True},
    "SpotLight": {"is_global": True},
}


def random_light(rng: random.Random, target, reach: float, group: Frame) -> Light:
    """A light placed so that it can reach `target`, a point on the face.

    `group` is the frame of the shape's Transform, which holds some lights.
    """
    kind = rng.choice(["DirectionalLight", "PointLight", "SpotLight"])
    given = {"color", "intensity"}
    light = Light(kind, color=colour(rng, 0.25, 1.0), intensity=g(rng, 0.25, 1.0),
                  is_global=LIGHT_DEFAULTS[kind]["is_global"])
    if rng.random() < 0.5:
        light.ambient = g(rng, 0.25, 1.0)
        given.add("ambientIntensity")
    if rng.random() < 0.12:
        light.on = False
        given.add("on")
    if rng.random() < 0.5:
        light.is_global = rng.random() < 0.5
        given.add("global")
    light.place = rng.choice(PLACES)
    if light.place in ("outside", "nested") and rng.random() < 0.7:
        light.frame = random_frame(rng, reach, 1.5, scales=(1.0, 1.0, 0.5, 2.0, 1.5))
    if kind == "DirectionalLight":
        if rng.random() < 0.85:
            light.direction = unit(rng)
            given.add("direction")
        return _finish(light, given)
    light.location = (g(rng, -reach, reach, 8), g(rng, -reach, reach, 8), g(rng, 0.5, reach, 8))
    given.add("location")
    if rng.random() < 0.6:
        light.attenuation = rng.choice([
            (0.0, 0.0, 0.0), (1.0, g(rng, 0, 1), 0.0), (0.0, g(rng, 0.125, 1), g(rng, 0, 0.5)),
            (g(rng, 0, 0.5), g(rng, 0, 0.25), g(rng, 0, 0.25)), (0.5, 0.0, 0.0)])
        given.add("attenuation")
    if rng.random() < 0.5:
        light.radius = g(rng, 1.0, 2 * reach + 2, 4)
        given.add("radius")
    if kind == "SpotLight":
        if rng.random() < 0.6:
            # Aimed near the face, so that the cone and its falloff cross the view.
            frame = group.then(light.frame) if light.under_group else light.frame
            aim = xm.sub(frame.local(target), light.location)
            if xm.norm(aim) > 0.5:
                aim = xm.normalize(aim)
                light.direction = tuple(round((c + g(rng, -0.25, 0.25, 8)) * 16) / 16 for c in aim)
                given.add("direction")
        elif rng.random() < 0.75:
            light.direction = unit(rng)
            given.add("direction")
        if rng.random() < 0.8:
            light.cutoff = g(rng, 0.25, 1.5, 32)
            given.add("cutOffAngle")
        if rng.random() < 0.8:
            light.beam = g(rng, 0.125, 1.5, 32)
            given.add("beamWidth")
    return _finish(light, given)


def _finish(light: Light, given: set) -> Light:
    light.given = frozenset(given)
    return light


@dataclass
class Fog:
    kind: str = "LINEAR"
    color: tuple = (1.0, 1.0, 1.0)
    visibility: float = 0.0
    scale: float = 1.0              # uniform scale of the Transform that holds it
    given: frozenset = frozenset()

    def element(self) -> str:
        values = {"fogType": f"&quot;{self.kind}&quot;", "color": text(self.color),
                  "visibilityRange": xm.fmt32(self.visibility)}
        attrs = " ".join(f"{k}='{v}'" for k, v in values.items() if k in self.given)
        body = f"<Fog {attrs}/>"
        if self.scale == 1.0:
            return body
        return f"{Frame(scale=self.scale).open_tag()}{body}</Transform>"


class LitFace(PixelModel):
    """One planar face lit by the Phong equations of 17.2.2.5, or unlit (17.2.2.4)."""

    HALF = 40.0                     # the face spans -HALF..HALF in its own x and y
    covers = {
        "Material": ("ambientIntensity", "diffuseColor", "emissiveColor", "shininess",
                     "specularColor"),
        "UnlitMaterial": ("emissiveColor",),
        "DirectionalLight": ("ambientIntensity", "color", "direction", "global", "intensity", "on"),
        "PointLight": ("ambientIntensity", "attenuation", "color", "global", "intensity",
                       "location", "on", "radius"),
        "SpotLight": ("ambientIntensity", "attenuation", "beamWidth", "color", "cutOffAngle",
                      "direction", "global", "intensity", "location", "on", "radius"),
        "Fog": ("color", "fogType", "visibilityRange"),
        "NavigationInfo": ("headlight",),
        "Viewpoint": ("fieldOfView", "orientation", "position"),
        "Background": ("skyColor",),
        "IndexedFaceSet": ("solid", "ccw"),
        "Color": ("color",),
    }
    rules = {
        "projection": Rule(
            "23.4.6", "A fragment lies on the ray through its pixel's centre from the Viewpoint "
            "position, turned by its orientation; a square view spans fieldOfView each way."),
        "background": Rule("24.2.1", "Where no geometry is drawn the pixel shows the sky colour."),
        "cull": Rule("11.2.3", "With solid TRUE a face seen from behind is not drawn."),
        "two-sided": Rule(
            "12.2.3", "With solid FALSE a face seen from behind is lit with its normal inverted."),
        "ccw": Rule("11.2.3", "With ccw FALSE the front of a face is the side its vertices "
                    "appear clockwise from."),
        "unlit": Rule(
            "17.2.2.4", "A shape with no material, or an UnlitMaterial, shows its emissive "
            "colour, white by default, whatever the lights."),
        "emissive": Rule("17.2.2.5", "The emissive colour is added whatever the lights."),
        "diffuse": Rule("17.2.2.5", "A light adds intensity x diffuse colour x (N . L)."),
        "specular": Rule(
            "17.2.2.5", "A light adds intensity x specular colour x (N . H) to the power "
            "shininess x 128, H halfway between the light and viewer directions."),
        "shininess-zero": Rule(
            "17.2.2.5", "With shininess 0 the power is 0, so the specular term is intensity x "
            "specular colour wherever N . H is above 0."),
        "ambient": Rule(
            "17.2.2.5", "A light adds its ambientIntensity x the material's ambientIntensity x "
            "diffuse colour."),
        "light-colour": Rule("17.2.2.3", "A light's whole contribution is multiplied by its color."),
        "vertex-colour": Rule(
            "17.2.2.3", "A Color node on the geometry replaces the diffuse colour of a "
            "Material and the emissive colour of an unlit shape."),
        "attenuation": Rule(
            "17.2.2.3", "A point or spot light is divided by max(c1 + c2 d + c3 d^2, 1)."),
        "attenuation-floor": Rule(
            "17.2.2.3", "The attenuation divisor is never below 1, so attenuation 0 0 0 equals "
            "1 0 0."),
        "radius": Rule("17.2.2.3", "Geometry farther from a point or spot light than its radius "
                       "is not lit by it."),
        "spot-cone": Rule("17.4.3", "A spot light does not light directions at or beyond "
                          "cutOffAngle from its axis."),
        "spot-falloff": Rule(
            "17.4.3", "Between beamWidth and cutOffAngle the spot factor is (angle - "
            "cutOffAngle) / (beamWidth - cutOffAngle), linear in the angle."),
        "spot-wide-beam": Rule(
            "17.4.3", "A beamWidth above cutOffAngle gives full intensity up to cutOffAngle."),
        "off": Rule("17.2.1.1", "A light with on FALSE affects nothing."),
        "scope": Rule(
            "17.2.1.2", "A light with global FALSE lights only the children and descendants of "
            "its parent group."),
        "scope-descendants": Rule(
            "17.2.1.2", "The scope of a light with global FALSE reaches descendants of its "
            "parent group at any depth, not only that group's children."),
        "global": Rule(
            "17.2.1.2", "A light with global TRUE lights shapes anywhere in the scene."),
        "light-defaults": Rule(
            "17.4.1", "A field the scene does not give takes its default: DirectionalLight "
            "global FALSE, PointLight and SpotLight global TRUE, direction 0 0 -1, attenuation "
            "1 0 0, radius 100, beamWidth 3 pi / 16, cutOffAngle pi / 2."),
        "light-transform": Rule(
            "17.4.2", "A light's location and direction are in its local coordinate system and "
            "follow its ancestors' transformations."),
        "radius-scale": Rule("17.4.2", "Ancestor scales multiply a light's radius."),
        "distance-scale": Rule(
            "17.2.2.3", "The distance in the attenuation is measured in the light's coordinate "
            "system."),
        "headlight": Rule(
            "23.4.4", "With headlight TRUE, the default, a directional light of intensity 1, "
            "colour 1 1 1 and ambientIntensity 0 shines along the view direction."),
        "fog-linear": Rule(
            "17.2.2.3", "LINEAR fog blends the fragment towards the fog colour by "
            "1 - (visibilityRange - d) / visibilityRange, fully at and beyond the range."),
        "fog-exponential": Rule(
            "17.2.2.3", "EXPONENTIAL fog keeps exp(-d / (visibilityRange - d)) of the fragment "
            "colour."),
        "fog-off": Rule("24.4.2", "A visibilityRange of 0, the default, disables the fog."),
        "fog-scale": Rule(
            "24.4.2", "Fog distances are measured in the Fog node's coordinate space, so a "
            "parent scale multiplies visibilityRange."),
        "scope-root": Rule(
            "17.2.1.2", "A light with global FALSE that is a child of the scene itself has no "
            "parent group; it is read as lighting every shape in the scene.", "reading"),
        "saturate": Rule(
            "5.3.2", "A colour component above 1 is displayed as 1; the lighting equations "
            "state no clamp.", "reading"),
        "spot-ambient": Rule(
            "17.2.2.5", "The spot factor multiplies the ambient term too, as the light "
            "contribution equation states; 17.4.3 words it as scaling intensity only.",
            "reading"),
        "specular-ungated": Rule(
            "17.2.2.5", "The specular term has no N . L factor, so a light behind the surface "
            "(N . L not above 0) still adds it where N . H is above 0; the OpenGL equations "
            "the clause cites as its basis drop it there"
            " (finding LIGHT-SPECULAR-AS-WRITTEN).", "reading"),
    }

    # ---- configuration

    def configure(self, rng: random.Random) -> None:
        self._edges: dict = {}      # near_an_edge results, keyed by the view and the face
        self.fov = g(rng, 0.5, 1.25, 16)
        self.eye = (g(rng, -1, 1, 8), g(rng, -1, 1, 8), g(rng, 3, 6, 8))
        self.view = IDENTITY if rng.random() < 0.4 else (*unit(rng), g(rng, -0.3, 0.3, 32))
        self.sky = colour(rng, 0.0, 0.5)
        self.headlight = rng.random() < 0.3
        self.headlight_given = self.headlight is False or rng.random() < 0.5

        # The face: seen roughly head on, sometimes from behind.
        self.group = random_frame(rng, 0.5, 0.9, scales=(1.0, 1.0, 1.0, 0.5, 2.0))
        self.half = self.HALF / self.group.scale
        if rng.random() < 0.15:     # a face small enough for its edges to show
            self.half = g(rng, 0.5, 1.5, 8) / self.group.scale
        self.solid = rng.random() < 0.5
        self.ccw = rng.random() < 0.8
        self.flipped = rng.random() < 0.3       # vertices listed the other way round
        self.explicit_normal = rng.random() < 0.3

        kind = rng.choice(["phong"] * 8 + ["unlit", "none"])
        self.material = kind
        self.diffuse = colour(rng, 0.25, 1.0)
        self.emissive = colour(rng, 0.0, 0.25) if rng.random() < 0.4 else (0.0, 0.0, 0.0)
        self.specular = colour(rng, 0.25, 1.0) if rng.random() < 0.5 else (0.0, 0.0, 0.0)
        self.shininess = rng.choice([g(rng, 1 / 64, 1.0, 64), 0.2, 0.0625, 0.0])
        self.ambient = rng.choice([0.2, g(rng, 0.0, 1.0)])
        self.material_given = frozenset(
            name for name in ("diffuseColor", "emissiveColor", "specularColor", "shininess",
                              "ambientIntensity")
            if rng.random() < 0.85)
        if kind == "unlit":
            self.emissive = colour(rng, 0.25, 1.0)
        self.vertex_colour = colour(rng, 0.25, 1.0) if rng.random() < 0.2 else None
        self.colour_per_vertex = rng.random() < 0.5

        centre = self.group.point((0.0, 0.0, 0.0))
        self.lights = [random_light(rng, centre, 4.0, self.group)
                       for _ in range(rng.choice([0, 1, 1, 2, 2, 3]))]

        self.fog = None
        if rng.random() < 0.35:
            given = {"visibilityRange", "color"}
            fog = Fog(color=colour(rng), visibility=rng.choice([0.0, g(rng, 4, 16, 4), g(rng, 2, 8, 4)]),
                      scale=rng.choice([1.0, 1.0, 0.5, 2.0]))
            if rng.random() < 0.6:
                fog.kind = rng.choice(["LINEAR", "EXPONENTIAL"])
                given.add("fogType")
            if rng.random() < 0.15:
                given.discard("visibilityRange")
                fog.visibility = 0.0
            fog.given = frozenset(given)
            self.fog = fog

        self.samples = sorted({(rng.randrange(3, SIZE - 3), rng.randrange(3, SIZE - 3))
                               for _ in range(24)})

    # ---- the scene

    def material_values(self) -> dict[str, object]:
        """Material fields as the renderer sees them: given, else the 12.4.5 default."""
        given = self.material_given
        return {
            "diffuse": self.diffuse if "diffuseColor" in given else (0.8, 0.8, 0.8),
            "emissive": self.emissive if "emissiveColor" in given else (0.0, 0.0, 0.0),
            "specular": self.specular if "specularColor" in given else (0.0, 0.0, 0.0),
            "shininess": self.shininess if "shininess" in given else 0.2,
            "ambient": self.ambient if "ambientIntensity" in given else 0.2,
        }

    def appearance(self) -> str:
        if self.material == "none":
            return ""
        if self.material == "unlit":
            return (f'<Appearance><UnlitMaterial emissiveColor="{text(self.emissive)}"/>'
                    "</Appearance>")
        values = {"diffuseColor": text(self.diffuse), "emissiveColor": text(self.emissive),
                  "specularColor": text(self.specular), "shininess": xm.fmt32(self.shininess),
                  "ambientIntensity": xm.fmt32(self.ambient)}
        attrs = " ".join(f'{k}="{v}"' for k, v in values.items() if k in self.material_given)
        return f"<Appearance><Material {attrs}/></Appearance>"

    def geometry(self) -> str:
        h = xm.fmt32(self.half)
        order = "0 3 2 1 -1" if self.flipped else "0 1 2 3 -1"
        parts = [f'<Coordinate point="-{h} -{h} 0 {h} -{h} 0 {h} {h} 0 -{h} {h} 0"/>']
        attrs = [f'coordIndex="{order}"', f'solid="{"true" if self.solid else "false"}"',
                 f'ccw="{"true" if self.ccw else "false"}"']
        if self.vertex_colour is not None:
            n = 4 if self.colour_per_vertex else 1
            attrs.append(f'colorPerVertex="{"true" if self.colour_per_vertex else "false"}"')
            parts.append(f'<Color color="{text(self.vertex_colour * n)}"/>')
        if self.explicit_normal:
            z = 1.0 if self.front_is_plus_z() else -1.0
            parts.append(f'<Normal vector="{text((0.0, 0.0, z) * 4)}"/>')
        return f'<IndexedFaceSet {" ".join(attrs)}>{"".join(parts)}</IndexedFaceSet>'

    def front_is_plus_z(self) -> bool:
        """Whether the face's front, by 11.2.3, is its +Z side in the group's frame."""
        return self.flipped != self.ccw

    def scene(self) -> str:
        def at(*places: str) -> str:
            return "".join(light.element() for light in self.lights if light.place in places)

        shape = (f"{self.group.open_tag()}{at('sibling', 'nested')}<Shape>{self.appearance()}"
                 f"{self.geometry()}</Shape></Transform>")
        if at("ancestor"):
            shape = f"<Group>{at('ancestor')}{shape}</Group>"
        headlight = (f' headlight="{"true" if self.headlight else "false"}"'
                     if self.headlight_given else "")
        fog = self.fog.element() if self.fog else ""
        return (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Full" version="4.0">\n<Scene>\n'
            f'<NavigationInfo type=\'"NONE"\'{headlight}/>\n'
            f'<Viewpoint position="{text(self.eye)}" orientation="{text(self.view)}" '
            f'fieldOfView="{xm.fmt32(self.fov)}"/>\n'
            f'<Background skyColor="{text(self.sky)}"/>\n{fog}\n'
            f"{at('root', 'outside')}\n{shape}\n</Scene>\n</X3D>\n")

    def pixels(self) -> list[tuple[int, int]]:
        return self.samples

    # ---- geometry of a pixel

    def ray(self, x: float, y: float, broken: str | None):
        """The world direction through image position (x, y), rows from the top."""
        fov = self.fov * (1.15 if broken == "projection" else 1.0)
        t = math.tan(fov / 2)
        sx = (x / SIZE) * 2 - 1
        sy = 1 - (y / SIZE) * 2
        return xm.normalize(turn(self.view, (sx * t, sy * t, -1.0)))

    def hit(self, x: float, y: float, broken: str | None):
        """(point, front) where the ray meets the face, or None for the background."""
        direction = self.ray(x, y, broken)
        centre = self.group.point((0.0, 0.0, 0.0))
        normal = self.group.direction((0.0, 0.0, 1.0))
        denominator = xm.dot(direction, normal)
        if abs(denominator) < 1e-9:
            return None
        s = xm.dot(xm.sub(centre, self.eye), normal) / denominator
        if s <= 0:
            return None
        point = xm.add(self.eye, xm.scale(direction, s))
        px, py, _ = self.group.local(point)
        if max(abs(px), abs(py)) >= self.half:
            return None
        plus_z_faces_viewer = denominator < 0
        return point, plus_z_faces_viewer

    def near_an_edge(self, x: int, y: int) -> bool:
        """Whether geometry coverage changes within a pixel and a half of this one."""
        key = (x, y, self.eye, self.view, self.fov, self.group, self.half)
        if key not in self._edges:
            centre = self.hit(x + 0.5, y + 0.5, None)
            self._edges[key] = any(
                (self.hit(x + 0.5 + dx, y + 0.5 + dy, None) is None) != (centre is None)
                for dx in (-1.5, 0.0, 1.5) for dy in (-1.5, 0.0, 1.5))
        return self._edges[key]

    # ---- 17.2.2

    def light_frame(self, light: Light, broken: str | None) -> Frame:
        if broken == "light-transform":
            return Frame()
        return self.group.then(light.frame) if light.under_group else light.frame

    def lights_at(self, broken: str | None) -> list[tuple[Light, Frame]]:
        out = [(light, self.light_frame(light, broken)) for light in self.lights]
        headlight = self.headlight
        if broken == "headlight":
            headlight = not headlight
        if headlight:
            forward = turn(self.view, (0.0, 0.0, -1.0))
            out.append((Light("DirectionalLight", direction=forward, is_global=True,
                              given=frozenset({"direction", "global"})), Frame()))
        return out

    def reaches(self, light: Light, broken: str | None) -> bool:
        """on, and the scoping of 17.2.1.2."""
        on = light.on if broken != "off" else True
        if not on:
            return False
        is_global = light.is_global
        if broken == "light-defaults" and "global" not in light.given:
            is_global = not is_global
        if light.place == "root":
            return is_global or broken != "scope-root"
        if is_global:
            return broken != "global" or light.parent_holds_shape
        if light.place == "ancestor" and broken == "scope-descendants":
            return False
        return light.parent_holds_shape or broken == "scope"

    def shade(self, point, front_normal, broken: str | None):
        """fragmentColor of 17.2.2.4 and 17.2.2.5 before fog."""
        if self.material in ("none", "unlit"):
            base = (1.0, 1.0, 1.0) if self.material == "none" else self.emissive
            if self.vertex_colour is not None and broken != "vertex-colour":
                base = self.vertex_colour
            if broken != "unlit":
                return base
            lit = [0.0, 0.0, 0.0]
            for light, _ in self.lights_at(None):
                if light.on:
                    lit = [c + light.intensity * k * 0.5 for c, k in zip(lit, light.color)]
            return tuple(b * 0.5 + c for b, c in zip(base, lit)) if self.lights_at(None) else \
                tuple(b * 0.5 for b in base)

        m = self.material_values()
        diffuse = m["diffuse"]
        if self.vertex_colour is not None and broken != "vertex-colour":
            diffuse = self.vertex_colour
        emissive = m["emissive"] if broken != "emissive" else (0.0, 0.0, 0.0)
        exponent = m["shininess"] * (128.0 if broken != "specular" else 32.0)
        to_viewer = xm.normalize(xm.sub(self.eye, point))
        total = list(emissive)
        for light, frame in self.lights_at(broken):
            if not self.reaches(light, broken):
                continue
            use_defaults = broken == "light-defaults"
            if light.kind == "DirectionalLight":
                direction = light.direction
                if use_defaults and "direction" not in light.given:
                    direction = (0.0, -1.0, 0.0)
                to_light = xm.scale(xm.normalize(frame.direction(direction)), -1.0)
                factor = 1.0
            else:
                location = frame.point(light.location)
                offset = xm.sub(location, point)
                world_distance = xm.norm(offset)
                d = world_distance / (frame.scale if broken != "distance-scale" else 1.0)
                radius = light.radius if not (use_defaults and "radius" not in light.given) else 2.0
                reach = world_distance / (frame.scale if broken != "radius-scale" else 1.0)
                if reach > radius and broken != "radius":
                    continue
                to_light = xm.scale(offset, 1.0 / world_distance)
                c1, c2, c3 = light.attenuation
                if use_defaults and "attenuation" not in light.given:
                    c1, c2, c3 = 0.0, 0.5, 0.0
                divisor = c1 + c2 * d + c3 * d * d
                if broken == "attenuation":
                    factor = 1.0
                elif broken == "attenuation-floor":
                    factor = 1.0 / max(divisor, 0.25)
                else:
                    factor = 1.0 / max(divisor, 1.0)
            spot = 1.0
            if light.kind == "SpotLight":
                axis = light.direction
                if use_defaults and "direction" not in light.given:
                    axis = (0.0, -1.0, 0.0)
                axis = xm.normalize(frame.direction(axis))
                cosine = max(-1.0, min(1.0, xm.dot(xm.scale(to_light, -1.0), axis)))
                angle = math.acos(cosine)
                cutoff, beam = light.cutoff, light.beam
                if use_defaults and "cutOffAngle" not in light.given:
                    cutoff = math.pi / 4
                if use_defaults and "beamWidth" not in light.given:
                    beam = math.pi / 2
                if angle >= cutoff:
                    spot = 0.0 if broken != "spot-cone" else 1.0
                elif angle <= beam:
                    spot = 1.0
                    if broken == "spot-wide-beam" and beam > cutoff:
                        spot = 0.5
                elif broken == "spot-falloff":
                    # The cosine falloff of the fixed-function pipelines.
                    spot = (cosine - math.cos(cutoff)) / (math.cos(beam) - math.cos(cutoff))
                else:
                    spot = (angle - cutoff) / (beam - cutoff)
            n_dot_l = max(0.0, xm.dot(front_normal, to_light))
            halfway = xm.add(to_light, to_viewer)
            n_dot_h = 0.0
            if xm.norm(halfway) > 1e-12:
                n_dot_h = max(0.0, xm.dot(front_normal, xm.normalize(halfway)))
            power = exponent
            if broken == "shininess-zero" and power == 0.0:
                power = 1.0         # the floor a fixed-function port keeps
            if n_dot_h == 0.0 and power == 0.0:
                if any(m["specular"]) and light.intensity and factor * spot > 0.0:
                    return None     # 0 to the power 0: the equation gives no value
                shine = 0.0
            else:
                shine = n_dot_h ** power
            if broken == "specular-ungated" and n_dot_l <= 0.0:
                shine = 0.0
            light_colour = light.color if broken != "light-colour" else (1.0, 1.0, 1.0)
            ambient_factor = factor * (spot if broken != "spot-ambient" else (1.0 if spot > 0 else 0.0))
            for c in range(3):
                ambient = light.ambient * m["ambient"] * diffuse[c] if broken != "ambient" else 0.0
                lit = light.intensity * diffuse[c] * n_dot_l * (0.5 if broken == "diffuse" else 1.0)
                glint = light.intensity * m["specular"][c] * shine
                total[c] += light_colour[c] * (ambient_factor * ambient + factor * spot * (lit + glint))
        return tuple(total)

    def fogged(self, rgb, point, broken: str | None):
        """applyFog of 17.2.2.3, Table 17.5."""
        fog = self.fog
        if fog is None:
            return rgb
        visibility = fog.visibility * (fog.scale if broken != "fog-scale" else 1.0)
        if visibility == 0.0:
            if broken != "fog-off":
                return rgb
            return fog.color
        d = xm.norm(xm.sub(self.eye, point))
        kind = fog.kind
        if broken in ("fog-linear", "fog-exponential") and broken == f"fog-{kind.lower()}":
            kind = "EXPONENTIAL" if kind == "LINEAR" else "LINEAR"
        if d >= visibility:
            keep = 0.0
        elif kind == "LINEAR":
            keep = (visibility - d) / visibility
        else:
            keep = math.exp(-d / (visibility - d))
        return tuple(f + (c - f) * keep for c, f in zip(rgb, fog.color))

    def unsettled(self, point) -> bool:
        """Whether the fragment sits on a discontinuity of the equations."""
        for light, frame in self.lights_at(None):
            if light.kind == "DirectionalLight" or not self.reaches(light, None):
                continue
            offset = xm.sub(frame.point(light.location), point)
            distance = xm.norm(offset)
            if distance < 1e-3 or abs(distance / frame.scale - light.radius) < 2e-3 * light.radius:
                return True
            if light.kind == "SpotLight":
                axis = xm.normalize(frame.direction(light.direction))
                cosine = max(-1.0, min(1.0, xm.dot(xm.scale(offset, -1.0 / distance), axis)))
                if abs(math.acos(cosine) - light.cutoff) < 4e-3:
                    return True
        if self.fog and self.fog.visibility:
            d = xm.norm(xm.sub(self.eye, point))
            if abs(d - self.fog.visibility * self.fog.scale) < 1e-2:
                return True
        return False

    def colour(self, x: int, y: int, broken: str | None = None):
        if self.near_an_edge(x, y):
            return None
        found = self.hit(x + 0.5, y + 0.5, broken)
        background = self.sky if broken != "background" else tuple(1.0 - c for c in self.sky)
        if found is None:
            # 24.4.2 says fog blends objects; it does not say whether the backdrop is one.
            if self.fog and self.fog.visibility:
                return None
            return background
        point, plus_z_faces_viewer = found
        front_is_plus_z = self.front_is_plus_z()
        if broken == "ccw":
            front_is_plus_z = not self.flipped
        from_front = plus_z_faces_viewer == front_is_plus_z
        if not from_front:
            if self.solid and broken != "cull":
                if self.fog and self.fog.visibility:
                    return None
                return background
            if not self.solid and broken == "cull":
                return background
        if self.unsettled(point):
            return None
        normal = self.group.direction((0.0, 0.0, 1.0 if plus_z_faces_viewer else -1.0))
        if broken == "two-sided" and not from_front:
            normal = xm.scale(normal, -1.0)
        rgb = self.shade(point, normal, broken)
        if rgb is None:
            return None
        rgb = self.fogged(rgb, point, broken)
        if broken == "saturate":
            return tuple(c - 1.0 if c > 1.0 else c for c in rgb)
        return rgb

    # ---- shrinking

    def simpler(self) -> list["LitFace"]:
        out: list[LitFace] = []

        def variant(change) -> None:
            other = copy.deepcopy(self)
            change(other)
            out.append(other)

        for i in range(len(self.lights)):
            variant(lambda o, i=i: o.lights.pop(i))
        if self.fog:
            variant(lambda o: setattr(o, "fog", None))
        if self.headlight:
            def off(o):
                o.headlight, o.headlight_given = False, True
            variant(off)
        if self.vertex_colour is not None:
            variant(lambda o: setattr(o, "vertex_colour", None))
        if any(self.emissive) and self.material == "phong":
            variant(lambda o: setattr(o, "emissive", (0.0, 0.0, 0.0)))
        if any(self.specular):
            variant(lambda o: setattr(o, "specular", (0.0, 0.0, 0.0)))
        if self.view != IDENTITY:
            variant(lambda o: setattr(o, "view", IDENTITY))
        if not self.group.trivial:
            def flat(o):
                o.half = o.half * o.group.scale
                o.group = Frame()
            variant(flat)
        for i, light in enumerate(self.lights):
            if not light.frame.trivial:
                variant(lambda o, i=i: setattr(o.lights[i], "frame", Frame()))
            if light.ambient:
                variant(lambda o, i=i: setattr(o.lights[i], "ambient", 0.0))
        if len(self.samples) > 1:
            variant(lambda o: setattr(o, "samples", o.samples[:len(o.samples) // 2]))
            variant(lambda o: setattr(o, "samples", o.samples[len(o.samples) // 2:]))
        return out


MODELS = [LitFace]

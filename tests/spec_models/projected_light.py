"""Texture projectors as lights (ISO/IEC 19775-1 42.3.1 and 42.4), read from the clause.

A TextureProjector or TextureProjectorParallel lights a white-to-tinted quad
from the side, aimed at the quad's centre. A small box may stand on the axis
of the projection, off every camera ray, and shadow the middle of the quad.
The projected image has one or two pixels a side, sampled at the nearest one.
"""

from __future__ import annotations

import copy
import math
import random

from . import x3dmath as xm
from .framework import Rule
from .geometry import cross
from .lighting import colour, g, text
from .pixels import PixelModel
from .texture_descriptors import BLACK, NEAREST, RAMP, pixel_position, quad, rgb, scene
from .texturing import Texture

FIELDS = ("ambientIntensity", "color", "intensity", "shadowIntensity", "shadows")
UP = (0.0, 1.0, 0.0)
BOX = 0.3               # the side of the blocker
MARGIN = 0.04           # scene units within which the edge of a shadow is left open


def segment_hits_box(start, end, centre, half: float) -> bool:
    """Whether the segment meets the axis-aligned box of the given half side."""
    lo, hi = 0.0, 1.0
    for a, b, c in zip(start, end, centre):
        step = b - a
        if abs(step) < 1e-12:
            if abs(a - c) > half:
                return False
            continue
        near, far = sorted(((c - half - a) / step, (c + half - a) / step))
        lo, hi = max(lo, near), min(hi, far)
    return lo <= hi


class ProjectedLight(PixelModel):
    """The light fields of a projector: colour, intensities and shadows."""

    covers = {node: FIELDS for node in ("TextureProjector", "TextureProjectorParallel")}
    rules = {
        "texel": Rule(
            "42.4.1", "A projector is a light that projects its texture: the texel filters the "
            "light's colour (finding REQ-PROJECTION).", "reading"),
        "color": Rule("42.3.1", "color is that of a light: it multiplies every light term."),
        "intensity": Rule(
            "42.3.1", "intensity is that of a light: it scales the diffuse and specular terms."),
        "ambient": Rule(
            "42.3.1", "ambientIntensity is that of a light: it scales the ambient term, which "
            "intensity does not."),
        "facing": Rule(
            "17.2.2.5", "The diffuse term follows the angle between the normal and the direction "
            "to the light: towards location, or against direction in a parallel projection."),
        "attenuation": Rule(
            "42.3.1", "A projector has no attenuation field, so distance does not dim it.",
            "reading"),
        "shadow": Rule(
            "42.3.1", "With shadows TRUE a shape between the projector and a point takes the "
            "light from it."),
        "shadows-off": Rule("42.3.1", "With shadows FALSE nothing blocks the projection."),
        "shadow-intensity": Rule(
            "42.3.1", "shadowIntensity is the part of the light a shadow takes away."),
        "aspect": Rule(
            "42.4.1", "fieldOfView spans the shorter side of the projected image and aspectRatio, "
            "its width over its height, widens the other side (finding REQ-PROJECTION).",
            "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.perspective = rng.random() < 0.5
        across, depth = rng.choice(((3.0, 4.0), (4.0, 3.0)))
        across *= rng.choice((1.0, -1.0))
        self.location = (across, 0.0, depth) if rng.random() < 0.5 else (0.0, across, depth)
        # The roll of a parallel projection has no field, so its image has one colour.
        self.width, self.height = (rng.choice(((1, 1), (2, 2), (2, 1), (1, 2)))
                                   if self.perspective else (1, 1))
        self.pixels_ = rng.sample(RAMP, self.width * self.height)
        self.angle = rng.choice((0.4, 0.6, 0.8))
        self.half = rng.choice((1.0, 1.5))
        self.color = colour(rng, 0.25, 1.0)
        self.intensity = g(rng, 0.25, 1.0)
        self.ambient = g(rng, 0.0, 0.5)
        self.shadows = rng.random() < 0.7
        self.strength = rng.choice((1.0, 1.0, 0.75, 0.5, 0.25))
        self.blocker = rng.random() < 0.8
        self.diffuse = colour(rng, 0.5, 1.0)
        self.emissive = colour(rng, 0.0, 0.25)
        self.material_ambient = g(rng, 0.25, 1.0)

    def scene(self) -> str:
        if self.perspective:
            node, extent = "TextureProjector", f'fieldOfView="{self.angle}" upVector="{text(self.up())}"'
        else:
            node = "TextureProjectorParallel"
            extent = f'fieldOfView="{text((-self.half, -self.half, self.half, self.half))}"'
        image = Texture(self.width, self.height, 3, tuple(self.pixels_), properties=NEAREST)
        light = (f'<{node} location="{text(self.location)}" '
                 f'direction="{text(xm.scale(self.location, -1))}" {extent} '
                 f'color="{text(self.color)}" intensity="{self.intensity}" '
                 f'ambientIntensity="{self.ambient}" shadows="{str(self.shadows).lower()}" '
                 f'shadowIntensity="{self.strength}">{image.element("texture")}</{node}>')
        body = light + quad(
            f'<Material diffuseColor="{text(self.diffuse)}" emissiveColor="{text(self.emissive)}" '
            f'ambientIntensity="{self.material_ambient}" specularColor="0 0 0"/>')
        if self.blocker:
            body += (f'<Transform translation="{text(self.box())}"><Shape>'
                     f'<Box size="{text((BOX,) * 3)}"/></Shape></Transform>')
        return scene(body)

    def box(self):
        return xm.scale(self.location, 0.5)

    def up(self):
        """Any up vector off the axis; the Y axis, or X where the axis leans along Y."""
        return UP if self.location[1] == 0.0 else (1.0, 0.0, 0.0)

    def pixels(self):
        grid = (6, 14, 22, 28, 31, 34, 41, 49, 57)
        return [(x, y) for y in grid for x in grid]

    def simpler(self) -> list[ProjectedLight]:
        out = []
        for name, value in (("blocker", False), ("emissive", BLACK), ("ambient", 0.0),
                            ("strength", 1.0), ("color", (1.0, 1.0, 1.0))):
            if getattr(self, name) != value:
                other = copy.copy(self)
                setattr(other, name, value)
                out.append(other)
        return out

    def texel(self, point, broken: str | None):
        """The projected colour at a point; BLACK outside the volume, None when open."""
        axis = xm.normalize(xm.scale(self.location, -1))
        right = xm.normalize(cross(axis, self.up()))
        up = cross(right, axis)
        d = xm.sub(point, self.location)
        depth, x, y = xm.dot(d, axis), xm.dot(d, right), xm.dot(d, up)
        half_x = half_y = self.half
        if self.perspective:
            half_x = half_y = depth * math.tan(self.angle / 2)
            if broken != "aspect":
                half_x *= max(1.0, self.width / self.height)
                half_y *= max(1.0, self.height / self.width)
        s, t = (x / half_x + 1) / 2, (y / half_y + 1) / 2
        if min(abs(s), abs(1 - s), abs(t), abs(1 - t)) < 0.01:
            return None
        if not (0 < s < 1 and 0 < t < 1):
            return BLACK
        if len(self.pixels_) == 1:
            return rgb(self.pixels_[0])
        i, j = math.floor(s * self.width), math.floor(t * self.height)
        if any(n > 1 and abs(c - 0.5) < 0.01 for c, n in ((s, self.width), (t, self.height))):
            return None
        return rgb(self.pixels_[j * self.width + i])

    def colour(self, x: int, y: int, broken: str | None = None):
        point = (*pixel_position(x, y), 0.0)
        texel = self.texel(point, broken)
        if texel is None:
            return None
        if texel == BLACK:
            return self.emissive
        if broken == "texel":
            texel = (1.0, 1.0, 1.0)
        visible = 1.0
        if self.blocker:
            # A parallel ray reaches the point from its foot on the plane of the location.
            start = self.location if self.perspective else xm.add(point, self.location)
            hits = {segment_hits_box(start, point, self.box(), BOX / 2 + side)
                    for side in (-MARGIN, MARGIN)}
            if len(hits) == 2:
                return None
            if hits == {True} and (self.shadows or broken == "shadows-off") and broken != "shadow":
                visible = 0.0 if broken == "shadow-intensity" else 1.0 - self.strength
        to_light = xm.sub(self.location, point) if self.perspective else self.location
        facing = 1.0 if broken == "facing" else xm.normalize(to_light)[2]
        dim = 1.0 / (1.0 + xm.norm(to_light)) if broken == "attenuation" else 1.0
        direct = (1.0 if broken == "intensity" else self.intensity) * facing
        ambient = (0.0 if broken == "ambient" else self.ambient) * self.material_ambient
        tint = (1.0, 1.0, 1.0) if broken == "color" else self.color
        return tuple(e + visible * dim * c * t * d * (ambient + direct)
                     for e, c, t, d in zip(self.emissive, tint, texel, self.diffuse))


MODELS = [ProjectedLight]

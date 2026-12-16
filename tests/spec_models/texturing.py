"""Texturing component (ISO/IEC 19775-1 clause 18) and the texture terms of
clause 17, read from the clauses.

One flat rectangle carrying PixelTextures, seen through a Viewpoint. A texture
pixel several screen pixels wide makes the colour of a screen pixel follow from
the texture coordinate of the ray through its centre: 18.2.3 maps a coordinate
to an image location, Tables 18.7 to 18.9 give the boundary modes and filters,
18.4.10 the coordinate transform, 17.2.2.3 to 17.2.2.5 what the sample
multiplies, and 12.4.2 what the resulting alpha does.
"""

from __future__ import annotations

import copy
import math
import random
from dataclasses import dataclass

from . import x3dmath as xm
from .framework import Rule
from .lighting import IDENTITY, Frame, colour, g, random_frame, text, turn, unit
from .pixels import SIZE, PixelModel

LEVELS = (0, 51, 102, 153, 204, 255)        # colour bytes, far enough apart to tell
ALPHAS = (0, 64, 127, 128, 255, 255)        # 127 and 128 sit either side of a cutoff of 0.5
BOUNDARY_MODES = ("REPEAT", "CLAMP", "CLAMP_TO_EDGE", "MIRRORED_REPEAT", "CLAMP_TO_BOUNDARY")
FILTERS = {"NEAREST_PIXEL": "nearest", "AVG_PIXEL": "average"}      # Tables 18.8 and 18.9
FILTER_CHOICES = ("NEAREST_PIXEL",) * 4 + ("AVG_PIXEL",) * 3 + ("DEFAULT", "FASTEST", "NICEST")
MAGNIFIED, MINIFIED = 0.6, 1.7  # texture pixels per screen pixel: clearly enlarged, clearly reduced
MARGIN = 0.05                   # screen pixels: a nearest sample this close to a texel edge is open
BORDER = "border"
WHITE = (1.0, 1.0, 1.0, 1.0)
EXTRA_ROLES = ("emissive", "specular", "ambient", "shininess", "occlusion")


@dataclass
class Properties:
    """A TextureProperties node; a field outside `given` keeps its default."""

    mode_s: str = "REPEAT"
    mode_t: str = "REPEAT"
    magnification: str = "DEFAULT"
    minification: str = "DEFAULT"
    border: tuple = (0.0, 0.0, 0.0, 0.0)
    given: frozenset = frozenset()

    def element(self) -> str:
        values = {"boundaryModeS": self.mode_s, "boundaryModeT": self.mode_t,
                  "magnificationFilter": self.magnification,
                  "minificationFilter": self.minification, "borderColor": text(self.border)}
        attrs = " ".join(f'{k}="{v}"' for k, v in values.items() if k in self.given)
        return f"<TextureProperties {attrs}/>"


@dataclass
class Texture:
    """A PixelTexture: `pixels` holds each pixel's component bytes, in image order."""

    width: int
    height: int
    components: int
    pixels: tuple
    repeat_s: bool = True
    repeat_t: bool = True
    given: frozenset = frozenset()      # of repeatS and repeatT
    properties: Properties | None = None

    def element(self, container: str) -> str:
        words = []
        for pixel in self.pixels:
            value = 0
            for byte in pixel:
                value = value << 8 | byte
            words.append(f"0x{value:0{2 * self.components}X}")
        attrs = [f'containerField="{container}"',
                 f'image="{self.width} {self.height} {self.components} {" ".join(words)}"']
        for name, value in (("repeatS", self.repeat_s), ("repeatT", self.repeat_t)):
            if name in self.given:
                attrs.append(f'{name}="{"true" if value else "false"}"')
        body = self.properties.element() if self.properties else ""
        return f"<PixelTexture {' '.join(attrs)}>{body}</PixelTexture>"


def random_pixel(rng: random.Random, components: int) -> tuple:
    colours = 1 if components < 3 else 3
    pixel = [rng.choice(LEVELS) for _ in range(colours)]
    if components in (2, 4):
        pixel.append(rng.choice(ALPHAS))
    return tuple(pixel)


def random_properties(rng: random.Random) -> Properties:
    given = set()
    props = Properties()
    if rng.random() < 0.7:
        props.mode_s = rng.choice(BOUNDARY_MODES)
        given.add("boundaryModeS")
    if rng.random() < 0.7:
        props.mode_t = rng.choice(BOUNDARY_MODES)
        given.add("boundaryModeT")
    if rng.random() < 0.8:
        props.magnification = rng.choice(FILTER_CHOICES)
        given.add("magnificationFilter")
    if rng.random() < 0.7:
        props.minification = (props.magnification if rng.random() < 0.6
                              else rng.choice(FILTER_CHOICES))
        given.add("minificationFilter")
    if "CLAMP_TO_BOUNDARY" in (props.mode_s, props.mode_t) and rng.random() < 0.8:
        props.border = (*colour(rng), rng.choice([1.0, 1.0, 1.0, 0.5, 0.0]))
        given.add("borderColor")
    props.given = frozenset(given)
    return props


def random_texture(rng: random.Random, alpha: bool | None = None) -> Texture:
    """A small image; `alpha` asks for, or rules out, an alpha channel."""
    components = rng.choice([1, 2, 3, 3, 4, 4])
    if alpha is True and components in (1, 3):
        components += 1
    if alpha is False and components in (2, 4):
        components -= 1
    properties = random_properties(rng) if rng.random() < 0.65 else None
    # Where the browser chooses the filter the sample is known only if the four
    # pixels around it are equal, so most of those images double every pixel.
    chosen = (properties is not None and "magnificationFilter" in properties.given
              and FILTERS.get(properties.magnification) is not None)
    double = 2 if rng.random() < (0.3 if chosen else 0.85) else 1
    if double == 2 and not chosen and rng.random() < 0.5:
        double = 4
    limit = {1: 4, 2: 3, 4: 2}[double]
    across, up = rng.randint(1, limit), rng.randint(1, limit)
    logical = [random_pixel(rng, components) for _ in range(across * up)]
    if len(logical) > 1 and len(set(logical)) == 1:
        logical[-1] = tuple((b + 102) % 256 for b in logical[-1])
    width, height = across * double, up * double
    pixels = tuple(logical[(j // double) * across + i // double]
                   for j in range(height) for i in range(width))
    given = set()
    texture = Texture(width, height, components, pixels)
    for name in ("repeatS", "repeatT"):
        value = rng.random() < 0.6
        if not value or rng.random() < 0.4:
            given.add(name)
        else:
            value = True
        if name == "repeatS":
            texture.repeat_s = value
        else:
            texture.repeat_t = value
    texture.given = frozenset(given)
    texture.properties = properties
    return texture


@dataclass
class CoordinateTransform:
    """A TextureTransform node."""

    translation: tuple = (0.0, 0.0)
    rotation: float = 0.0
    center: tuple = (0.0, 0.0)
    scale: tuple = (1.0, 1.0)
    given: frozenset = frozenset()

    def element(self) -> str:
        values = {"translation": text(self.translation), "rotation": xm.fmt32(self.rotation),
                  "center": text(self.center), "scale": text(self.scale)}
        attrs = " ".join(f'{k}="{v}"' for k, v in values.items() if k in self.given)
        return f"<TextureTransform {attrs}/>"


def random_transform(rng: random.Random) -> CoordinateTransform:
    out, given = CoordinateTransform(), set()
    if rng.random() < 0.6:
        out.translation = (g(rng, -1, 1, 8), g(rng, -1, 1, 8))
        given.add("translation")
    if rng.random() < 0.5:
        out.rotation = g(rng, -3, 3, 32)
        given.add("rotation")
    if rng.random() < 0.5:
        out.center = (g(rng, -1, 1, 4), g(rng, -1, 1, 4))
        given.add("center")
    if rng.random() < 0.5:
        out.scale = rng.choice([(2.0, 2.0), (0.5, 1.0), (1.5, 0.5), (-1.0, 1.0), (2.0, 1.0),
                                (0.5, 0.5), (1.0, -1.5)])
        given.add("scale")
    if not given:
        out.translation = (0.25, 0.5)
        given.add("translation")
    out.given = frozenset(given)
    return out


@dataclass(frozen=True)
class Look:
    """Texture coordinates of a pixel: at its centre, around it, and one pixel on."""

    centre: tuple | None
    around: tuple           # the centre and four points MARGIN away from it
    right: tuple | None
    down: tuple | None

    def density(self, texture: Texture) -> float:
        """Texture pixels per screen pixel at this pixel."""
        if self.centre is None or self.right is None or self.down is None:
            return math.inf
        return max(math.hypot((other[0] - self.centre[0]) * texture.width,
                              (other[1] - self.centre[1]) * texture.height)
                   for other in (self.right, self.down))


def taps(mode: str, c: float, n: int, average: bool, broken: str | None):
    """The image columns (or rows) a coordinate reads, with their weights.

    A column is an index, BORDER for the border colour, or, where an average
    reaches beyond a clamped edge, ("past", index) under repeat FALSE and
    ("reach", index) under CLAMP, index being the edge pixel. None: left open.
    FLAG is the mode of a direction with repeat FALSE.
    """
    if broken == "repeat" and mode == "REPEAT":
        mode = "CLAMP_TO_EDGE"
    elif broken == "clamp" and mode in ("FLAG", "CLAMP", "CLAMP_TO_EDGE"):
        mode = "REPEAT"
    elif broken == "mirror" and mode == "MIRRORED_REPEAT":
        mode = "REPEAT"
    elif broken == "boundary" and mode == "CLAMP_TO_BOUNDARY":
        mode = "CLAMP_TO_EDGE"
    if mode == "MIRRORED_REPEAT":       # mirrored, then clamped as CLAMP_TO_EDGE
        c = c % 2.0
        if c > 1.0:
            c = 2.0 - c
        mode = "CLAMP_TO_EDGE"
    half = 0.5 / n
    if mode == "REPEAT":
        c -= math.floor(c)
    elif mode in ("FLAG", "CLAMP"):
        c = min(1.0, max(0.0, c))
    elif mode == "CLAMP_TO_EDGE":
        c = min(1.0 - half, max(half, c))
    else:
        # "Sufficiently outside": within half a pixel of the edge the table
        # does not say which of the two a nearest sample takes.
        if not average and (-half <= c < 0.0 or 1.0 < c <= 1.0 + half):
            return None
        c = min(1.0 + half, max(-half, c))
    location = c * n
    if broken == "texel-grid" and n > 1:
        location = c * (n - 1) + 0.5    # pixel centres at 0 and 1 instead of the image's edges

    def place(i: int):
        if 0 <= i < n:
            return i
        if mode == "REPEAT":
            return i % n
        if mode == "CLAMP_TO_BOUNDARY":
            return BORDER
        edge = 0 if i < 0 else n - 1
        if average and mode in ("FLAG", "CLAMP"):
            return ("past" if mode == "FLAG" else "reach", edge)
        return edge

    if not average:
        return [(place(math.floor(location)), 1.0)]
    first = math.floor(location - 0.5)
    weight = location - 0.5 - first
    out = [(place(first), 1.0 - weight)]
    if weight > 0.0:
        out.append((place(first + 1), weight))
    return out


def rotate2(v, angle: float):
    """v turned counterclockwise by `angle`."""
    c, s = math.cos(angle), math.sin(angle)
    return (v[0] * c - v[1] * s, v[0] * s + v[1] * c)


class TexturedFace(PixelModel):
    """One textured rectangle: where a texture is read, what it multiplies, what alpha does."""

    covers = {
        "PixelTexture": ("image", "repeatS", "repeatT", "textureProperties"),
        "TextureProperties": ("borderColor", "boundaryModeS", "boundaryModeT",
                              "magnificationFilter", "minificationFilter"),
        "TextureCoordinate": ("point",),
        "TextureTransform": ("center", "rotation", "scale", "translation"),
        "IndexedFaceSet": ("texCoord", "texCoordIndex", "color"),
        "Appearance": ("alphaCutoff", "alphaMode", "material", "texture", "textureTransform"),
        "Material": ("ambientTexture", "diffuseTexture", "emissiveTexture", "occlusionStrength",
                     "occlusionTexture", "shininessTexture", "specularTexture", "transparency"),
        "UnlitMaterial": ("emissiveTexture", "transparency"),
        "Color": ("color",),
        "ColorRGBA": ("color",),
    }
    rules = {
        "texel-grid": Rule(
            "18.2.3", "A coordinate C reads image location C x N in a direction N pixels long, "
            "so pixel i spans i / N to (i + 1) / N."),
        "image-rows": Rule(
            "5.3.6", "An SFImage lists its pixels left to right, bottom to top: the first is "
            "the lower left one, at s = 0, t = 0."),
        "image-intensity": Rule(
            "17.2.2.2", "A one- or two-component image is an intensity: red, green and blue "
            "are equal."),
        "image-bytes": Rule(
            "5.3.6", "A pixel value holds intensity then alpha, or red, green, blue then "
            "alpha, from its high byte down."),
        "opaque-without-alpha": Rule(
            "17.2.2.2", "A texture without an alpha channel has alpha 1."),
        "modulate": Rule(
            "17.2.2.3", "mixTexture multiplies the colour by the texture sample; a colour "
            "texture does not replace the material colour."),
        "texture-alpha": Rule("17.2.2.3", "mixTexture multiplies the alpha values too."),
        "appearance-texture": Rule(
            "12.2.5", "Appearance.texture is the diffuse texture of a Material, and the "
            "emissive texture of an unlit shape, whose material names none."),
        "material-texture": Rule(
            "17.2.2.5", "Material.diffuseTexture multiplies the diffuse parameter and "
            "UnlitMaterial.emissiveTexture the emissive parameter."),
        "material-texture-first": Rule(
            "12.2.5", "Where the material has a diffuseTexture or emissiveTexture, "
            "Appearance.texture is not used."),
        "emissive-texture": Rule(
            "17.2.2.5", "A Material's emissive term is emissiveColor x the emissiveTexture "
            "colour."),
        "specular-texture": Rule(
            "17.2.2.5", "The specular parameter is specularColor x the specularTexture colour."),
        "ambient-texture": Rule(
            "17.2.2.5", "The ambient parameter is multiplied by the ambientTexture colour."),
        "shininess-texture": Rule(
            "17.2.2.5", "The specular power is shininess x the shininessTexture alpha x 128."),
        "occlusion": Rule(
            "17.2.2.3", "The summed light contributions c become lerp(occlusionStrength, c, "
            "c x the occlusionTexture red); the emissive term is not occluded."),
        "vertex-colour": Rule(
            "17.2.2.3", "A Color or ColorRGBA node replaces the colour that the texture then "
            "multiplies."),
        "vertex-alpha": Rule(
            "17.2.2.3", "A ColorRGBA node replaces the alpha too; a Color node keeps "
            "1 - transparency."),
        "transparency": Rule(
            "17.2.2.5", "The alpha the texture multiplies is 1 - transparency."),
        "texcoord": Rule(
            "18.4.7", "A TextureCoordinate node gives the coordinate at each vertex."),
        "texcoord-index": Rule(
            "13.3.6", "texCoordIndex picks each vertex's coordinate from the TextureCoordinate "
            "node; without it coordIndex does."),
        "perspective": Rule(
            "18.2.3", "A coordinate belongs to a point of the surface, so between vertices it "
            "is linear over the face and not over the screen."),
        "default-longest": Rule(
            "13.3.6", "Without texture coordinates S runs 0 to 1 along the longest dimension "
            "of the local bounding box and T along the next longest."),
        "default-ratio": Rule(
            "13.3.6", "The default T ends at the ratio of the second longest dimension to the "
            "longest."),
        "default-tie": Rule(
            "13.3.6", "Equal dimensions are taken in the order X, Y, Z."),
        "transform": Rule(
            "18.4.10", "A TextureTransform in Appearance.textureTransform transforms the "
            "texture coordinates."),
        "transform-all": Rule(
            "12.2.4.2", "A texture in a material field with an empty mapping uses the first "
            "texture transformation, as Appearance.texture does."),
        "transform-order": Rule(
            "18.4.10", "The translation is applied first, then the rotation and the scale."),
        "transform-sense": Rule(
            "18.4.10", "A positive rotation turns the coordinates counterclockwise."),
        "repeat": Rule("18.2.3", "A repeated direction reads C - floor(C)."),
        "clamp": Rule(
            "18.2.3", "A direction that is not repeated clamps C to 0..1, so the edge pixel "
            "shows beyond the image."),
        "defaults": Rule(
            "18.4.6", "Fields the scene does not give take their defaults: repeatS and "
            "repeatT TRUE, boundaryModeS and boundaryModeT REPEAT, alphaCutoff 0.5, "
            "occlusionStrength 1."),
        "properties-override": Rule(
            "18.2.3", "A texture with a TextureProperties node ignores repeatS and repeatT "
            "and uses the boundary modes."),
        "mirror": Rule("18.4.9", "MIRRORED_REPEAT reverses every second repetition."),
        "nearest": Rule(
            "18.4.9", "NEAREST_PIXEL takes the texture pixel nearest the screen pixel's "
            "centre."),
        "filter-regime": Rule(
            "18.4.9", "magnificationFilter applies where a texture pixel covers more than a "
            "screen pixel, minificationFilter where it covers less."),
        "opaque": Rule("12.4.2", "alphaMode OPAQUE ignores the final alpha."),
        "mask": Rule(
            "12.4.2", "alphaMode MASK discards a fragment whose alpha is below the cutoff and "
            "draws the rest as opaque."),
        "mask-cutoff": Rule("12.4.2", "The MASK cutoff is alphaCutoff."),
        "blend": Rule(
            "12.4.2", "alphaMode BLEND mixes the fragment over what lies behind it in "
            "proportion to its alpha."),
        "transform-centre": Rule(
            "18.4.10", "The matrix equation is taken as written: after the translation the "
            "coordinates move by +center, turn and scale about the origin and move back by "
            "-center, so -center stays fixed; the prose says about the centre point"
            " (finding TEX-TRANSFORM-CENTRE).",
            "reading"),
        "transform-scale-last": Rule(
            "18.4.10", "The matrix equation and the numbered list scale after rotating; one "
            "sentence of the prose rotates after the scale.", "reading"),
        "ambient-textured": Rule(
            "17.2.2.5", "The ambient parameter uses the diffuse parameter, which carries the "
            "diffuse texture; 12.4.5 words it with diffuseColor.", "reading"),
        "average-bilinear": Rule(
            "18.4.9", "AVG_PIXEL weights the four closest texture pixels by their distance to "
            "the sample, bilinearly; the table says only a weighted average.", "reading"),
        "clamp-edge": Rule(
            "18.2.3", "With repeat FALSE and no TextureProperties node an average past the "
            "edge has only the edge pixel to read, so it shows that pixel; the clause does "
            "not say what lies beyond the image.", "reading"),
        "clamp-border": Rule(
            "18.4.9", "Under CLAMP an average reaches half a pixel past the edge and reads "
            "borderColor there: the table says only of CLAMP_TO_EDGE that a border texel is "
            "never sampled.", "reading"),
        "boundary": Rule(
            "18.4.9", "CLAMP_TO_BOUNDARY reads borderColor beyond the image; the table calls "
            "them border texels and borderWidth defaults to 0.", "reading"),
        "auto-blend": Rule(
            "12.4.2", "alphaMode AUTO with a transparency above 0 and no texture alpha is read "
            "as BLEND, the X3D 3 rendering the clause names.", "reading"),
    }

    # ---- configuration

    def configure(self, rng: random.Random) -> None:
        self._edges: dict = {}
        self.fov = g(rng, 0.5, 1.25, 16)
        self.eye = (g(rng, -1, 1, 8), g(rng, -1, 1, 8), g(rng, 3, 6, 8))
        self.view = IDENTITY if rng.random() < 0.4 else (*unit(rng), g(rng, -0.3, 0.3, 32))
        self.sky = colour(rng, 0.0, 0.5)
        while True:     # seen from its front, not too obliquely
            self.group = random_frame(rng, 0.5, 0.9, scales=(1.0, 1.0, 1.0, 0.5, 2.0))
            to_eye = xm.normalize(xm.sub(self.eye, self.group.point((0.0, 0.0, 0.0))))
            if xm.dot(self.group.direction((0.0, 0.0, 1.0)), to_eye) > 0.4:
                break

        # The rectangle, in the group's frame.
        scale = self.group.scale
        half_x = g(rng, 1.0, 4.0, 4)
        half_y = half_x if rng.random() < 0.3 else g(rng, 1.0, 4.0, 4)
        centre = (g(rng, -0.5, 0.5, 4), g(rng, -0.5, 0.5, 4))
        self.x0, self.x1 = (centre[0] - half_x) / scale, (centre[0] + half_x) / scale
        self.y0, self.y1 = (centre[1] - half_y) / scale, (centre[1] + half_y) / scale
        self.solid = rng.random() < 0.5

        # Texture coordinates of the four corners, linear over the rectangle.
        self.corners = None
        self.order = None           # where the TextureCoordinate node lists each corner
        if rng.random() < 0.7:
            dense = rng.random() < 0.06
            runs = [12.0, 16.0] if dense else [1.0, 1.0, 1.5, 2.0, 3.0, 0.5, -1.0, -2.0]
            k, m = rng.choice(runs), rng.choice(runs)
            a, b = rng.choice([((k, 0.0), (0.0, m))] * 5 + [((0.0, k), (m, 0.0))] * 2
                              + [((k, 0.5), (0.25, m))] * 2)
            c = (g(rng, -1, 1, 4), g(rng, -1, 1, 4)) if rng.random() < 0.6 else (0.0, 0.0)
            self.corners = (c, xm.add(c, a), xm.add(xm.add(c, a), b), xm.add(c, b))
            if rng.random() < 0.4:
                self.order = rng.sample(range(4), 4)
        self.transform = random_transform(rng) if rng.random() < 0.45 else None

        # Material and light.
        self.material = rng.choice(["phong"] * 5 + ["unlit"] * 3 + ["none"] * 2)
        self.diffuse = colour(rng, 0.25, 1.0)
        self.emissive = colour(rng, 0.125, 0.5) if rng.random() < 0.3 else (0.0, 0.0, 0.0)
        self.specular = colour(rng, 0.25, 1.0) if rng.random() < 0.4 else (0.0, 0.0, 0.0)
        self.shininess = rng.choice([g(rng, 1 / 64, 1.0, 64), 0.2, 0.0625])
        self.ambient = rng.choice([0.2, g(rng, 0.25, 1.0)])
        if self.material == "unlit":
            self.emissive = colour(rng, 0.25, 1.0)
        self.transparency = g(rng, 0.125, 0.875, 8) if rng.random() < 0.3 else 0.0
        normal = self.group.direction((0.0, 0.0, 1.0))
        while True:
            aim = tuple(round((-n + g(rng, -0.5, 0.5, 8)) * 16) / 16 for n in normal)
            if xm.norm(aim) > 0.3 and xm.dot(xm.normalize(aim), normal) < -0.3:
                break
        self.light_direction = aim
        self.light_colour = colour(rng, 0.5, 1.0)
        self.light_intensity = g(rng, 0.5, 1.0)
        self.light_ambient = g(rng, 0.25, 1.0) if rng.random() < 0.5 else 0.0

        # Textures: the one mixTexture takes, and those of the other parameters.
        place = rng.choice(["appearance"] * 4 + ["material"] * 3 + ["both"] * 2 + ["none"])
        if self.material == "none" and place != "none":
            place = "appearance"
        self.appearance_texture = random_texture(rng) if place in ("appearance", "both") else None
        self.material_texture = random_texture(rng) if place in ("material", "both") else None
        self.extra: dict[str, Texture] = {}
        self.occlusion_strength = 1.0
        self.occlusion_strength_given = False
        if self.material == "phong":
            for role in EXTRA_ROLES:
                if rng.random() < 0.2:
                    self.extra[role] = random_texture(
                        rng, alpha=True if role == "shininess" else None)
            if "emissive" in self.extra and not any(self.emissive):
                self.emissive = colour(rng, 0.25, 0.75)
            if ("specular" in self.extra or "shininess" in self.extra) and not any(self.specular):
                self.specular = colour(rng, 0.25, 1.0)
            if "ambient" in self.extra and not self.light_ambient:
                self.light_ambient = g(rng, 0.5, 1.0)
            if "occlusion" in self.extra and rng.random() < 0.5:
                self.occlusion_strength = g(rng, 0.25, 1.0, 4)
                self.occlusion_strength_given = True

        # A colour node: one colour at every vertex, with or without alpha.
        self.vertex = None
        pick = rng.random()
        if pick < 0.15:
            self.vertex = colour(rng, 0.25, 1.0)
        elif pick < 0.3:
            self.vertex = (*colour(rng, 0.25, 1.0), rng.choice([0.25, 0.5, 0.75, 1.0]))

        self.alpha_mode = rng.choice([None] * 6 + ["OPAQUE"] * 3 + ["MASK"] * 5 + ["BLEND"] * 5)
        self.cutoff = g(rng, 0.125, 0.875, 8)
        self.cutoff_given = rng.random() < 0.5

        self.samples = sorted({(rng.randrange(3, SIZE - 3), rng.randrange(3, SIZE - 3))
                               for _ in range(28)})

    # ---- the scene

    def textures(self) -> list[Texture]:
        return [t for t in (self.appearance_texture, self.material_texture, *self.extra.values())
                if t is not None]

    def appearance(self) -> str:
        parts, attrs = [], []
        if self.alpha_mode is not None:
            attrs.append(f'alphaMode="{self.alpha_mode}"')
        if self.cutoff_given:
            attrs.append(f'alphaCutoff="{xm.fmt32(self.cutoff)}"')
        transparency = (f' transparency="{xm.fmt32(self.transparency)}"'
                        if self.transparency else "")
        if self.material == "unlit":
            body = (self.material_texture.element("emissiveTexture")
                    if self.material_texture else "")
            parts.append(f'<UnlitMaterial emissiveColor="{text(self.emissive)}"{transparency}>'
                         f"{body}</UnlitMaterial>")
        elif self.material == "phong":
            body = [self.material_texture.element("diffuseTexture")] if self.material_texture \
                else []
            body += [self.extra[role].element(f"{role}Texture") for role in EXTRA_ROLES
                     if role in self.extra]
            strength = (f' occlusionStrength="{xm.fmt32(self.occlusion_strength)}"'
                        if self.occlusion_strength_given else "")
            parts.append(
                f'<Material diffuseColor="{text(self.diffuse)}" '
                f'emissiveColor="{text(self.emissive)}" specularColor="{text(self.specular)}" '
                f'shininess="{xm.fmt32(self.shininess)}" '
                f'ambientIntensity="{xm.fmt32(self.ambient)}"{transparency}{strength}>'
                f'{"".join(body)}</Material>')
        if self.appearance_texture:
            parts.append(self.appearance_texture.element("texture"))
        if self.transform:
            parts.append(self.transform.element())
        if not parts and not attrs:
            return ""
        return f'<Appearance {" ".join(attrs)}>{"".join(parts)}</Appearance>'

    def geometry(self) -> str:
        x0, x1, y0, y1 = (xm.fmt32(v) for v in (self.x0, self.x1, self.y0, self.y1))
        attrs = ['coordIndex="0 1 2 3 -1"', f'solid="{"true" if self.solid else "false"}"']
        parts = [f'<Coordinate point="{x0} {y0} 0 {x1} {y0} 0 {x1} {y1} 0 {x0} {y1} 0"/>']
        if self.corners is not None:
            listed = self.corners
            if self.order is not None:
                listed = [self.corners[k] for k in self.order]
                index = " ".join(str(self.order.index(k)) for k in range(4))
                attrs.append(f'texCoordIndex="{index} -1"')
            points = " ".join(text(p) for p in listed)
            parts.append(f'<TextureCoordinate point="{points}"/>')
        if self.vertex is not None:
            node = "Color" if len(self.vertex) == 3 else "ColorRGBA"
            parts.append(f'<{node} color="{text(self.vertex * 4)}"/>')
        return f'<IndexedFaceSet {" ".join(attrs)}>{"".join(parts)}</IndexedFaceSet>'

    def scene(self) -> str:
        light = ""
        if self.material == "phong":
            light = (f'<DirectionalLight global="true" direction="{text(self.light_direction)}" '
                     f'color="{text(self.light_colour)}" '
                     f'intensity="{xm.fmt32(self.light_intensity)}" '
                     f'ambientIntensity="{xm.fmt32(self.light_ambient)}"/>')
        return (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Full" version="4.0">\n<Scene>\n'
            '<NavigationInfo type=\'"NONE"\' headlight="false"/>\n'
            f'<Viewpoint position="{text(self.eye)}" orientation="{text(self.view)}" '
            f'fieldOfView="{xm.fmt32(self.fov)}"/>\n'
            f'<Background skyColor="{text(self.sky)}"/>\n{light}\n'
            f"{self.group.open_tag()}<Shape>{self.appearance()}{self.geometry()}</Shape>"
            "</Transform>\n</Scene>\n</X3D>\n")

    def pixels(self) -> list[tuple[int, int]]:
        return self.samples

    # ---- geometry of a pixel

    def ray(self, x: float, y: float):
        """The world direction through image position (x, y), rows from the top."""
        t = math.tan(self.fov / 2)
        return xm.normalize(turn(self.view, (((x / SIZE) * 2 - 1) * t,
                                             (1 - (y / SIZE) * 2) * t, -1.0)))

    def on_plane(self, x: float, y: float):
        """(world point, face x, face y) where the ray meets the face's plane, or None."""
        direction = self.ray(x, y)
        origin = self.group.point((0.0, 0.0, 0.0))
        normal = self.group.direction((0.0, 0.0, 1.0))
        denominator = xm.dot(direction, normal)
        if abs(denominator) < 1e-9:
            return None
        s = xm.dot(xm.sub(origin, self.eye), normal) / denominator
        if s <= 0:
            return None
        point = xm.add(self.eye, xm.scale(direction, s))
        px, py, _ = self.group.local(point)
        return point, px, py

    def hit(self, x: float, y: float):
        """The world point of the rectangle the ray meets, or None for the background."""
        found = self.on_plane(x, y)
        if found is None:
            return None
        point, px, py = found
        if not (self.x0 < px < self.x1 and self.y0 < py < self.y1):
            return None
        return point

    def near_an_edge(self, x: int, y: int) -> bool:
        """Whether geometry coverage changes within a pixel and a half of this one."""
        key = (x, y, self.eye, self.view, self.fov, self.group, self.x0, self.x1, self.y0, self.y1)
        if key not in self._edges:
            centre = self.hit(x + 0.5, y + 0.5)
            self._edges[key] = any(
                (self.hit(x + 0.5 + dx, y + 0.5 + dy) is None) != (centre is None)
                for dx in (-1.5, 0.0, 1.5) for dy in (-1.5, 0.0, 1.5))
        return self._edges[key]

    # ---- texture coordinates: 13.3.6, 18.4.7, 18.4.10

    def default_coordinates(self, u: float, v: float, broken: str | None):
        width, height = self.x1 - self.x0, self.y1 - self.y0
        along_x = width >= height
        if broken == "default-tie" and width == height:
            along_x = False
        if broken == "default-longest":
            along_x = True
        ratio = height / width if along_x else width / height
        if broken == "default-ratio":
            ratio = 1.0
        return (u, v * ratio) if along_x else (v, u * ratio)

    def corner_coordinates(self, broken: str | None):
        """The coordinate at each corner, in vertex order."""
        if self.corners is None or broken == "texcoord":
            return [self.default_coordinates(u, v, broken)
                    for u, v in ((0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0))]
        if self.order is not None and broken == "texcoord-index":
            return [self.corners[k] for k in self.order]    # the list read in vertex order
        return list(self.corners)

    def screen_linear(self, x: float, y: float, corners):
        """The coordinate a renderer interpolating over the screen would show."""
        screen = []
        t = math.tan(self.fov / 2)
        for lx, ly in ((self.x0, self.y0), (self.x1, self.y0), (self.x1, self.y1),
                       (self.x0, self.y1)):
            p = turn(self.view, xm.sub(self.group.point((lx, ly, 0.0)), self.eye), inverse=True)
            if -p[2] < 0.05:
                return None
            screen.append(((p[0] / -p[2] / t + 1) / 2 * SIZE, (1 - p[1] / -p[2] / t) / 2 * SIZE))
        best = None
        for tri in ((0, 1, 2), (0, 2, 3)):
            (ax, ay), (bx, by), (cx, cy) = (screen[k] for k in tri)
            area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
            if abs(area) < 1e-9:
                continue
            wb = ((x - ax) * (cy - ay) - (cx - ax) * (y - ay)) / area
            wc = ((bx - ax) * (y - ay) - (x - ax) * (by - ay)) / area
            weights = (1 - wb - wc, wb, wc)
            if best is None or min(weights) > min(best[1]):
                best = (tri, weights)
        if best is None:
            return None
        tri, weights = best
        return tuple(sum(w * corners[k][axis] for k, w in zip(tri, weights)) for axis in (0, 1))

    def transformed(self, coordinate, broken: str | None):
        """Tc' = -C x S x R x C x T x Tc of 18.4.10."""
        transform = self.transform
        if transform is None or broken == "transform":
            return coordinate
        t, c, s = transform.translation, transform.center, transform.scale
        angle = transform.rotation if broken != "transform-sense" else -transform.rotation
        if broken == "transform-centre":
            c = (-c[0], -c[1])
        q = xm.add(coordinate, c) if broken == "transform-order" else \
            xm.add(xm.add(coordinate, t), c)
        if broken == "transform-scale-last":
            q = rotate2((q[0] * s[0], q[1] * s[1]), angle)
        else:
            q = rotate2(q, angle)
            q = (q[0] * s[0], q[1] * s[1])
        q = xm.sub(q, c)
        return xm.add(q, t) if broken == "transform-order" else q

    def coordinates(self, x: float, y: float, broken: str | None):
        """(untransformed, transformed) texture coordinates at an image position."""
        found = self.on_plane(x, y)
        if found is None:
            return None
        _, px, py = found
        corners = self.corner_coordinates(broken)
        raw = None
        if broken == "perspective":
            raw = self.screen_linear(x, y, corners)
        if raw is None:
            u, v = (px - self.x0) / (self.x1 - self.x0), (py - self.y0) / (self.y1 - self.y0)
            weights = ((1 - u) * (1 - v), u * (1 - v), u * v, (1 - u) * v)
            raw = tuple(sum(w * corner[axis] for w, corner in zip(weights, corners))
                        for axis in (0, 1))
        return raw, self.transformed(raw, broken)

    def look(self, x: int, y: int, broken: str | None, plain: bool = False) -> Look:
        """The coordinates around a pixel; `plain` leaves the TextureTransform out."""
        cx, cy = x + 0.5, y + 0.5
        which = 0 if plain else 1

        def at(dx: float, dy: float):
            found = self.coordinates(cx + dx, cy + dy, broken)
            return None if found is None else found[which]

        around = tuple(at(dx, dy) for dx, dy in ((0.0, 0.0), (-MARGIN, -MARGIN), (MARGIN, -MARGIN),
                                                 (-MARGIN, MARGIN), (MARGIN, MARGIN)))
        return Look(around[0], around, at(1.0, 0.0), at(0.0, 1.0))

    # ---- sampling: 18.2.3, 18.4.9

    def texel(self, texture: Texture, i: int, j: int, broken: str | None):
        """The (r, g, b, a) of an image pixel, column i and row j from the lower left."""
        if broken == "image-rows":
            j = texture.height - 1 - j
        values = [b / 255.0 for b in texture.pixels[j * texture.width + i]]
        if broken == "image-bytes":
            values.reverse()
        if texture.components < 3:
            intensity = values[0]
            rgb = (intensity, intensity, intensity) if broken != "image-intensity" \
                else (intensity, 0.0, 0.0)
        else:
            rgb = tuple(values[:3])
        if texture.components in (2, 4):
            alpha = values[-1]
        else:
            alpha = 1.0 if broken != "opaque-without-alpha" else 0.5
        return (*rgb, alpha)

    def modes(self, texture: Texture, broken: str | None) -> tuple[str, str]:
        props = texture.properties
        if props is not None and broken != "properties-override":
            default = "REPEAT" if broken != "defaults" else "CLAMP_TO_EDGE"
            return (props.mode_s if "boundaryModeS" in props.given else default,
                    props.mode_t if "boundaryModeT" in props.given else default)
        out = []
        for name, value in (("repeatS", texture.repeat_s), ("repeatT", texture.repeat_t)):
            if broken == "defaults" and name not in texture.given:
                value = False
            out.append("REPEAT" if value else "FLAG")
        return out[0], out[1]

    def fetch(self, texture: Texture, coordinate, average: bool, broken: str | None):
        mode_s, mode_t = self.modes(texture, broken)
        columns = taps(mode_s, coordinate[0], texture.width, average, broken)
        rows = taps(mode_t, coordinate[1], texture.height, average, broken)
        if columns is None or rows is None:
            return None
        border = texture.properties.border if texture.properties else (0.0, 0.0, 0.0, 0.0)
        total = [0.0, 0.0, 0.0, 0.0]
        for column, wc in columns:
            for row, wr in rows:
                kinds = {key[0] for key in (column, row) if isinstance(key, tuple)}
                if column == BORDER or row == BORDER:
                    value = border
                elif "reach" in kinds and broken != "clamp-border":
                    value = border
                elif "past" in kinds and broken == "clamp-edge":
                    value = (0.0, 0.0, 0.0, 0.0)    # a transparent black border instead
                else:
                    i = column[1] if isinstance(column, tuple) else column
                    j = row[1] if isinstance(row, tuple) else row
                    value = self.texel(texture, i, j, broken)
                for k in range(4):
                    total[k] += wc * wr * value[k]
        return tuple(total)

    def filter(self, texture: Texture, density: float, broken: str | None) -> str | None:
        """nearest, average, or None where the table leaves the filter to the browser."""
        props = texture.properties
        if props is None:
            return None
        larger = FILTERS.get(props.magnification) if "magnificationFilter" in props.given else None
        smaller = FILTERS.get(props.minification) if "minificationFilter" in props.given else None
        if broken == "filter-regime":
            larger, smaller = smaller, larger
        if density <= MAGNIFIED:
            kind = larger
        elif density >= MINIFIED:
            kind = smaller
        else:
            kind = larger if larger == smaller else None
        if broken == "nearest" and kind == "nearest":
            return "average"
        if broken == "average-bilinear" and kind == "average":
            return "nearest"
        return kind

    def sample(self, texture: Texture, look: Look, broken: str | None):
        """textureSample of 17.2.2.3: ((r, g, b, a), smooth), or None where it is left open.

        `smooth` says the sample varies within the pixel.
        """
        if look.centre is None:
            return None
        density = look.density(texture)
        kind = self.filter(texture, density, broken)
        if kind == "average":
            value = self.fetch(texture, look.centre, True, broken)
            return None if value is None else (value, True)
        if any(c is None for c in look.around):
            return None
        near = [self.fetch(texture, c, False, broken) for c in look.around]
        if near[0] is None or any(n != near[0] for n in near):
            return None             # a texel edge crosses the pixel's centre
        if kind == "nearest":
            return near[0], False
        # The browser chooses the filter, and where the texture is not clearly
        # enlarged it may read mipmaps: the sample is known only where the
        # nearest pixel and the average of its neighbours agree.
        if density > MAGNIFIED:
            return None
        average = self.fetch(texture, look.centre, True, broken)
        if average is None:
            return None
        def apart(value) -> bool:
            return max(abs(a - b) for a, b in zip(value, near[0])) > 0.25 / 255

        if apart(average):
            # The other reading of repeat FALSE commits to what it mixes in
            # where this one shows the edge pixel.
            if broken == "clamp-edge" and not apart(self.fetch(texture, look.centre, True, None)):
                return average, True
            return None
        return near[0], False

    # ---- 17.2.2.3 to 17.2.2.5

    def mixed_texture(self, broken: str | None) -> Texture | None:
        """The texture mixTexture takes: the material's own, else Appearance.texture."""
        own = self.material_texture if broken != "material-texture" else None
        shared = self.appearance_texture if broken != "appearance-texture" else None
        if broken == "material-texture-first" and shared is not None:
            return shared
        return own if own is not None else shared

    def fragment(self, x: int, y: int, point, broken: str | None):
        """(rgb, alpha, smooth) of the fragment before alphaMode, or None."""
        looks: dict[bool, Look] = {}

        def read(texture: Texture | None, own: bool):
            if texture is None:
                return WHITE, False
            plain = broken == "transform-all" and own
            if plain not in looks:
                looks[plain] = self.look(x, y, broken, plain)
            return self.sample(texture, looks[plain], broken)

        alpha = 1.0 - (self.transparency if broken != "transparency" else 0.0)
        if self.material == "none":
            alpha = 1.0
        base = {"none": (1.0, 1.0, 1.0), "unlit": self.emissive, "phong": self.diffuse}[
            self.material]
        if self.vertex is not None:
            if broken != "vertex-colour":
                base = self.vertex[:3]
            if len(self.vertex) == 4 and broken != "vertex-alpha":
                alpha = self.vertex[3]
        texture = self.mixed_texture(broken)
        found = read(texture, texture is not None and texture is self.material_texture)
        if found is None:
            return None
        sample, smooth = found
        if broken == "modulate" and texture is not None and texture.components >= 3:
            mixed = sample[:3]
        else:
            mixed = tuple(b * s for b, s in zip(base, sample))
        if broken != "texture-alpha":
            alpha *= sample[3]
        if self.material != "phong":
            return mixed, alpha, smooth

        values = {}
        for role in EXTRA_ROLES:
            found = read(self.extra.get(role) if broken != f"{role}-texture" else None, True)
            if found is None:
                return None
            values[role] = found[0]
            smooth = smooth or found[1]
        ambient_colour = mixed if broken != "ambient-textured" else base
        ambient = tuple(self.ambient * c * a for c, a in zip(ambient_colour, values["ambient"]))
        emissive = tuple(c * e for c, e in zip(self.emissive, values["emissive"]))
        specular = tuple(c * s for c, s in zip(self.specular, values["specular"]))
        power = self.shininess * values["shininess"][3] * 128.0

        normal = self.group.direction((0.0, 0.0, 1.0))
        to_light = xm.scale(xm.normalize(self.light_direction), -1.0)
        to_viewer = xm.normalize(xm.sub(self.eye, point))
        n_dot_l = max(0.0, xm.dot(normal, to_light))
        halfway = xm.add(to_light, to_viewer)
        n_dot_h = 0.0
        if xm.norm(halfway) > 1e-12:
            n_dot_h = max(0.0, xm.dot(normal, xm.normalize(halfway)))
        if n_dot_h == 0.0 and power == 0.0:
            if any(specular):
                return None         # 0 to the power 0: the equation gives no value
            shine = 0.0
        else:
            shine = n_dot_h ** power
        strength = self.occlusion_strength
        if broken == "defaults" and not self.occlusion_strength_given:
            strength = 0.5
        occluded = 1.0
        if "occlusion" in self.extra and broken != "occlusion-texture":
            occluded = 1.0 - strength + strength * values["occlusion"][0]
        total = []
        for c in range(3):
            lit = self.light_colour[c] * (
                self.light_ambient * ambient[c]
                + self.light_intensity * mixed[c] * n_dot_l
                + self.light_intensity * specular[c] * shine)
            if broken == "occlusion":       # the emissive term occluded with the rest
                total.append((emissive[c] + lit) * occluded)
            else:
                total.append(emissive[c] + lit * occluded)
        return tuple(total), alpha, smooth

    # ---- 12.4.2

    def alpha_is_transparency_alone(self) -> bool:
        """Whether nothing but Material.transparency can lower the alpha."""
        if self.vertex is not None and len(self.vertex) == 4:
            return False
        texture = self.mixed_texture(None)
        return texture is None or texture.components in (1, 3)

    def composite(self, rgb, alpha: float, smooth: bool, broken: str | None):
        def over():
            if max(rgb) > 1.0:
                return None         # clamped before or after the blend: not stated
            return tuple(c * alpha + s * (1.0 - alpha) for c, s in zip(rgb, self.sky))

        mode = self.alpha_mode or "AUTO"
        if mode == "AUTO":
            if alpha >= 1.0 - 1e-9:
                return rgb          # OPAQUE, MASK and BLEND agree
            if not self.alpha_is_transparency_alone() or abs(
                    alpha - (1.0 - self.transparency)) > 1e-9:
                return None         # the browser picks the treatment
            return over() if broken != "auto-blend" else rgb
        if mode == "OPAQUE":
            return rgb if broken != "opaque" else over()
        if mode == "BLEND":
            return over() if broken != "blend" else rgb
        if broken == "mask":
            return rgb
        cutoff = self.cutoff if self.cutoff_given else 0.5
        if broken == "mask-cutoff" and self.cutoff_given:
            cutoff = 0.5 if self.cutoff != 0.5 else 0.25
        if broken == "defaults" and not self.cutoff_given:
            cutoff = 0.25
        if abs(alpha - cutoff) < (0.012 if smooth else 1e-3):
            return None
        return rgb if alpha >= cutoff else self.sky

    def colour(self, x: int, y: int, broken: str | None = None):
        if self.near_an_edge(x, y):
            return None
        point = self.hit(x + 0.5, y + 0.5)
        if point is None:
            return self.sky
        found = self.fragment(x, y, point, broken)
        if found is None:
            return None
        return self.composite(*found, broken)

    # ---- shrinking

    def simpler(self) -> list["TexturedFace"]:
        out: list[TexturedFace] = []

        def variant(change) -> None:
            other = copy.deepcopy(self)
            change(other)
            out.append(other)

        for role in self.extra:
            variant(lambda o, role=role: o.extra.pop(role))
        if self.transform:
            variant(lambda o: setattr(o, "transform", None))
        if self.vertex is not None:
            variant(lambda o: setattr(o, "vertex", None))
        if self.alpha_mode != "OPAQUE":
            variant(lambda o: setattr(o, "alpha_mode", "OPAQUE"))
        if self.transparency:
            variant(lambda o: setattr(o, "transparency", 0.0))
        if self.appearance_texture and self.material_texture:
            variant(lambda o: setattr(o, "appearance_texture", None))
            variant(lambda o: setattr(o, "material_texture", None))
        if self.material == "phong":
            def unlit(o):
                o.material, o.extra, o.emissive = "unlit", {}, o.diffuse
            variant(unlit)
        if self.corners is not None:
            if self.order is not None:
                variant(lambda o: setattr(o, "order", None))
            def default(o):
                o.corners, o.order = None, None
            variant(default)
        for name in ("appearance_texture", "material_texture"):
            texture = getattr(self, name)
            if texture is None:
                continue
            if texture.properties is not None:
                variant(lambda o, name=name: setattr(getattr(o, name), "properties", None))
            if texture.given:
                def repeated(o, name=name):
                    t = getattr(o, name)
                    t.repeat_s, t.repeat_t, t.given = True, True, frozenset()
                variant(repeated)
        if self.view != IDENTITY:
            variant(lambda o: setattr(o, "view", IDENTITY))
        if not self.group.trivial:
            def flat(o):
                s = o.group.scale
                o.x0, o.x1, o.y0, o.y1 = o.x0 * s, o.x1 * s, o.y0 * s, o.y1 * s
                o.group = Frame()
            variant(flat)
        if len(self.samples) > 1:
            variant(lambda o: setattr(o, "samples", o.samples[:len(o.samples) // 2]))
            variant(lambda o: setattr(o, "samples", o.samples[len(o.samples) // 2:]))
        return out


MODELS = [TexturedFace]

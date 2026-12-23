"""Which texture coordinates and transform each material texture uses (12.2.4).

A quad seen from the front with a Material, PhysicalMaterial or UnlitMaterial.
Every texture field of the material may hold a 2 x 2 image, sampled at the
nearest pixel, with a mapping name that matches one, several or none of the
coordinate nodes in the geometry's texCoord and of the transforms in
Appearance.textureTransform. Coordinate sets are linear over the quad and
differ in offset, density and quarter turns, so each picks another pixel of
the image, and for a normal texture other tangents.
"""

from __future__ import annotations

import copy
import random

from . import x3dmath as xm
from .framework import Rule
from .lighting import colour, g, text
from .pbr import decode_srgb, encode_srgb, physical_light
from .pixels import PixelModel
from .texture_descriptors import (CORNERS, DISTANCE, pick, pixel_position, quad, rotate_quarter,
                                  scene, tile)

SLOTS = {
    "Material": ("diffuse", "ambient", "emissive", "normal", "occlusion", "shininess", "specular"),
    "PhysicalMaterial": ("base", "emissive", "metallicRoughness", "normal", "occlusion"),
    "UnlitMaterial": ("emissive", "normal"),
}
# The texture Appearance.texture stands in for (12.2.5).
MAIN = {"Material": "diffuse", "PhysicalMaterial": "base", "UnlitMaterial": "emissive"}
NAMES = ("", "a", "b", "c")
WHITE = (1.0, 1.0, 1.0)
MARGIN = 0.02


class CoordinateSet:
    """A named TextureCoordinate, or a TextureCoordinateGenerator of the vertex positions."""

    def __init__(self, rng: random.Random):
        self.name = rng.choice(NAMES)
        self.generated = rng.random() < 0.2
        self.turn = 0 if self.generated else rng.randrange(4)
        self.density = 1.0 if self.generated else rng.choice((0.25, 0.5, 0.75))
        self.offset = (0.0, 0.0) if self.generated else (g(rng, -1, 1, 8), g(rng, -1, 1, 8))

    def at(self, x: float, y: float):
        return xm.add(xm.scale(rotate_quarter(x, y, self.turn), self.density), self.offset)

    def element(self) -> str:
        if self.generated:
            return f'<TextureCoordinateGenerator mode="COORD" mapping="{self.name}"/>'
        points = text(c for x, y in CORNERS for c in self.at(x, y))
        return f'<TextureCoordinate mapping="{self.name}" point="{points}"/>'


class NamedTransform:
    def __init__(self, rng: random.Random):
        self.name = rng.choice(NAMES)
        self.move = rng.choice(((0.5, 0.0), (0.0, 0.5), (0.5, 0.5), (0.25, 0.75)))

    def element(self) -> str:
        return f'<TextureTransform mapping="{self.name}" translation="{text(self.move)}"/>'


def random_image(rng: random.Random, slot: str) -> tuple:
    if slot == "normal":        # leaning towards the four corners, always facing out
        return tuple(rng.sample(((192, 160, 224), (64, 160, 224), (64, 96, 224), (192, 96, 224)), 4))
    levels = (160, 192, 224, 255) if slot == "metallicRoughness" else (64, 128, 192, 255)
    while True:
        image = tuple(tuple(rng.choice(levels) for _ in range(3)) for _ in range(4))
        if len(set(image)) == 4:
            return image


class MaterialTextureMapping(PixelModel):
    """The coordinates and transform behind each xxxTexture of a material."""

    covers = {
        **{node: tuple(f"{slot}TextureMapping" for slot in slots) for node, slots in SLOTS.items()},
        "TextureCoordinate": ("mapping",),
        "TextureCoordinateGenerator": ("mapping",),
        "TextureTransform": ("mapping",),
        "MultiTextureCoordinate": ("texCoord",),
        "MultiTextureTransform": ("textureTransform",),
    }
    covers["Material"] += ("normalTexture", "normalScale")
    covers["UnlitMaterial"] += ("normalTexture", "normalScale")
    rules = {
        "coordinates": Rule(
            "12.2.4.1", "A texture with a mapping name uses the first coordinate node on the "
            "texCoord list with that name."),
        "coordinates-duplicate": Rule(
            "12.2.4.1", "Of several coordinate nodes with the name, the first on the list is used."),
        "coordinates-empty": Rule(
            "12.2.4.1", "An empty mapping uses the first coordinate node on the list, whatever "
            "its name: two empty names do not make a match."),
        "coordinates-missing": Rule(
            "12.2.4.1", "A mapping that matches no coordinate node is taken as empty."),
        "transform": Rule(
            "12.2.4.2", "A texture with a mapping name uses the first transform with that name."),
        "transform-duplicate": Rule(
            "12.2.4.2", "Of several transforms with the name, the first on the list is used."),
        "transform-empty": Rule(
            "12.2.4.2", "An empty mapping uses the first transform on the list, whatever its name."),
        "transform-missing": Rule(
            "12.2.4.2", "A mapping that matches no transform is taken as empty."),
        "appearance-texture": Rule(
            "12.2.5", "Appearance.texture, standing in for the material's texture, ignores the "
            "material's mapping name and uses the first coordinates and transform."),
        "tangents": Rule(
            "12.3.4", "A normal texture's X and Y run along the U and V of the coordinates that "
            "texture uses."),
        "normal-scale": Rule(
            "12.3.4", "normalScale multiplies the X and Y of each normal of the texture."),
        "unlit-normal": Rule(
            "12.4.10", "A normal texture leaves an unlit shape's colour alone."),
    } | {
        f"{slot}-mapping": Rule(
            "12.2.4", f"{slot}TextureMapping names the coordinates and transform of {slot}Texture.")
        for slot in dict.fromkeys(slot for slots in SLOTS.values() for slot in slots)
    }

    def configure(self, rng: random.Random) -> None:
        self.material = rng.choice(("Material", "Material", "PhysicalMaterial", "PhysicalMaterial",
                                    "UnlitMaterial"))
        self.sets = [CoordinateSet(rng) for _ in range(rng.choice((1, 2, 3, 3)))]
        self.transforms = [NamedTransform(rng) for _ in range(rng.choice((0, 0, 1, 2, 3)))]
        self.images, self.mappings = {}, {}
        main = MAIN[self.material]
        for slot in SLOTS[self.material]:
            if rng.random() < (0.7 if slot == main else 0.4):
                self.images[slot] = random_image(rng, slot)
            if rng.random() < 0.75:
                self.mappings[slot] = rng.choice((*NAMES, "missing"))
        self.appearance = random_image(rng, main) if rng.random() < 0.5 else None
        self.normal_scale = rng.choice((0.5, 1.0, 1.5))
        self.main = colour(rng, 0.375, 0.875)
        self.emissive = colour(rng, 0.125, 0.375)
        self.specular = colour(rng, 0.25, 0.75)
        self.ambient = g(rng, 0.25, 0.75)
        # 17.2.2.6 gives a physical material no ambient term.
        self.light_ambient = g(rng, 0.25, 0.75) if self.material == "Material" else 0.0
        self.shininess = g(rng, 0.0625, 0.25, 64)
        self.metallic, self.roughness = g(rng, 0.25, 0.875), g(rng, 0.75, 1.0)
        self.light = rng.choice(((0.25, 0.5, 1.0), (-0.5, 0.25, 1.0), (0.5, -0.25, 1.0)))

    # ---- the scene

    def scene(self) -> str:
        fields = {f"{slot}TextureMapping": name for slot, name in self.mappings.items()}
        fields["normalScale"] = self.normal_scale
        if self.material == "Material":
            fields |= {"diffuseColor": text(self.main), "emissiveColor": text(self.emissive),
                       "specularColor": text(self.specular), "ambientIntensity": self.ambient,
                       "shininess": self.shininess}
        elif self.material == "PhysicalMaterial":
            fields |= {"baseColor": text(self.main), "emissiveColor": text(self.emissive),
                       "metallic": self.metallic, "roughness": self.roughness}
        else:
            fields["emissiveColor"] = text(self.main)
        attrs = " ".join(f'{name}="{value}"' for name, value in fields.items())
        textures = "".join(self.image_element(slot, image) for slot, image in self.images.items())
        appearance = f"<{self.material} {attrs}>{textures}</{self.material}>"
        if self.appearance:
            appearance += tile("texture", self.appearance)
        appearance += self.listed("MultiTextureTransform", self.transforms)
        light = (f'<DirectionalLight direction="{text(xm.scale(self.light, -1))}" '
                 f'ambientIntensity="{self.light_ambient}"/>')
        return scene(light + quad(appearance, extra_geometry=self.listed(
            "MultiTextureCoordinate", self.sets)))

    @staticmethod
    def image_element(slot: str, image) -> str:
        if slot != "shininess":
            return tile(f"{slot}Texture", image)
        # Shininess reads alpha (17.2.2.5).
        words = " ".join(f"0x{r << 24 | g << 16 | b << 8 | r:08X}" for r, g, b in image)
        return (f'<PixelTexture containerField="shininessTexture" image="2 2 4 {words}">'
                '<TextureProperties minificationFilter="NEAREST_PIXEL" '
                'magnificationFilter="NEAREST_PIXEL"/></PixelTexture>')

    @staticmethod
    def listed(node: str, items) -> str:
        """One item stands for itself, several go under the Multi node."""
        inner = "".join(item.element() for item in items)
        return inner if len(items) < 2 else f"<{node}>{inner}</{node}>"

    def pixels(self):
        return [(x, y) for y in (14, 25, 38, 49) for x in (13, 26, 37, 50)]

    def simpler(self) -> list[MaterialTextureMapping]:
        out = []

        def variant(**changes):
            other = copy.copy(self)
            for name, value in changes.items():
                setattr(other, name, value)
            out.append(other)

        for slot in self.images:
            variant(images={k: v for k, v in self.images.items() if k != slot})
        for slot in self.mappings:
            variant(mappings={k: v for k, v in self.mappings.items() if k != slot})
        if self.appearance:
            variant(appearance=None)
        for i in range(len(self.sets) if len(self.sets) > 1 else 0):
            variant(sets=self.sets[:i] + self.sets[i + 1:])
        for i in range(len(self.transforms)):
            variant(transforms=self.transforms[:i] + self.transforms[i + 1:])
        return out

    # ---- the prediction

    @staticmethod
    def choose(items, mapping: str, kind: str, broken: str | None):
        """The node on a list that a mapping name selects."""
        named = [item for item in items if item.name == mapping]
        if not mapping:
            return named[0] if broken == f"{kind}-empty" and named else items[0]
        if not named:
            return items[-1] if broken == f"{kind}-missing" else items[0]
        if broken == kind:
            return items[0]
        return named[-1] if broken == f"{kind}-duplicate" else named[0]

    def coordinates(self, mapping: str, broken: str | None) -> CoordinateSet:
        return self.choose(self.sets, mapping, "coordinates", broken)

    def sample(self, slot: str, x: float, y: float, broken: str | None):
        """The texel a material field shows: white without a texture, None when open."""
        image, mapping = self.images.get(slot), self.mappings.get(slot, "")
        if image is None and slot == MAIN[self.material]:
            image = self.appearance
            if broken != "appearance-texture":
                mapping = ""
        if image is None:
            return WHITE
        if broken == f"{slot}-mapping":
            mapping = ""
        uv = self.coordinates(mapping, broken).at(x, y)
        if self.transforms:
            uv = xm.add(uv, self.choose(self.transforms, mapping, "transform", broken).move)
        for dx in (-MARGIN, MARGIN):
            for dy in (-MARGIN, MARGIN):
                if pick(image, 2, uv[0] + dx, uv[1] + dy) != pick(image, 2, *uv):
                    return None
        return pick(image, 2, *uv)

    def normal(self, x: float, y: float, broken: str | None):
        texel = self.sample("normal", x, y, broken)
        if texel is None or "normal" not in self.images:
            return None if texel is None else (0.0, 0.0, 1.0)
        scale = 1.0 if broken == "normal-scale" else self.normal_scale
        nx, ny, nz = (2 * c - 1 for c in texel)
        mapping = "" if broken == "normal-mapping" else self.mappings.get("normal", "")
        used = self.sets[0] if broken == "tangents" else self.coordinates(mapping, broken)
        # Coordinates turned a quarter by `turn` have their U axis turned back.
        along = rotate_quarter(nx * scale, ny * scale, -used.turn)
        return xm.normalize((*along, nz))

    def colour(self, x: int, y: int, broken: str | None = None):
        px, py = pixel_position(x, y)
        texels = {slot: self.sample(slot, px, py, broken) for slot in SLOTS[self.material]}
        normal = self.normal(px, py, broken)
        if None in texels.values() or normal is None:
            return None
        if self.material == "UnlitMaterial":
            shade = normal[2] if broken == "unlit-normal" else 1.0
            return tuple(shade * c * t for c, t in zip(self.main, texels["emissive"]))
        light = xm.normalize(self.light)
        view = xm.normalize((-px, -py, DISTANCE))
        occlusion = texels["occlusion"][0]
        if self.material == "PhysicalMaterial":
            base = tuple(c * decode_srgb(t) for c, t in zip(self.main, texels["base"]))
            _, rough, metal = texels["metallicRoughness"]
            lit = physical_light(base, self.metallic * metal, self.roughness * rough,
                                 normal, light, view)
            glow = tuple(c * decode_srgb(t) for c, t in zip(self.emissive, texels["emissive"]))
            return tuple(encode_srgb(e + occlusion * c) for e, c in zip(glow, lit))
        diffuse = tuple(c * t for c, t in zip(self.main, texels["diffuse"]))
        half = xm.normalize(xm.add(light, view))
        facing = max(0.0, xm.dot(normal, light))
        shine = max(0.0, xm.dot(normal, half)) ** (128 * self.shininess * texels["shininess"][0]) \
            if facing > 0 else 0.0
        return tuple(
            e * et + occlusion * (self.light_ambient * self.ambient * d * at + d * facing
                                  + s * st * shine)
            for e, et, d, at, s, st in zip(self.emissive, texels["emissive"], diffuse,
                                           texels["ambient"], self.specular, texels["specular"]))


MODELS = [MaterialTextureMapping]

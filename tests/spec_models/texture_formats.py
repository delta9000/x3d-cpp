"""PNG image-format semantics from ISO/IEC 19775-1 §§18.2.2 and 34.2.3.

Each scene samples the same PNG as an ordinary ImageTexture and as a face of
a ComposedCubeMapTexture. Uniform one-pixel faces isolate interpretation of
channels, palette and either form of transparency from texture filtering and
cube orientation.
"""

from __future__ import annotations

import random
import struct
import zlib
from dataclasses import dataclass

from .framework import Rule
from .lighting import text
from .pixels import PixelModel

COLOR_FIELDS = ("frontTexture", "backTexture", "leftTexture", "rightTexture",
                "topTexture", "bottomTexture")
CASES = (
    ("gray", "opaque"), ("gray", "channel"), ("gray", "key"),
    ("rgb", "opaque"), ("rgb", "channel"), ("rgb", "key"),
    ("gray-palette", "opaque"), ("gray-palette", "table"),
    ("rgb-palette", "opaque"), ("rgb-palette", "table"),
)


def chunk(kind: bytes, data: bytes) -> bytes:
    payload = kind + data
    return struct.pack(">I", len(data)) + payload + struct.pack(">I", zlib.crc32(payload))


@dataclass(frozen=True)
class Source:
    format: str
    alpha: str
    rgb: tuple[int, int, int]
    opacity: int

    def png(self) -> bytes:
        supplementary = b""
        if self.format.endswith("-palette"):
            # The selected index is 1, with a different complete palette
            # entry before it. Even unselected entries belong to the format.
            other = (255, 255, 255) if self.format == "gray-palette" else (224, 32, 160)
            supplementary += chunk(b"PLTE", bytes((*other, *self.rgb)))
            if self.alpha == "table":
                supplementary += chunk(b"tRNS", bytes((255, self.opacity)))
            color_type, pixels = 3, b"\1"
        else:
            gray = self.format == "gray"
            channels = self.rgb[:1] if gray else self.rgb
            if self.alpha == "channel":
                color_type = 4 if gray else 6
                pixels = bytes((*channels, self.opacity))
            else:
                color_type = 0 if gray else 2
                pixels = bytes(channels)
            if self.alpha == "key":
                key = channels if self.opacity == 0 else (channels[0] + 1, *channels[1:])
                supplementary += chunk(b"tRNS", struct.pack(">" + "H" * len(key), *key))
        header = struct.pack(">IIBBBBB", 1, 1, 8, color_type, 0, 0, 0)
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + supplementary
                + chunk(b"IDAT", zlib.compress(b"\0" + pixels)) + chunk(b"IEND", b""))


def quad(left: float, right: float, appearance: str, coords: str = "") -> str:
    points = (left, -0.55, 0, right, -0.55, 0, right, 0.55, 0, left, 0.55, 0)
    return (f'<Shape>{appearance}<IndexedFaceSet coordIndex="0 1 2 3 -1">'
            f'<Coordinate point="{text(points)}"/>{coords}</IndexedFaceSet></Shape>')


class PngTextureFormats(PixelModel):
    covers = {
        "ImageTexture": ("url",),
        "ComposedCubeMapTexture": COLOR_FIELDS,
    }
    rules = {
        "png-intensity": Rule("18.2.2", "Grayscale PNG pixels and monochrome palettes "
                              "give the same intensity in all colour channels."),
        "png-rgb": Rule("18.2.2", "True-colour PNGs and chromatic palettes retain their RGB channels."),
        "png-opacity": Rule("18.2.2", "A PNG with no alpha channel or transparency chunk is opaque."),
        "png-alpha": Rule("18.2.2", "A grayscale or RGB PNG alpha channel supplies the opacity."),
        "png-key": Rule("18.2.2", "A grayscale or RGB PNG transparency key makes matching pixels transparent."),
        "png-palette-alpha": Rule("18.2.2", "A PNG palette transparency table gives opacity by colour index."),
        "cube-png": Rule("34.2.3", "The PNG channel and opacity semantics also apply to cube-map images."),
    }

    def configure(self, rng: random.Random) -> None:
        format, alpha = rng.choice(CASES)
        colors = (56, 96, 144, 184, 224)
        rgb = (rng.choice(colors),) * 3 if format.startswith("gray") else tuple(rng.sample(colors, 3))
        opacity = {"opaque": [255], "channel": [64, 128, 192], "key": [0, 255],
                   "table": [0, 64, 128, 192]}[alpha]
        self.source = Source(format, alpha, rgb, rng.choice(opacity))
        self.sky = tuple(rng.sample((0.125, 0.25, 0.375, 0.5), 3))

    def files(self) -> dict[str, bytes]:
        return {"sample.png": self.source.png()}

    def scene(self) -> str:
        image = '<ImageTexture DEF="Source" url=\'"sample.png"\'/>'
        cube = "<ComposedCubeMapTexture>" + "".join(
            f'<ImageTexture USE="Source" containerField="{field}"/>' for field in COLOR_FIELDS
        ) + "</ComposedCubeMapTexture>"
        coords = '<TextureCoordinate3D point="0 0 1 0 0 1 0 0 1 0 0 1"/>'

        def appearance(texture: str) -> str:
            return (f'<Appearance alphaMode="BLEND"><UnlitMaterial emissiveColor="1 1 1"/>'
                    f'{texture}</Appearance>')

        return (
            '<X3D profile="Full" version="4.0"><Scene>'
            '<OrthoViewpoint position="0 0 10" fieldOfView="-1 -1 1 1"/>'
            '<NavigationInfo headlight="false"/>'
            f'<Background skyColor="{text(self.sky)}"/>'
            + quad(-0.9, -0.1, appearance(image))
            + quad(0.1, 0.9, appearance(cube), coords)
            + '</Scene></X3D>'
        )

    def pixels(self) -> list[tuple[int, int]]:
        return [(16, 31), (48, 31)]

    def colour(self, x: int, y: int, broken: str | None = None):
        rgb, opacity = self.source.rgb, self.source.opacity
        grayscale = self.source.format.startswith("gray")
        if broken == "png-intensity" and grayscale:
            rgb = (rgb[0], 0, 0)
        if broken == "png-rgb" and not grayscale:
            rgb = (rgb[0],) * 3
        if broken == "png-opacity" and self.source.alpha == "opaque":
            opacity = 128
        if broken == "png-alpha" and self.source.alpha == "channel":
            opacity = 255
        if broken == "png-key" and self.source.alpha == "key":
            opacity = 255
        if broken == "png-palette-alpha" and self.source.alpha == "table":
            opacity = 255
        if broken == "cube-png" and x == 48:
            opacity = 255 if opacity < 255 else 128
        alpha = opacity / 255
        return tuple(alpha * c / 255 + (1.0 - alpha) * bg for c, bg in zip(rgb, self.sky))


MODELS = [PngTextureFormats]

"""Layered alpha from ISO/IEC 19775-1 §§12.4.2, 12.4.5 and 17.2.2.3–5.

Orthographic rays cross parallel, non-intersecting quads of constant colour.
The Phong terms reduce to diffuse RGBA under a white light along the normals.
Each covered fragment can therefore be evaluated directly. The BLEND example
in §12.4.2 describes the ideal result, so back-to-front source-over for these
quads is a reading of that clause. Scenes shuffle declaration order while
keeping each quad's depth fixed.
"""

from __future__ import annotations

import copy
import random
from dataclasses import dataclass

from .framework import Rule
from .lighting import text
from .pixels import SIZE, PixelModel
from .texturing import Texture

HALF = SIZE // 2
RGB = tuple[float, float, float]
RGBA = tuple[float, float, float, float]


@dataclass(frozen=True)
class AlphaQuad:
    bounds: tuple[int, int, int, int]
    depth: int
    rgb: RGB
    mode: str
    transparency: float = 0.0
    rgba: RGBA | None = None
    texture_alpha: int | None = None
    cutoff: float = 0.5

    def covers(self, x: int, y: int) -> bool:
        left, right, bottom, top = self.bounds
        return left <= x - HALF < right and bottom < HALF - y <= top

    def shape(self) -> str:
        left, right, bottom, top = (edge / HALF for edge in self.bounds)
        coords = (left, bottom, self.depth, right, bottom, self.depth,
                  right, top, self.depth, left, top, self.depth)
        texture = (Texture(1, 1, 4, ((255, 255, 255, self.texture_alpha),))
                   .element("diffuseTexture") if self.texture_alpha is not None else "")
        vertex = f'<ColorRGBA color="{text(self.rgba * 4)}"/>' if self.rgba is not None else ""
        return (
            '<Shape>'
            f'<Appearance alphaMode="{self.mode}" alphaCutoff="{self.cutoff}">'
            f'<Material ambientIntensity="0" diffuseColor="{text(self.rgb)}" '
            f'transparency="{self.transparency}">{texture}</Material>'
            '</Appearance><IndexedFaceSet coordIndex="0 1 2 3 -1">'
            f'<Coordinate point="{text(coords)}"/>{vertex}'
            '</IndexedFaceSet></Shape>'
        )

    def fragment(self, broken: str | None) -> RGBA:
        rgb = self.rgb
        alpha = 1.0 if broken == "material-opacity" else 1.0 - self.transparency
        if self.rgba is not None:
            r, g, b, rgba_alpha = self.rgba
            rgb = (r, g, b)
            alpha = rgba_alpha * alpha if broken == "vertex-alpha" else rgba_alpha
        if self.texture_alpha is not None and broken != "texture-alpha":
            alpha *= self.texture_alpha / 255
        return (*rgb, alpha)

    def contribution(self, broken: str | None) -> RGBA:
        r, g, b, alpha = self.fragment(broken)
        if self.mode == "OPAQUE" and broken != "opaque-alpha":
            alpha = 1.0
        if self.mode == "MASK":
            cutoff = 0.5 if broken == "mask-cutoff" else self.cutoff
            passes = alpha > cutoff if broken == "mask-equality" else alpha >= cutoff
            if not passes:
                alpha = 0.0
            elif broken != "mask-opaque":
                alpha = 1.0
        if self.mode == "BLEND" and broken == "blend-alpha":
            alpha = 1.0 if alpha > 0.0 else 0.0
        return r, g, b, alpha


class LayeredTransparency(PixelModel):
    """Depth, alpha sources and compositing across overlapping Shapes."""

    covers = {
        "Appearance": ("alphaMode", "alphaCutoff"),
        "Material": ("diffuseColor", "diffuseTexture", "transparency"),
        "ColorRGBA": ("color",),
        "PixelTexture": ("image",),
    }
    rules = {
        "material-opacity": Rule("12.4.5", "Material opacity is one minus transparency."),
        "vertex-alpha": Rule("17.2.2.3", "ColorRGBA replaces the material alpha."),
        "texture-alpha": Rule("17.2.2.3", "Texture alpha multiplies the incoming alpha."),
        "opaque-alpha": Rule("12.4.2", "OPAQUE ignores the final alpha."),
        "mask-cutoff": Rule("12.4.2", "MASK discards fragments below alphaCutoff."),
        "mask-equality": Rule("12.4.2", "MASK keeps fragments at alphaCutoff."),
        "mask-opaque": Rule("12.4.2", "MASK treats surviving fragments as completely opaque."),
        "blend-alpha": Rule("12.4.2", "BLEND mixes each source colour in proportion to its alpha."),
        "blend-depth": Rule(
            "12.4.2", "Visible BLEND quads combine back to front by view depth"
            " (finding ALPHA-BLEND-LAYER-ORDER).", "reading"),
        "blend-occlusion": Rule(
            "12.4.2", "BLEND fragments cannot show through an opaque fragment in front"
            " (finding ALPHA-BLEND-LAYER-ORDER).",
            "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        rgb = [(1.0, 0.125, 0.25), (0.25, 1.0, 0.125), (0.125, 0.25, 1.0),
               (0.875, 0.75, 0.125), (0.125, 0.875, 0.875)]
        rng.shuffle(rgb)
        self.sky = (0.125, 0.25, 0.375)
        self.quads = [
            AlphaQuad((-26, 26, -24, 24), -3, rgb[0], "OPAQUE"),
            AlphaQuad((-32, 17, -32, 32), -2, rgb[1], "BLEND",
                      transparency=rng.choice((0.0, 0.25, 0.5, 0.75, 1.0))),
            AlphaQuad((-17, 5, -24, 24), -1, rgb[2], "MASK",
                      transparency=rng.choice((0.25, 0.5, 0.75)),
                      texture_alpha=rng.choice((None, 127, 128, 255)),
                      cutoff=rng.choice((0.25, 0.5, 0.75))),
            AlphaQuad((5, 22, -24, 24), 0, rgb[3], "OPAQUE",
                      transparency=0.75, texture_alpha=128),
            AlphaQuad((-10, 32, -30, 30), 1, rgb[4], "BLEND",
                      transparency=rng.choice((0.25, 0.75, 1.0)),
                      rgba=(*rgb[4], rng.choice((0.0, 0.25, 0.5, 0.75, 1.0))),
                      texture_alpha=rng.choice((None, 0, 64, 128, 192, 255))),
        ]
        rng.shuffle(self.quads)

    def scene(self) -> str:
        return (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<X3D profile="Full" version="4.0"><Scene>\n'
            '<NavigationInfo type=\'"NONE"\' headlight="false"/>\n'
            '<OrthoViewpoint position="0 0 10" fieldOfView="-1 -1 1 1"/>\n'
            '<DirectionalLight direction="0 0 -1" global="true" intensity="1"/>\n'
            f'<Background skyColor="{text(self.sky)}"/>\n'
            + "\n".join(quad.shape() for quad in self.quads)
            + '\n</Scene></X3D>\n'
        )

    def pixels(self) -> list[tuple[int, int]]:
        return [(x, y) for y in (2, 16, 31, 61) for x in (3, 12, 18, 27, 39, 52, 58, 62)]

    def colour(self, x: int, y: int, broken: str | None = None) -> RGB:
        quads = [quad for quad in self.quads if quad.covers(x, y)]
        if broken == "blend-occlusion":
            # Treat all transparent quads as in front of every opaque one.
            quads.sort(key=lambda quad: (quad.mode == "BLEND", quad.depth))
        else:
            quads.sort(key=lambda quad: quad.depth)
            if broken == "blend-depth":
                # Reverse the two BLEND slots, preserving all occluders.
                slots = [i for i, quad in enumerate(quads) if quad.mode == "BLEND"]
                if len(slots) == 2:
                    i, j = slots
                    if all(quad.contribution(None)[3] < 1 for quad in quads[i + 1:j]):
                        quads[i], quads[j] = quads[j], quads[i]
        dst = self.sky
        for quad in quads:
            r, g, b, alpha = quad.contribution(broken)
            dst = tuple(src * alpha + prev * (1.0 - alpha)
                        for src, prev in zip((r, g, b), dst))
        return dst

    def simpler(self) -> list[PixelModel]:
        variants = []
        for i in range(len(self.quads)):
            simpler = copy.copy(self)
            simpler.quads = self.quads[:i] + self.quads[i + 1:]
            variants.append(simpler)
        return variants


MODELS = [LayeredTransparency]

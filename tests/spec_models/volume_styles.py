"""Pixels decided by the X3D volume styles that shade, weigh, stack and select.

Companion of volume_pixels.py, with the same set-up: an OrthoViewpoint gives
every ray the view direction +Z, and the first sample inside an opaque volume
hides the rest. Styles that need a normal read it from a one-texel texture.
"""

import math

from . import x3dmath as xm
from .framework import Rule
from .lighting import colour, g, text
from .pixels import SIZE, PixelModel
from .volume_pixels import SKY, StyledVoxel, opacity_style, packed, random_texel, scene

BLACK = (0.0, 0.0, 0.0)
EYE = 4.0                       # the OrthoViewpoint's distance from the volume's centre
FACE = 0.5                      # half the volume's depth
CLEAR = "clear"                 # a style that makes everything transparent


def flat(rgb):
    """A style that gives every voxel one colour, or none."""
    return opacity_style(*[BLACK if rgb == CLEAR else rgb] * 2, opaque=rgb != CLEAR)


def disabled(style):
    return style.replace("<OpacityMapVolumeStyle ", '<OpacityMapVolumeStyle enabled="false" ', 1)


def bright(rng):
    """A colour a transfer texture holds exactly."""
    return tuple(rng.randrange(256) / 255 for _ in range(3))


def texture3d(field, components, texels, size=None):
    return (f'<PixelTexture3D containerField="{field}" image="{components} '
            f'{size or f"1 1 {len(texels)}"} {" ".join(str(packed(*t)) for t in texels)}"/>')


class SingleSample(PixelModel):
    def pixels(self):
        return [(24, 24), (39, 41)]


class WeightTables(SingleSample):
    """BlendedVolumeStyle with a table for one weight and a style on its own voxels."""

    rules = {
        "table-lookup": Rule("41.4.1", "TABLE reads the weight at texture coordinate (Ov, Oblend)."),
        "table-channel": Rule("41.4.1", "The weight is the luminance or red component of the texel."),
        "table-null": Rule("41.4.1", "TABLE without a texture weighs by Ov."),
        "blend-style": Rule("41.4.1", "The node's renderStyle is applied to its own voxels before "
                            "they are blended."),
        "blend-style-off": Rule("41.3.3", "A disabled style gives transparent black; reading: "
                                "the second volume then adds neither colour nor opacity.", "reading"),
    }
    covers = {"BlendedVolumeStyle": ("renderStyle", "voxels", "weightFunction1", "weightFunction2",
                                     "weightTransferFunction1", "weightTransferFunction2")}

    def configure(self, rng):
        # Ov is the first component: no style comes before, so the default
        # OpacityMapVolumeStyle applies to the volume's own voxels.
        self.first = (255, *random_texel(rng)[1:])
        self.second = random_texel(rng)
        self.styled = bright(rng)
        self.enabled = rng.random() < 0.85      # the second volume's style
        self.opaque = self.enabled and rng.random() < 0.7
        self.which = rng.randrange(2)           # the weight read from the table
        self.components = rng.randrange(1, 5)
        self.null = rng.random() < 0.25
        # Texels at (0, 0), (1, 0), (0, 1), (1, 1); Ov is 1.
        self.table = [tuple(rng.randrange(256) for _ in range(4)) for _ in range(4)]
        # Keep the blended opacity at 1 or more: a lower one builds up along the ray.
        looked_up = self.weight(None)
        if self.which == 0:
            lowest = 1 - looked_up if self.opaque else 0
            if not self.opaque and not self.null:
                i = 1
                self.table[i] = (255, *self.table[i][1:])
            self.constant = rng.uniform(lowest, 1)
        else:
            self.constant = 1.0

    def weight(self, broken):
        if self.null:
            return 0.0 if broken == "table-null" else 1.0
        i = 1 + 2 * self.opaque
        if broken == "table-lookup":
            i = {1: 2, 3: 0}[i]
        texel = self.table[i]
        channel = 0
        if broken == "table-channel" and self.components > 1:
            channel = self.components - 1
        return texel[channel] / 255

    def scene(self):
        k = self.which + 1
        table = "" if self.null else (
            f'<PixelTexture containerField="weightTransferFunction{k}" repeatS="false" '
            f'repeatT="false" image="2 2 {self.components} '
            + " ".join("0x" + bytes(t[:self.components]).hex() for t in self.table) + '"/>')
        style = opacity_style(self.styled, self.styled, self.opaque or not self.enabled)
        if not self.enabled:
            style = disabled(style)
        return scene(
            '<VolumeData dimensions="1.5 1.5 1">'
            + texture3d("voxels", 4, [(*self.first, 255)])
            + f'<BlendedVolumeStyle containerField="renderStyle" weightFunction{k}="TABLE" '
            f'weightFunction{3 - k}="CONSTANT" weightConstant{3 - k}="{self.constant:.6f}">'
            + texture3d("voxels", 4, [(*self.second, 255)]) + style + table
            + '</BlendedVolumeStyle></VolumeData>')

    def colour(self, x, y, broken=None):
        weights = [self.constant, self.constant]
        weights[self.which] = self.weight(broken)
        second, opacity = self.styled, float(self.opaque)
        if not self.enabled and broken != "blend-style-off":
            second = BLACK
        if broken == "blend-style":
            second, opacity = tuple(c / 255 for c in self.second), 1.0
        if weights[0] + opacity * weights[1] < 1 and broken:
            return SKY if weights[0] + opacity * weights[1] == 0 else None
        return tuple(min(1.0, a / 255 * weights[0] + b * weights[1])
                     for a, b in zip(self.first, second))


class BoundaryOpacity(SingleSample):
    """A ramp along X, or a constant volume, coloured by a transfer function first.

    The equation has no term for surfaceNormals, so a texture there changes nothing.

    Only opacities of 0 and 1 are drawn: any other builds up along the ray by a
    step the clause leaves to the browser.
    """

    rules = {
        "boundary-retained": Rule("41.4.2", "Where the value does not change the opacity is "
                                  "retainedOpacity times the original."),
        "boundary-gradient": Rule("41.4.2", "boundaryOpacity times the difference to the next voxel, "
                                  "to the power opacityFactor, adds opacity where the value changes."),
        "boundary-factor": Rule("41.4.2", "opacityFactor is an exponent, so a large one leaves a "
                                "small difference no opacity."),
        "boundary-colour": Rule("41.4.2", "The colour is passed on unmodified."),
    }
    covers = {"BoundaryEnhancementVolumeStyle": ("boundaryOpacity", "opacityFactor", "retainedOpacity",
                                                 "surfaceNormals")}

    def configure(self, rng):
        self.painted = bright(rng)
        self.ramp = rng.random() < 0.7
        self.step = rng.choice((16, 24, 32))    # of 255, between neighbouring voxels
        self.retained = rng.choice((0, 0, 1)) if self.ramp else rng.randrange(2)
        self.boundary = rng.randrange(2) if self.ramp else 1
        self.factor = rng.choice((0, 12)) if self.ramp else 2
        self.normal = rng.choice((None, (128, 128, 255), (255, 128, 128)))

    def scene(self):
        values = [(i * self.step if self.ramp else 100,) for i in range(8)]
        return scene(
            '<VolumeData dimensions="1.5 1.5 1">' + texture3d("voxels", 1, values, "8 1 1")
            + '<ComposedVolumeStyle containerField="renderStyle">' + flat(self.painted)
            + '<BoundaryEnhancementVolumeStyle containerField="renderStyle" '
            f'retainedOpacity="{self.retained}" boundaryOpacity="{self.boundary}" '
            f'opacityFactor="{self.factor}">'
            + (texture3d("surfaceNormals", 3, [self.normal]) if self.normal else "")
            + '</BoundaryEnhancementVolumeStyle></ComposedVolumeStyle></VolumeData>')

    def colour(self, x, y, broken=None):
        retained = 1 - self.retained if broken == "boundary-retained" else self.retained
        added = self.ramp and self.boundary and (self.factor == 0) != (broken == "boundary-factor")
        if broken == "boundary-gradient":
            added = False
        if broken == "boundary-colour" and self.ramp:
            return BLACK
        return self.painted if retained or added else SKY


class ComposedStyles(StyledVoxel):
    """Transfer functions and edge enhancements in sequence, on whole and segmented volumes."""

    rules = {
        "composed-order": Rule("41.4.4", "The styles are applied strictly in the order declared."),
        "composed-chain": Rule("41.3.1", "The output of one style is the input of the next."),
        "composed-nested": Rule("41.4.4", "A ComposedVolumeStyle in the list applies its own list "
                                "at its place."),
        "composed-enabled": Rule("41.3.3", "A disabled ComposedVolumeStyle draws nothing."),
        "segment-index": Rule("41.4.9", "The segment identifier selects the style of its voxels."),
        "segment-component": Rule("41.4.9", "Only the first component of segmentIdentifiers is the "
                                  "identifier."),
        "segment-size": Rule("41.4.9", "segmentIdentifiers of another size than the voxels is "
                             "ignored; reading: the first style then applies.", "reading"),
    }
    covers = {"ComposedVolumeStyle": ("enabled", "renderStyle"),
              "SegmentedVolumeData": ("voxels", "renderStyle", "segmentIdentifiers"),
              "EdgeEnhancementVolumeStyle": ("edgeColor", "surfaceNormals")}

    def configure(self, rng):
        self.voxel = random_texel(rng)
        while True:
            self.normal, self.facing = self.draw_normal(rng)
            if 0.2 < self.facing < 0.8:
                break
        self.enabled = rng.random() < 0.9
        self.segmented = rng.random() < 0.5
        self.styles = [self.draw(rng, 1 if self.segmented else 3)
                       for _ in range(3 if self.segmented else 1)]
        self.segment = rng.randrange(1, 3)
        self.identifiers = rng.choice(("plain", "components", "size"))

    @staticmethod
    def draw(rng, most):
        """A list of up to `most` ("paint" | "edge", colour), and perhaps a nested list of two."""
        def leaf():
            return rng.choice(("paint", "edge", "edge")), bright(rng)
        styles = [leaf() for _ in range(rng.randrange(1, most + 1))]
        if rng.random() < 0.3:
            styles.insert(rng.randrange(len(styles) + 1), [leaf(), leaf()])
        return styles

    def element(self, styles, enabled=True):
        body = ""
        for style in styles:
            if isinstance(style, list):
                body += self.element(style)
            elif style[0] == "paint":
                body += flat(style[1])
            else:
                body += (f'<EdgeEnhancementVolumeStyle containerField="renderStyle" gradientThreshold="0" '
                         f'edgeColor="{" ".join(f"{c:.6f}" for c in style[1])} 1">'
                         + texture3d("surfaceNormals", 3, [self.normal])
                         + '</EdgeEnhancementVolumeStyle>')
        return (f'<ComposedVolumeStyle containerField="renderStyle" enabled="{str(enabled).lower()}">'
                f'{body}</ComposedVolumeStyle>')

    def scene(self):
        voxels = texture3d("voxels", 4, [(*self.voxel, 255)])
        if not self.segmented:
            return scene(f'<VolumeData dimensions="1.5 1.5 1">{voxels}'
                         + self.element(self.styles[0], self.enabled) + '</VolumeData>')
        i = self.segment
        identifiers = {"plain": ("segmentIdentifiers", 1, [(i,)]),
                       "components": ("segmentIdentifiers", 3, [(i, 3 - i, 0)]),
                       "size": ("segmentIdentifiers", 1, [(i,), (i,)])}[self.identifiers]
        return scene(f'<SegmentedVolumeData dimensions="1.5 1.5 1">{voxels}' + texture3d(*identifiers)
                     + "".join(self.element(s, self.enabled) for s in self.styles)
                     + '</SegmentedVolumeData>')

    def apply(self, styles, value, broken):
        for style in reversed(styles) if broken == "composed-order" else styles:
            if isinstance(style, list):
                if broken != "composed-nested":
                    value = self.apply(style, value, broken)
            elif style[0] == "paint":
                value = style[1]
            else:
                own = tuple(c / 255 for c in self.voxel) if broken == "composed-chain" else value
                value = xm.lerp(style[1], own, self.facing)
        return value

    def colour(self, x, y, broken=None):
        if not self.enabled and broken != "composed-enabled":
            return SKY
        index = 0
        if self.segmented and (self.identifiers != "size" or broken == "segment-size"):
            index = self.segment
            if broken == "segment-index":
                index = 0
            if broken == "segment-component" and self.identifiers == "components":
                index = 3 - index
        return self.apply(self.styles[index], tuple(c / 255 for c in self.voxel), broken)


class IsoContours(SingleSample):
    """The nearest visible of several isosurfaces of a ramp that rises towards the viewer."""

    rules = {
        "contour-steps": Rule("41.4.6", "A non-zero contourStepSize adds the surfaces at every "
                              "multiple of it from the one surface value, on both sides."),
        "contour-negative": Rule("41.4.6", "A negative step gives the same surfaces."),
        "contour-ignored": Rule("41.4.6", "contourStepSize is ignored when there are several "
                                "surface values."),
        "iso-styles": Rule("41.4.6", "Each listed surface value takes the style of its index."),
        "contour-styles": Rule("41.4.6", "The explicit value takes the first style and the added "
                               "surfaces the next ones from the smallest value; reading: the "
                               "smallest that the data reaches.", "reading"),
        "iso-disabled": Rule("41.3.3", "A surface whose style is disabled is not drawn."),
        "iso-last-style": Rule("41.4.6", "Surfaces beyond the list of styles take the last one."),
        "gradients": Rule("41.4.6", "gradients replaces the computed gradient that surfaceTolerance "
                          "is compared with; reading: signed components, as for normals.", "reading"),
        "gradients-components": Rule("41.2.2.2.2", "gradients with fewer than three components is "
                                     "ignored."),
    }
    covers = {"IsoSurfaceVolumeData": ("contourStepSize", "surfaceValues", "surfaceTolerance",
                                       "gradients", "renderStyle", "voxels")}

    def configure(self, rng):
        while True:
            self.contours = rng.random() < 0.6
            self.step = rng.choice((0.15, 0.2, 0.3, -0.15, -0.2, -0.3))
            count = 1 if self.contours else rng.choice((2, 3, 4))
            self.values = [rng.uniform(0.06, 0.94) for _ in range(count)]
            levels = sorted(self.levels(None))
            # Clear of the ends of the ramp and of one another.
            if (all(0.03 < v < 0.97 for v in levels)
                    and all(b - a > 0.04 for a, b in zip(levels, levels[1:]))
                    and all(abs(v - end) > 0.03 for v in self.reached(None, 0.2) for end in (0, 1))):
                break
        self.styles = [rng.choice((CLEAR, bright(rng), bright(rng))) for _ in range(rng.randrange(1, 6))]
        self.enabled = [rng.random() < 0.8 for _ in self.styles]
        # None, long, short (nearly zero) or with too few components.
        self.gradients = rng.choice(("none", "none", "long", "short", "few"))

    def reached(self, broken, beyond=0.0):
        """The contour values in the data's range."""
        start, step = self.values[0], abs(self.step)
        sides = (1,) if broken == "contour-negative" and self.step < 0 else (1, -1)
        return {start + side * k * step for side in sides for k in range(9)
                if -beyond < start + side * k * step < 1 + beyond}

    def levels(self, broken):
        """The surfaces' values in the order in which they take their styles."""
        if not self.contours:
            if broken == "contour-ignored":
                return self.values + sorted(self.reached(broken) - {self.values[0]})
            return self.values
        if broken == "contour-steps":
            return self.values
        added = sorted(self.reached(broken) - {self.values[0]}, reverse=broken == "contour-styles")
        return [self.values[0], *added]

    def scene(self):
        ramp = [(v,) for v in range(0, 256, 51)]
        gradient = {"none": "", "long": texture3d("gradients", 3, [(128, 128, 255)] * 6),
                    "short": texture3d("gradients", 3, [(128, 128, 128)] * 6),
                    "few": texture3d("gradients", 1, [(128,)] * 6)}[self.gradients]
        tolerance = 0.05 if self.gradients != "none" else 0
        return scene(
            f'<IsoSurfaceVolumeData dimensions="1.5 1.5 1" contourStepSize="{self.step}" '
            f'surfaceValues="{" ".join(f"{v:.6f}" for v in self.values)}" surfaceTolerance="{tolerance}">'
            + texture3d("voxels", 1, ramp) + gradient + "".join(flat(s) if on else disabled(flat(s))
                                         for s, on in zip(self.styles, self.enabled))
            + '</IsoSurfaceVolumeData>')

    def colour(self, x, y, broken=None):
        if self.gradients == "short" and broken != "gradients":
            return SKY
        if self.gradients == "few" and broken == "gradients-components":
            return SKY
        surfaces = []
        for i, level in enumerate(self.levels(broken)):
            if i >= len(self.styles) and broken == "iso-last-style":
                continue
            i = min(i, len(self.styles) - 1)
            if broken == "iso-styles" and not self.contours:
                i = len(self.styles) - 1 - i
            if self.enabled[i] or broken == "iso-disabled":
                surfaces.append((level, self.styles[i]))
        for _, style in sorted(surfaces, key=lambda s: s[0], reverse=True):
            if style != CLEAR:
                return style
        return SKY


class ShadedVoxel(StyledVoxel):
    """The lighting equation of ShadedVolumeStyle on an opaque volume of one colour.

    Its layers are thin, so the first sample is at the front face as far as fog
    and attenuation go, wherever in the layer the browser takes it.
    """

    rules = {
        "shade-off": Rule("41.4.10", "With lighting FALSE the diffuse colour is shown without any "
                          "shading, fog or shadow."),
        "shade-material": Rule("41.4.10", "A material's diffuseColor replaces the voxel's colour."),
        "shade-voxel": Rule("41.4.10", "Without a material the voxel's colour is the diffuse colour, "
                            "and the ambient and specular parts are left out."),
        "shade-transparency": Rule("41.4.10", "The opacity is multiplied by one less the material's "
                                   "transparency."),
        "shade-diffuse": Rule("41.4.10", "The diffuse part is the light's intensity times the "
                              "diffuse colour times N.L, 0 on the far side."),
        "shade-ambient": Rule("41.4.10", "The ambient part is the light's ambientIntensity times the "
                              "diffuse colour times the material's ambientIntensity."),
        "shade-specular": Rule("41.4.10", "The specular part is the light's intensity times "
                               "specularColor times N.H to the power shininess times 128."),
        "shade-emissive": Rule("41.4.10", "The material's emissiveColor is added."),
        "shade-attenuation": Rule("41.4.10", "A PointLight fades by its attenuation and does not "
                                  "reach past its radius."),
        "shade-scope": Rule("41.4.10", "A light does not affect a volume outside its group, or when "
                            "it is not on."),
        "shade-fog": Rule("41.4.10", "The lit colour is mixed with the bound Fog's by distance."),
        "shade-shadow": Rule("41.4.10", "With shadows TRUE a light behind the opaque volume gives "
                             "only its ambient part."),
        "shade-shadow-off": Rule("41.4.10", "With shadows FALSE no shadow is applied."),
    }
    covers = {"ShadedVolumeStyle": ("lighting", "material", "shadows", "surfaceNormals")}

    def configure(self, rng):
        self.voxel = random_texel(rng)
        self.lighting = rng.random() < 0.8
        self.shadows = rng.random() < 0.35
        self.normal, self.facing = self.draw_normal(rng, front=rng.random() < 0.8)
        self.material = None
        if rng.random() < 0.7:
            self.material = {
                "diffuseColor": colour(rng, 0.25, 1), "ambientIntensity": g(rng, 0, 1, 8),
                "specularColor": colour(rng, 0, 0.75), "emissiveColor": colour(rng, 0, 0.25),
                "shininess": rng.choice((1, 4, 16)) / 128, "transparency": int(rng.random() < 0.1)}
        self.lights = [self.light(rng) for _ in range(rng.choice((1, 1, 2)))]
        self.fog = (colour(rng), rng.choice((16.0, 32.0))) if rng.random() < 0.3 else None

    def light(self, rng):
        behind = self.shadows
        away = -1 if behind else 1
        light = {"color": colour(rng, 0.25, 1), "intensity": g(rng, 0.25, 1),
                 "ambientIntensity": rng.choice((0.0, g(rng, 0.25, 1)))}
        if rng.random() < 0.5:
            light["direction"] = (g(rng, -1, 1, 8), g(rng, -1, 1, 8), -away * g(rng, 0.5, 1, 8))
        else:
            light["location"] = (g(rng, -20, 20, 1), g(rng, -20, 20, 1), away * 30.0)
            light["attenuation"] = rng.choice(((1.0, 0.0, 0.0), (2.0, 0.0, 0.0), (0.0, 0.0, 1 / 1024)))
            light["radius"] = rng.choice((20.0, 100.0, 100.0))
        # Beside the volume, switched off, or in a group of its own.
        light["reach"] = rng.choice(("on", "on", "on", "off", "elsewhere"))
        return light

    def scene(self):
        lights = ""
        for light in self.lights:
            kind = "DirectionalLight" if "direction" in light else "PointLight"
            fields = " ".join(f'{k}="{text(v if isinstance(v, tuple) else (v,))}"'
                              for k, v in light.items() if k != "reach")
            element = (f'<{kind} {fields} on="{str(light["reach"] != "off").lower()}" '
                       f'global="{str(light["reach"] != "elsewhere").lower()}"/>')
            lights += f"<Group>{element}</Group>" if light["reach"] == "elsewhere" else element
        material = "" if self.material is None else "<Material " + " ".join(
            f'{k}="{text(v if isinstance(v, tuple) else (v,))}"' for k, v in self.material.items()) + "/>"
        fog = "" if self.fog is None else (
            f'<Fog color="{text(self.fog[0])}" visibilityRange="{self.fog[1]}"/>')
        volume = self.volume("ShadedVolumeStyle", f'lighting="{str(self.lighting).lower()}" '
                             f'shadows="{str(self.shadows).lower()}"', material, layers=32)
        return volume.replace("<VolumeData", f'<NavigationInfo headlight="false"/>{lights}{fog}<VolumeData', 1)

    def colour(self, x, y, broken=None):
        own = tuple(c / 255 for c in self.voxel)
        m = self.material or {"diffuseColor": own, "ambientIntensity": 0.0, "specularColor": BLACK,
                              "emissiveColor": BLACK, "shininess": 0.0, "transparency": 0}
        if self.material is None and broken == "shade-voxel":
            m = {**m, "diffuseColor": (0.8, 0.8, 0.8)}      # Material's default
        if self.material is not None and broken == "shade-material":
            m = {**m, "diffuseColor": own}
        if m["transparency"] and broken != "shade-transparency":
            return SKY
        if self.lighting == (broken == "shade-off"):
            return m["diffuseColor"]
        n = xm.normalize([2 * c / 255 - 1 for c in self.normal])
        at = (2 * (x + 0.5) / SIZE - 1, 1 - 2 * (y + 0.5) / SIZE, FACE)
        total = list(BLACK if broken == "shade-emissive" else m["emissiveColor"])
        for light in self.lights:
            if light["reach"] != "on" and broken != "shade-scope":
                continue
            fade = 1.0
            if "direction" in light:
                to = xm.normalize(xm.scale(light["direction"], -1))
            else:
                to = xm.sub(light["location"], at)
                far = xm.norm(to)
                to = xm.normalize(to)
                a = light["attenuation"]
                if broken != "shade-attenuation":
                    if far > light["radius"]:
                        continue
                    fade = 1 / max(a[0] + a[1] * far + a[2] * far * far, 1)
            shadowed = self.shadows and to[2] < 0
            if broken == "shade-shadow":
                shadowed = False
            if broken == "shade-shadow-off":
                shadowed = to[2] < 0 or n[2] < 0
            lit = max(0.0, xm.dot(n, to))
            if broken == "shade-diffuse":
                lit = abs(xm.dot(n, to))
            half = xm.normalize(xm.add(to, (0.0, 0.0, 1.0)))
            shine = max(0.0, xm.dot(n, half)) ** (m["shininess"] * 128)
            if broken == "shade-specular":
                shine = 0.0
            for c in range(3):
                part = 0.0 if broken == "shade-ambient" else (
                    light["ambientIntensity"] * m["diffuseColor"][c] * m["ambientIntensity"])
                if not shadowed:
                    part += light["intensity"] * (m["diffuseColor"][c] * lit
                                                  + m["specularColor"][c] * shine)
                total[c] += fade * light["color"][c] * part
        if self.fog is not None and broken != "shade-fog":
            clear = 1 - (EYE - FACE) / self.fog[1]
            total = xm.lerp(self.fog[0], total, clear)
        return tuple(total)


MODELS = [WeightTables, BoundaryOpacity, ComposedStyles, IsoContours, ShadedVoxel]

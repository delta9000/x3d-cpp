"""Pixels decided by the X3D volume opacity, segment and render style rules.

A one-voxel volume of opacity 1 shows its style's output colour directly: the
first sample hides the rest. Its normal comes from a one-texel surfaceNormals
texture, and an OrthoViewpoint gives every ray the view direction +Z.
"""

import math

from . import x3dmath as xm
from .framework import Rule
from .pixels import PixelModel

SKY = (0.125, 0.125, 0.125)
RED = (1.0, 0.0, 0.0)
BLUE = (0.0, 0.0, 1.0)
STYLES = (
    "OpacityMapVolumeStyle", "BoundaryEnhancementVolumeStyle", "BlendedVolumeStyle",
    "CartoonVolumeStyle", "EdgeEnhancementVolumeStyle", "ProjectionVolumeStyle",
    "ShadedVolumeStyle", "SilhouetteEnhancementVolumeStyle", "ToneMappedVolumeStyle",
)


def scene(body):
    return (
        '<X3D profile="Full" version="4.0"><Scene>'
        '<OrthoViewpoint position="0 0 4" fieldOfView="-1 -1 1 1"/>'
        '<Background skyColor="0.125 0.125 0.125"/>'
        f'{body}</Scene></X3D>'
    )


def rgba(colour, opaque=True):
    packed = 0
    for channel in (*colour, float(opaque)):
        packed = packed * 256 + round(255 * channel)
    return f"0x{packed:08x}"


def opacity_style(first, second, opaque):
    return (
        '<OpacityMapVolumeStyle containerField="renderStyle">'
        '<PixelTexture containerField="transferFunction" repeatS="false" repeatT="false" '
        f'image="2 1 4 {rgba(first, opaque)} {rgba(second, opaque)}"/>'
        '</OpacityMapVolumeStyle>'
    )


class VolumeOpacity(PixelModel):
    rules = {
        "lookup": Rule("41.4.7", "The voxel luminance selects the colour and opacity "
                       "in the transfer texture."),
        "transparent": Rule("41.4.7", "A transfer texture with zero opacity leaves the "
                            "background visible."),
        "style-off": Rule("41.3.3", "Disabling the style removes its volume contribution."),
    }
    covers = {"VolumeData": ("voxels", "renderStyle"),
              "OpacityMapVolumeStyle": ("enabled", "transferFunction"),
              **{style: ("enabled",) for style in STYLES[1:]}}

    def configure(self, rng):
        self.voxel = rng.choice((0, 255))
        self.colours = rng.sample((RED, BLUE), 2)
        self.mode = rng.choice(("enabled", "enabled", "transparent", "disabled"))
        self.style = rng.choice(STYLES)

    def pixels(self):
        return [(24, 24), (32, 32), (39, 41)]

    def scene(self):
        if self.mode == "disabled":
            style = f'<{self.style} containerField="renderStyle" enabled="false"/>'
        else:
            style = opacity_style(*self.colours, opaque=self.mode != "transparent")
        return scene(
            '<VolumeData dimensions="1.5 1.5 1">'
            f'<PixelTexture3D containerField="voxels" image="1 1 1 1 {self.voxel}"/>'
            f'{style}</VolumeData>'
        )

    def colour(self, x, y, broken=None):
        if self.mode == "transparent" and broken != "transparent":
            return SKY
        if self.mode == "disabled" and broken != "style-off":
            return SKY
        index = int(self.voxel == 255)
        if broken == "lookup":
            index = 1 - index
        return self.colours[index]


class VolumeSegments(PixelModel):
    rules = {
        "segment-style": Rule("41.4.9", "A segment identifier selects its indexed render style."),
        "segment-disabled": Rule("41.4.9", "A segment is invisible when its segmentEnabled "
                                 "entry is false."),
        "segment-enabled-default": Rule("41.4.9", "A missing segmentEnabled entry permits rendering."),
    }
    covers = {"SegmentedVolumeData": ("renderStyle", "segmentIdentifiers", "segmentEnabled")}

    def configure(self, rng):
        self.segment = rng.randrange(2)
        self.colours = rng.sample((RED, BLUE), 2)
        self.enabled = rng.choice(((), (True, True), (False, True), (True, False)))

    def pixels(self):
        return [(24, 24), (32, 32), (39, 41)]

    def scene(self):
        styles = "".join(opacity_style(c, c, opaque=True) for c in self.colours)
        enabled = " ".join(str(flag).lower() for flag in self.enabled)
        return scene(
            f'<SegmentedVolumeData dimensions="1.5 1.5 1" segmentEnabled="{enabled}">'
            '<PixelTexture3D containerField="voxels" image="1 1 1 1 255"/>'
            f'<PixelTexture3D containerField="segmentIdentifiers" image="1 1 1 1 {self.segment}"/>'
            f'{styles}</SegmentedVolumeData>'
        )

    def colour(self, x, y, broken=None):
        index = self.segment
        if index < len(self.enabled):
            if not self.enabled[index] and broken != "segment-disabled":
                return SKY
        elif broken == "segment-enabled-default":
            return SKY
        if broken == "segment-style":
            index = 1 - index
        return self.colours[index]


class IsoContour(PixelModel):
    rules = {
        "iso-crossing": Rule("41.4.6", "An isovalue within a monotonic ramp has a visible surface."),
        "iso-outside": Rule("41.4.6", "A value outside the voxel range has no isosurface."),
        "iso-tolerance": Rule("41.4.6", "A gradient below surfaceTolerance contributes no surface."),
    }
    covers = {"IsoSurfaceVolumeData": ("surfaceValues", "surfaceTolerance", "renderStyle")}

    def configure(self, rng):
        self.mode = rng.choice(tuple(self.rules))
        self.threshold = rng.choice((0.25, 0.5, 0.75))
        self.surface_colour = rng.choice((RED, BLUE))

    def pixels(self):
        return [(24, 24), (32, 32), (39, 41)]

    def scene(self):
        threshold = 1.5 if self.mode == "iso-outside" else self.threshold
        tolerance = 8 if self.mode == "iso-tolerance" else 0
        style = opacity_style(self.surface_colour, self.surface_colour, opaque=True)
        return scene(
            f'<IsoSurfaceVolumeData dimensions="1.5 1.5 1" surfaceValues="{threshold}" '
            f'surfaceTolerance="{tolerance}">'
            '<PixelTexture3D containerField="voxels" image="1 1 1 4 0 85 170 255"/>'
            f'{style}</IsoSurfaceVolumeData>'
        )

    def colour(self, x, y, broken=None):
        visible = self.mode == "iso-crossing"
        if broken == self.mode:
            visible = not visible
        return self.surface_colour if visible else SKY


class VolumeNormals(PixelModel):
    rules = {
        "normal-components": Rule("41.2.2.2.2", "Normal R, G and B encode X, Y and Z."),
        "normal-insufficient": Rule("41.2.2.2.2", "Textures with fewer than three "
                                    "components are ignored for normals."),
        "normal-alpha": Rule("41.2.2.2.2", "Texture alpha does not contribute to the normal."),
        "normal-signed": Rule("41.2.2.2.2", "The unsigned range maps linearly to signed "
                              "normal components.", "reading"),
        "tone-mapped": Rule("41.4.12", "ToneMappedVolumeStyle interpolates warm and cool "
                            "according to the dot product with the light direction."),
    }
    covers = {"ToneMappedVolumeStyle": ("surfaceNormals", "warmColor", "coolColor")}

    def configure(self, rng):
        self.axis = rng.randrange(3)
        self.light = rng.randrange(3)
        self.sign = rng.choice((-1, 1))
        self.alpha = rng.choice((0, 255))
        self.components = rng.choice((1, 2, 4, 4, 4))

    def pixels(self):
        return [(24, 24), (32, 32), (39, 41)]

    def normal_texel(self):
        normal = [128] * 3
        normal[self.axis] = 255 if self.sign > 0 else 0
        return (*normal, self.alpha)

    def scene(self):
        direction = ["0"] * 3
        direction[self.light if self.components >= 3 else 0] = "-1"
        voxels = ("1 1 1 1 255" if self.components >= 3
                  else "4 1 1 4 255 1426063615 -1442840321 -16776961")
        packed = (int.from_bytes(bytes(self.normal_texel()), "big", signed=True)
                  if self.components == 4 else (255 if self.components == 1 else 65280))
        return scene(
            '<NavigationInfo headlight="false"/>'
            f'<DirectionalLight direction="{" ".join(direction)}"/>'
            '<VolumeData dimensions="1.5 1.5 1">'
            f'<PixelTexture3D containerField="voxels" image="{voxels}"/>'
            '<ToneMappedVolumeStyle containerField="renderStyle" '
            'warmColor="1 0 0 1" coolColor="0 0 1 1">'
            f'<PixelTexture3D containerField="surfaceNormals" image="{self.components} 1 1 1 {packed}"/>'
            '</ToneMappedVolumeStyle></VolumeData>'
        )

    def colour(self, x, y, broken=None):
        if self.components < 3:
            # The implicit gradient of the ramp is along Z. The X light
            # gives a zero dot product. Treating luminance as RGB gives
            # a normal along the positive diagonal.
            dot = 1 / math.sqrt(3) if broken == "normal-insufficient" else 0
            amount = (1 + dot) / 2
            return amount, 0.0, 1 - amount
        r, g, b, a = self.normal_texel()
        if broken == "normal-components":
            r, g, b = b, r, g
        if broken == "normal-alpha":
            b = a
        scale, offset = (1, 0) if broken == "normal-signed" else (2, 1)
        unit = [scale * channel / 255 - offset for channel in (r, g, b)]
        amount = (1 + unit[self.light] / math.hypot(*unit)) / 2
        if broken == "tone-mapped":
            amount = 1 - amount
        return amount, 0.0, 1 - amount


def packed(*channels):
    """A PixelTexture3D texel of up to four 0..255 channels, as a signed SFInt32."""
    return int.from_bytes(bytes(channels), "big", signed=len(channels) == 4)


def random_texel(rng):
    return tuple(rng.randrange(256) for _ in range(3))


class StyledVoxel(PixelModel):
    """One opaque voxel under a style that depends on the angle to the viewer."""

    def pixels(self):
        return [(24, 24), (39, 41)]

    def draw_normal(self, rng, front=True):
        while True:
            texel = random_texel(rng)
            n = [2 * c / 255 - 1 for c in texel]
            facing = n[2] / math.hypot(*n) if math.hypot(*n) > 0.3 else 0.0
            if facing > 0.02 if front else facing < -0.02:
                return texel, facing

    def volume(self, style, fields, inside="", layers=1):
        return scene(
            '<VolumeData dimensions="1.5 1.5 1"><PixelTexture3D containerField="voxels" '
            f'image="4 1 1 {layers}{f" {packed(*self.voxel, 255)}" * layers}"/>'
            f'<{style} containerField="renderStyle" {fields}>'
            '<PixelTexture3D containerField="surfaceNormals" '
            f'image="3 1 1 1 {packed(*self.normal)}"/>{inside}</{style}></VolumeData>'
        )


class CartoonBands(StyledVoxel):
    rules = {
        "cartoon-bands": Rule("41.4.3", "colorSteps equal bands divide the quarter turn between "
                              "the normal and the viewer; the whole band has one colour."),
        "cartoon-ends": Rule("41.4.3", "The first band, facing the viewer, is orthogonalColor "
                             "and the last is parallelColor."),
        "cartoon-single": Rule("41.4.3", "With one step only orthogonalColor is used."),
        "cartoon-hsv": Rule("41.4.3", "A band between the ends has the colour at its midpoint "
                            "angle, interpolated in HSV; reading: hue takes the shorter way "
                            "round, as ColorInterpolator's does.", "reading"),
        "cartoon-back": Rule("41.4.3", "A surface facing away from the viewer is not rendered."),
        "cartoon-alpha": Rule("41.4.3", "The band's colour has an alpha; reading: it scales the "
                              "voxel's opacity, so a band whose alpha is 0 is not seen.", "reading"),
    }
    covers = {"CartoonVolumeStyle": ("parallelColor", "orthogonalColor", "colorSteps",
                                     "surfaceNormals")}

    def configure(self, rng):
        self.voxel = random_texel(rng)
        self.steps = rng.choice((1, 2, 3, 4, 5, 8))
        while True:
            self.normal, self.facing = self.draw_normal(rng, front=rng.random() < 0.9)
            place = self.steps * math.acos(abs(self.facing)) / (math.pi / 2)
            if abs(place - round(place)) > 0.01:
                break
        while True:
            hues = rng.random(), rng.random()
            if 0.02 < abs(shorter_turn(hues[1] - hues[0])) < 0.45:
                break
        # orthogonalColor, parallelColor
        self.hsv = [(h, rng.uniform(0.3, 1.0), rng.uniform(0.3, 1.0)) for h in hues]
        # Only the end bands: elsewhere the pixel would depend on the sample count.
        place = int(self.steps * math.acos(abs(self.facing)) / (math.pi / 2))
        self.alpha = [1, 1]
        if place in (0, self.steps - 1) and rng.random() < 0.5:
            self.alpha[rng.randrange(2)] = 0

    def scene(self):
        orthogonal, parallel = (" ".join(f"{c:.6f}" for c in xm.hsv_to_rgb(x)) for x in self.hsv)
        return self.volume("CartoonVolumeStyle", f'orthogonalColor="{orthogonal} {self.alpha[0]}" '
                           f'parallelColor="{parallel} {self.alpha[1]}" colorSteps="{self.steps}"')

    def colour(self, x, y, broken=None):
        if self.facing < 0 and broken != "cartoon-back":
            return SKY
        orthogonal, parallel = self.hsv
        first = self.steps == 1 or math.acos(abs(self.facing)) / (math.pi / 2) * self.steps < 1
        if self.alpha[0 if first else 1] == 0 and broken != "cartoon-alpha":
            return SKY
        if self.steps == 1:
            return xm.hsv_to_rgb(parallel if broken == "cartoon-single" else orthogonal)
        turn = math.acos(abs(self.facing)) / (math.pi / 2)
        band = int(turn * self.steps)
        w = (band + 0.5) / self.steps
        if broken == "cartoon-bands":
            w = turn
        elif band in (0, self.steps - 1) and broken != "cartoon-ends":
            w = float(band > 0)
        if broken == "cartoon-hsv":
            return xm.lerp(xm.hsv_to_rgb(orthogonal), xm.hsv_to_rgb(parallel), w)
        hue = orthogonal[0] + w * shorter_turn(parallel[0] - orthogonal[0])
        return xm.hsv_to_rgb((hue % 1.0, *xm.lerp(orthogonal[1:], parallel[1:], w)))


def shorter_turn(turn):
    """The shorter way round for a difference of hues, in turns."""
    return (turn + 0.5) % 1.0 - 0.5


class EdgeAndSilhouette(StyledVoxel):
    rules = {
        "edge-mix": Rule("41.4.5", "Beyond gradientThreshold from the view direction the colour is "
                         "the voxel's times |n.V| plus edgeColor times 1 - |n.V|."),
        "edge-threshold": Rule("41.4.5", "Within gradientThreshold of the view direction the "
                               "voxel's colour is unchanged."),
        "edge-both-sides": Rule("41.4.5", "The absolute value makes a normal facing away act as "
                                "its opposite."),
        "silhouette-retained": Rule("41.4.11", "Opacity is scaled by silhouetteRetainedOpacity "
                                    "plus silhouetteBoundaryOpacity times (1 - |n.V|) to the "
                                    "sharpness: with only the first the voxel keeps its opacity, "
                                    "whatever its normal."),
        "silhouette-boundary": Rule("41.4.11", "With only silhouetteBoundaryOpacity a voxel seen "
                                    "edge-on keeps its opacity and one facing the viewer is "
                                    "transparent."),
    }
    covers = {"EdgeEnhancementVolumeStyle": ("edgeColor", "gradientThreshold", "surfaceNormals"),
              "SilhouetteEnhancementVolumeStyle": (
                  "silhouetteBoundaryOpacity", "silhouetteRetainedOpacity",
                  "silhouetteSharpness", "surfaceNormals")}

    def configure(self, rng):
        self.voxel = random_texel(rng)
        self.mode = rng.choice(("edge", "edge", "edge", "retained", "boundary"))
        self.normal, self.facing = self.draw_normal(rng, front=rng.random() < 0.7)
        self.threshold = rng.choice((0.0, 0.4, 0.8, 1.2))
        if abs(math.acos(abs(self.facing)) - self.threshold) < 0.01:
            self.threshold = 0.0
        self.edge = random_texel(rng)
        self.sharpness = rng.choice((0.5, 1, 2))
        self.edge_on = rng.random() < 0.5
        if self.mode == "boundary":
            # An axis of the image, or straight at the viewer.
            # 127/255 leaves n.V within 0.006 of 0 or of 1; these exponents keep
            # the opacity within a few thousandths of 1 or of 0.
            self.normal = (255, 127, 127) if self.edge_on else (127, 127, 255)
            self.sharpness = 0.5 if self.edge_on else rng.choice((1, 2))

    def scene(self):
        if self.mode == "edge":
            colour = " ".join(f"{c / 255:.6f}" for c in self.edge)
            return self.volume("EdgeEnhancementVolumeStyle",
                               f'edgeColor="{colour} 1" gradientThreshold="{self.threshold}"')
        boundary, retained = (0, 1) if self.mode == "retained" else (1, 0)
        return self.volume("SilhouetteEnhancementVolumeStyle",
                           f'silhouetteBoundaryOpacity="{boundary}" '
                           f'silhouetteRetainedOpacity="{retained}" '
                           f'silhouetteSharpness="{self.sharpness}"')

    def colour(self, x, y, broken=None):
        own = tuple(c / 255 for c in self.voxel)
        if self.mode == "retained":
            return SKY if broken == "silhouette-retained" else own
        if self.mode == "boundary":
            return own if self.edge_on != (broken == "silhouette-boundary") else SKY
        facing = self.facing if broken == "edge-both-sides" else abs(self.facing)
        near = math.acos(max(-1.0, min(1.0, facing))) <= self.threshold
        if near and broken != "edge-threshold":
            return own
        if broken == "edge-mix":
            return own
        return tuple(c * facing + e / 255 * (1 - facing) for c, e in zip(own, self.edge))


FUNCTIONS = ("CONSTANT", "ALPHA1", "ALPHA2", "ONE_MINUS_ALPHA1", "ONE_MINUS_ALPHA2")


class BlendedVolumes(PixelModel):
    rules = {
        "blend-sum": Rule("41.4.1", "The colour is the voxel's times the first weight plus the "
                          "second volume's times the second, clamped to 1."),
        "blend-constant": Rule("41.4.1", "CONSTANT takes weightConstant1 for the first weight and "
                               "weightConstant2 for the second."),
        "blend-alpha": Rule("41.4.1", "ALPHA1 and ALPHA2 weigh by the first and the second "
                            "volume's opacity."),
        "blend-one-minus": Rule("41.4.1", "ONE_MINUS_ALPHA1 and ONE_MINUS_ALPHA2 weigh by one "
                                "less that opacity."),
        "blend-opacity": Rule("41.4.1", "The opacity is blended like the colour: a volume whose "
                              "weights are both 0 is not seen."),
        "blend-first-opacity": Rule("41.4.1", "With no style before it, the volume's own voxels "
                                    "take the default OpacityMapVolumeStyle: their opacity is "
                                    "their first component, not their alpha."),
    }
    covers = {"BlendedVolumeStyle": ("voxels", "weightConstant1", "weightConstant2",
                                     "weightFunction1", "weightFunction2")}

    def configure(self, rng):
        while True:
            # The second volume's red equals its alpha: without a style the
            # opacity is the voxel's by either name.
            self.first = (rng.choice((0, 255, 255)), rng.randrange(256), rng.randrange(256), 255)
            alpha = rng.choice((0, 64, 128, 200, 255))
            self.second = (alpha, rng.randrange(256), rng.randrange(256), alpha)
            self.functions = (rng.choice(FUNCTIONS), rng.choice(FUNCTIONS))
            self.constants = (rng.choice((0.0, 0.25, 0.5, 0.75, 1.0)),
                              rng.choice((0.0, 0.25, 0.5, 0.75, 1.0)))
            # Partly transparent voxels build up over the ray by a step the
            # clause leaves to the browser.
            if self.mix()[3] in (0.0, 1.0):
                return

    def weight(self, i, broken=None):
        name = self.functions[i]
        if name == "CONSTANT":
            return self.constants[1 - i if broken == "blend-constant" else i]
        first = name.endswith("1") != (broken == "blend-alpha")
        alpha = self.opacity(broken) if first else self.second[3] / 255
        if name.startswith("ONE_MINUS") and broken != "blend-one-minus":
            return 1 - alpha
        return alpha

    def opacity(self, broken=None):
        """Ov: the default transfer function at the voxel's first component."""
        return self.first[3 if broken == "blend-first-opacity" else 0] / 255

    def mix(self, broken=None):
        a, b = self.weight(0, broken), self.weight(1, broken)
        if broken == "blend-sum":
            a, b = b, a
        first = (*(p / 255 for p in self.first[:3]), self.opacity(broken))
        return tuple(min(1.0, p * a + q / 255 * b) for p, q in zip(first, self.second))

    def pixels(self):
        return [(24, 24), (39, 41)]

    def scene(self):
        def voxels(texel):
            return f'<PixelTexture3D containerField="voxels" image="4 1 1 1 {packed(*texel)}"/>'

        return scene(
            f'<VolumeData dimensions="1.5 1.5 1">{voxels(self.first)}'
            '<BlendedVolumeStyle containerField="renderStyle" '
            f'weightFunction1="{self.functions[0]}" weightFunction2="{self.functions[1]}" '
            f'weightConstant1="{self.constants[0]}" weightConstant2="{self.constants[1]}">'
            f'{voxels(self.second)}</BlendedVolumeStyle></VolumeData>'
        )

    def colour(self, x, y, broken=None):
        *rgb, opacity = self.mix(broken)
        if broken == "blend-opacity":
            opacity = 1.0
        return tuple(opacity * c + (1 - opacity) * s for c, s in zip(rgb, SKY))


class ProjectedIntensity(PixelModel):
    """A stack of slabs along the ray, each of three equal voxels so that
    interpolated samples reach its value."""

    rules = {
        "project-max": Rule("41.4.8", "MAX shows the largest intensity on the ray."),
        "project-min": Rule("41.4.8", "MIN shows the smallest intensity on the ray."),
        "project-average": Rule("41.4.8", "AVERAGE shows the mean of the voxels on the ray and "
                                "ignores intensityThreshold."),
        "project-first-maximum": Rule("41.4.8", "MAX with an intensityThreshold shows the first "
                                      "maximum past the threshold, from the viewer's side; "
                                      "reading: the first value the ray falls from, so a level "
                                      "stretch that goes on to rise is not a maximum.",
                                      "reading"),
        "project-grey": Rule("41.4.8", "The one intensity fills every colour channel, opaque "
                             "where the voxels have no alpha."),
    }
    covers = {"ProjectionVolumeStyle": ("type", "intensityThreshold")}

    def configure(self, rng):
        self.type = rng.choice(("MAX", "MAX", "MAX", "MIN", "AVERAGE"))
        self.slabs = rng.sample(range(10, 250, 12), rng.choice((2, 3, 4, 5)))    # back to front
        self.threshold = 0.0
        if self.type == "AVERAGE" and rng.random() < 0.5:
            self.threshold = 0.5
        if self.type == "MAX" and rng.random() < 0.7:
            # Between two slab values, below the largest.
            below = rng.choice([v for v in self.slabs if v < max(self.slabs)])
            self.threshold = (below + 6) / 255

    def pixels(self):
        return [(24, 24), (39, 41)]

    def scene(self):
        texels = " ".join(str(v) for v in self.slabs for _ in range(3))
        return scene(
            '<VolumeData dimensions="1.5 1.5 1"><PixelTexture3D containerField="voxels" '
            f'image="1 1 1 {3 * len(self.slabs)} {texels}"/>'
            f'<ProjectionVolumeStyle containerField="renderStyle" type="{self.type}" '
            f'intensityThreshold="{self.threshold:.6f}"/></VolumeData>'
        )

    def first_maximum(self, slabs):
        for i, value in enumerate(slabs):
            if value / 255 > self.threshold and (i + 1 == len(slabs) or slabs[i + 1] < value):
                return value
        raise AssertionError("no slab passes the threshold")

    def colour(self, x, y, broken=None):
        slabs = self.slabs
        if self.type == "AVERAGE":
            value = max(slabs) if broken == "project-average" else sum(slabs) / len(slabs)
        elif self.type == "MIN":
            value = max(slabs) if broken == "project-min" else min(slabs)
        elif self.threshold:
            order = slabs if broken == "project-first-maximum" else slabs[::-1]
            value = self.first_maximum(order)
        else:
            value = min(slabs) if broken == "project-max" else max(slabs)
        value /= 255
        return (value, 0.0, 0.0) if broken == "project-grey" else (value,) * 3


MODELS = [VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals, CartoonBands,
          EdgeAndSilhouette, BlendedVolumes, ProjectedIntensity]

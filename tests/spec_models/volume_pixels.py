"""Pixels decided by the X3D volume opacity and segment-selection rules."""

import math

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


MODELS = [VolumeOpacity, VolumeSegments, IsoContour, VolumeNormals]

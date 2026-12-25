"""GaussianSplats (4.1 draft §43.4.1) under the §23.2.3 viewing model.

ADR-0116 fixes the filter, a renderer choice. On the optical axis the
perspective Jacobian is a uniform scale and the ellipse's principal axes
are known. Predict its colour directly in those axes, without a conic.

SplatHarmonics looks at one round splat from random directions. The draft gives the
coefficients no more than names, which are those of the glTF extension
KHR_gaussian_splatting, and the model takes the basis from there.
"""

import math
import random

from . import x3dmath as xm
from .framework import Rule
from .pbr import decode_srgb, encode_srgb
from .pixels import SIZE, PixelModel


class GaussianSplats(PixelModel):
    covers = {"GaussianSplats": ("scales", "orientations", "opacities",
                                 "sphericalHarmonicsDegree0Coef0")}
    rules = {
        "smooth": Rule("23.2.3", "The finest local spread sets the 3D smoothing variance.", "reading"),
        "volume": Rule("23.2.3", "Smoothing preserves the integral in three dimensions.", "reading"),
        "mip": Rule("23.2.3", "The projected variance grows by 0.3 square pixels.", "reading"),
        "area": Rule("23.2.3", "The pixel filter preserves the projected integral.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.distance = rng.choice((4, 8, 16, 64))
        self.ortho = rng.choice((True, False))
        self.scales = (rng.choice((0.25, 0.5, 1)), rng.choice((0.125, 0.25, 0.5)),
                       rng.choice((0.125, 0.25, 0.5)))
        self.angle = rng.choice((0, math.pi / 4, math.pi / 2))
        self.opacity = rng.choice((0.5, 0.75, 1))

    def scene(self) -> str:
        sx, sy, sz = self.scales
        z, w = math.sin(self.angle / 2), math.cos(self.angle / 2)
        if self.ortho:
            h = self.distance * 0.75
            camera = f'<OrthoViewpoint position="0 0 10" fieldOfView="{-h} {-h} {h} {h}"/>'
        else:
            camera = f'<Viewpoint position="0 0 {self.distance}" fieldOfView="1.5"/>'
        return (
            f'<X3D profile="Full" version="4.1"><Scene>{camera}'
            '<Background skyColor="0 0 0"/>'
            f'<GaussianSplats positions="0 0 0" orientations="0 0 {z} {w}" '
            f'scales="{sx} {sy} {sz}" opacities="{self.opacity}" '
            'sphericalHarmonicsDegree0Coef0="2 0 -2"/></Scene></X3D>'
        )

    def pixels(self):
        c = SIZE // 2
        return [(c + x, c + y) for x in (0, 1, 2, 4, 8, 12) for y in (-3, -1, 0, 1, 4)]

    def alpha(self, x, y, broken=None):
        variance = 0 if broken == "smooth" else 0.2 * min(self.scales) ** 2
        vx, vy, vz = (s * s + variance for s in self.scales)
        peak = self.opacity
        if broken != "volume":
            peak *= math.prod(self.scales) / math.sqrt(vx * vy * vz)
        half_height = self.distance * (0.75 if self.ortho else math.tan(0.75))
        zoom = SIZE / (2 * half_height)
        xx, yy = vx * zoom**2, vy * zoom**2
        mip = 0 if broken == "mip" else 0.3
        if broken != "area":
            peak *= math.sqrt(xx * yy / ((xx + mip) * (yy + mip)))
        dx, dy = x + 0.5 - SIZE / 2, SIZE / 2 - y - 0.5
        c, s = math.cos(self.angle), math.sin(self.angle)
        radius2 = (dx * c + dy * s)**2 / (xx + mip) + (dy * c - dx * s)**2 / (yy + mip)
        alpha = min(0.99, peak * math.exp(-radius2 / 2))
        if radius2 > 9 or alpha < 1 / 255:
            alpha = 0
        return alpha

    def colour(self, x, y, broken=None):
        alpha = self.alpha(x, y, broken)
        # Degree-zero sRGB over black, with linear source-over (ADR-0120).
        return encode_srgb(alpha), encode_srgb(decode_srgb(0.5) * alpha), 0


def basis(direction):
    """The real spherical harmonics of degrees 0 to 3 along a unit vector, each degree by
    order from -l to l, with the Condon-Shortley phase."""
    x, y, z = direction
    a, b, c = (math.sqrt(v / math.pi) for v in (3 / 4, 15 / 4, 5 / 16))
    d, e, f, g = (math.sqrt(v / math.pi) for v in (35 / 32, 105 / 4, 21 / 32, 7 / 16))
    return (math.sqrt(1 / (4 * math.pi)),
            -a * y, a * z, -a * x,
            b * x * y, -b * y * z, c * (3 * z * z - 1), -b * x * z, b / 2 * (x * x - y * y),
            -d * y * (3 * x * x - y * y), e * x * y * z, -f * y * (5 * z * z - 1), g * z * (5 * z * z - 3),
            -f * x * (5 * z * z - 1), e / 2 * z * (x * x - y * y), -d * x * (x * x - 3 * y * y))


class SplatHarmonics(GaussianSplats):
    """The colour of a round splat by the direction it is seen from."""

    NAMES = tuple(f"sphericalHarmonicsDegree{degree}Coef{n}" for degree in range(4) for n in range(2 * degree + 1))
    covers = {"GaussianSplats": NAMES}
    rules = {
        "direction": Rule("23.2.3", "The colour is 0.5 plus the sum of the coefficients times the real "
                          "spherical harmonics along the ray from the eye to the splat's centre.", "reading"),
        "order": Rule("23.2.3", "Coefficient n of a degree l is that of order n - l.", "reading"),
        "frame": Rule("23.2.3", "The harmonics turn with the transform that holds the node, and not with the "
                      "orientation of the splat.", "reading"),
        "negative": Rule("23.2.3", "A channel whose sum is below zero is black.", "reading"),
        "bright": Rule("23.2.3", "A channel whose sum is above one counts as one.", "reading"),
        "partial": Rule("23.2.3", "The degrees above the last one that is given are zero.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.distance, self.ortho, self.scales, self.opacity = 8, False, (1, 1, 1), 1
        self.angle = rng.choice((0, 0.75, 2))
        self.turn = (*xm.normalize([rng.uniform(-1, 1) for _ in range(3)]), rng.uniform(-3, 3))
        self.degree = rng.choice((1, 2, 3, 3, 3))
        self.sums = [[round(rng.uniform(-0.6, 0.6), 3) for _ in range(3)] for _ in range((self.degree + 1) ** 2)]

    def scene(self) -> str:
        fields = " ".join(f'{name}="{" ".join(map(str, value))}"' for name, value in zip(self.NAMES, self.sums))
        z, w = math.sin(self.angle / 2), math.cos(self.angle / 2)
        return ('<X3D profile="Full" version="4.1"><Scene><Viewpoint position="0 0 8" fieldOfView="1.5"/>'
                f'<Background skyColor="0 0 0"/><Transform rotation="{" ".join(map(str, self.turn))}">'
                f'<GaussianSplats positions="0 0 0" orientations="0 0 {z} {w}" scales="1 1 1" opacities="1" '
                f'{fields}/></Transform></Scene></X3D>')

    def pixels(self):
        c = SIZE // 2
        return [(c, c), (c - 3, c + 2), (c + 5, c)]

    def colour(self, x, y, broken=None):
        ray = (0.0, 0.0, 1.0 if broken == "direction" else -1.0)
        if broken != "frame":
            ray = xm.rotate(xm.quat((*self.turn[:3], -self.turn[3])), ray)
        waves = basis(ray)
        if broken == "order":
            waves = [w for degree in range(4) for w in reversed(waves[degree ** 2:(degree + 1) ** 2])]
        sums = self.sums + [[1.0] * 3] * (16 - len(self.sums)) if broken == "partial" else self.sums
        alpha = self.alpha(x, y)
        channels = [0.5 + sum(row[c] * w for row, w in zip(sums, waves)) for c in range(3)]
        channels = [abs(v) if broken == "negative" else max(0.0, v) for v in channels]
        if broken != "bright":
            channels = [min(1.0, v) for v in channels]
        return tuple(encode_srgb(min(1.0, decode_srgb(v) * alpha)) for v in channels)


MODELS = [GaussianSplats, SplatHarmonics]

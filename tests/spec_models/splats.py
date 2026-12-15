"""GaussianSplats (4.1 draft §43.4.1) under the §23.2.3 viewing model.

On the optical axis the perspective Jacobian is a uniform scale. Predict
the filter in the ellipse's principal axes (ADR-0116) and the linear-light
composite over a known background (ADR-0117).
"""

import math
import random

from .framework import Rule
from .pbr import decode_srgb, encode_srgb
from .pixels import SIZE, PixelModel


class GaussianSplats(PixelModel):
    covers = {"GaussianSplats": ("positions", "scales", "orientations", "opacities", "colorSpace",
                                 "sphericalHarmonicsDegree0Coef0")}
    rules = {
        "smooth": Rule("23.2.3", "The finest local spread sets the 3D smoothing variance.", "reading"),
        "volume": Rule("23.2.3", "Smoothing preserves the integral in three dimensions.", "reading"),
        "mip": Rule("23.2.3", "The projected variance grows by 0.3 square pixels.", "reading"),
        "area": Rule("23.2.3", "The pixel filter preserves the projected integral.", "reading"),
        "linear": Rule("23.2.3", "Splats blend with each other and the scene in linear light.", "reading"),
        "order": Rule("23.2.3", "The nearer splat composites over the farther one.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        self.distance = rng.choice((4, 8, 16, 64))
        self.ortho = rng.choice((True, False))
        self.scales = (rng.choice((0.25, 0.5, 1)), rng.choice((0.125, 0.25, 0.5)),
                       rng.choice((0.125, 0.25, 0.5)))
        self.angle = rng.choice((0, math.pi / 4, math.pi / 2))
        self.opacity = rng.choice((0.5, 0.75, 1))
        self.pair = self.angle == 0

    def scene(self) -> str:
        sx, sy, sz = self.scales
        z, w = math.sin(self.angle / 2), math.cos(self.angle / 2)
        if self.ortho:
            h = self.distance * 0.75
            camera = f'<OrthoViewpoint position="0 0 10" fieldOfView="{-h} {-h} {h} {h}"/>'
        else:
            camera = f'<Viewpoint position="0 0 {self.distance}" fieldOfView="1.5"/>'
        # In the axis-aligned case put the farther, linear splat last in the file.
        far = (
            f'<GaussianSplats positions="0 0 {-self.distance}" orientations="0 0 0 1" '
            f'scales="{sx} {sy} {sz}" opacities="0.75" colorSpace="LIN_REC709_DISPLAY" '
            'sphericalHarmonicsDegree0Coef0="-2 0 2"/>'
        ) if self.pair else ""
        sky = "0.2 0.4 0.6" if self.pair else "0 0 0"
        return (
            f'<X3D profile="Full" version="4.1"><Scene>{camera}'
            f'<Background skyColor="{sky}"/>'
            f'<GaussianSplats positions="0 0 0" orientations="0 0 {z} {w}" '
            f'scales="{sx} {sy} {sz}" opacities="{self.opacity}" '
            f'sphericalHarmonicsDegree0Coef0="2 0 -2"/>{far}</Scene></X3D>'
        )

    def pixels(self):
        c = SIZE // 2
        return [(c + x, c + y) for x in (0, 1, 2, 4, 8, 12) for y in (-3, -1, 0, 1, 4)]

    def alpha(self, x, y, far, broken):
        variance = 0 if broken == "smooth" else 0.2 * min(self.scales) ** 2
        vx, vy, vz = (s * s + variance for s in self.scales)
        peak = 0.75 if far else self.opacity
        if broken != "volume":
            peak *= math.prod(self.scales) / math.sqrt(vx * vy * vz)
        distance = self.distance * (2 if far and not self.ortho else 1)
        half_height = distance * (0.75 if self.ortho else math.tan(0.75))
        zoom = SIZE / (2 * half_height)
        xx, yy = vx * zoom**2, vy * zoom**2
        mip = 0 if broken == "mip" else 0.3
        if broken != "area":
            peak *= math.sqrt(xx * yy / ((xx + mip) * (yy + mip)))
        dx, dy = x + 0.5 - SIZE / 2, SIZE / 2 - y - 0.5
        c, s = math.cos(self.angle), math.sin(self.angle)
        radius2 = (dx * c + dy * s)**2 / (xx + mip) + (dy * c - dx * s)**2 / (yy + mip)
        alpha = min(0.99, peak * math.exp(-radius2 / 2))
        return 0 if radius2 > 9 or alpha < 1 / 255 else alpha

    def colour(self, x, y, broken=None):
        near = self.alpha(x, y, False, broken)
        far = self.alpha(x, y, True, broken) if self.pair else 0
        sky = (0.2, 0.4, 0.6) if self.pair else (0, 0, 0)
        front = (1, 0.5, 0)  # sRGB
        back = (0, 0.5, 1)   # linear
        if broken == "linear":
            back = tuple(encode_srgb(c) for c in back)
        else:
            front = tuple(decode_srgb(c) for c in front)
            sky = tuple(decode_srgb(c) for c in sky)
        if broken == "order":
            front, back, near, far = back, front, far, near
        rgb = tuple(near * f + (1 - near) * (far * b + (1 - far) * s)
                    for f, b, s in zip(front, back, sky))
        return rgb if broken == "linear" else tuple(encode_srgb(c) for c in rgb)


MODELS = [GaussianSplats]

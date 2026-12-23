"""The backdrop of Background and TextureBackground, read from §24.2.1.

A scene holds nothing but the bound background, so every pixel's colour follows
from the direction of its ray: a band of the sky or the ground, or a texel of
one of six images. An image is four solid quadrants of 4 x 4 texels. Samples
within a texel's width of a quadrant's edge depend on the filter and are open.
"""

from __future__ import annotations

import copy
import math
import random
import struct
import zlib

from . import x3dmath as xm
from .environment_light import AXES, FACES
from .framework import Rule
from .lighting import colour, g, text, turn, unit
from .pixels import SIZE, PixelModel
from .texture_formats import chunk

BLACK = (0.0, 0.0, 0.0)
FAR = 40.0                      # a finite sphere's radius, for the falsified "infinite"
QUADRANT = 4                    # texels along a quadrant's side
MARGIN = 0.6 / QUADRANT         # a little over half a texel, on a face from -1 to 1
PNG_COLOUR_TYPE = {1: 0, 2: 4, 3: 2, 4: 6}


def band(angles, colours, angle, stepped=False):
    """The colour of concentric rings at an angle from the pole of the first colour."""
    if not angles or angle >= angles[-1]:
        return colours[-1]
    low = 0.0
    for i, high in enumerate(angles):
        if angle < high:
            weight = 0.0 if stepped else (angle - low) / (high - low)
            return xm.lerp(colours[i], colours[i + 1], weight)
        low = high
    raise AssertionError("an angle below the last lies in a band")


class BackgroundPanorama(PixelModel):
    rules = {
        "sky-zenith": Rule("24.2.1", "skyAngle is measured from the zenith, where the first "
                           "skyColor stands."),
        "sky-linear": Rule("24.2.1", "The sky's colour is interpolated linearly between the "
                           "specified values."),
        "sky-last": Rule("24.2.1", "From the last skyAngle to the nadir the sky has the last skyColor."),
        "ground-nadir": Rule("24.2.1", "groundAngle is measured from the nadir, where the first "
                             "groundColor stands."),
        "ground-linear": Rule("24.2.1", "The ground's colour is interpolated linearly between the "
                              "specified values."),
        "ground-front": Rule("24.2.1", "The ground appears in front of the sky where they overlap."),
        "ground-end": Rule("24.2.1", "There is no ground above the last groundAngle."),
        "face-place": Rule("24.2.1", "Front, back, left, right, top and bottom name the cube's faces "
                           "towards -Z, +Z, -X, +X, +Y and -Y."),
        "face-side": Rule("24.2.1", "The four side images stand upright and unmirrored, seen from "
                          "the origin with +Y up."),
        "face-top": Rule("24.2.1", "The top image has +Z as its up direction and the bottom image "
                         "has -Z."),
        "panorama-front": Rule("24.2.1", "The panorama lies between the ground and sky and the viewer."),
        "panorama-alpha": Rule("24.2.1", "The alpha of a two or four component image lets the "
                               "ground and sky show through."),
        "panorama-grey": Rule("24.2.1", "A one or two component image is greyscale."),
        "rotation": Rule("24.2.1", "The background turns with the accumulated rotations of its "
                         "ancestors."),
        "scale": Rule("24.2.1", "The scaling of the ancestors is ignored."),
        "infinite": Rule("24.2.1", "The backdrop does not translate with respect to the viewer, "
                         "wherever the viewer or the node stands."),
        "fog": Rule("24.2.1", "A bound Fog leaves the background as it is."),
        "transparency": Rule("24.3.1", "The backdrop of a layer covers the layers below by one less "
                             "its transparency; the clause names the field without a description.",
                             "reading"),
    }
    covers = {
        "Background": ("skyAngle", "skyColor", "groundAngle", "groundColor", "transparency",
                       *(f"{face}Url" for face in FACES)),
        "TextureBackground": ("skyAngle", "skyColor", "groundAngle", "groundColor", "transparency",
                              *(f"{face}Texture" for face in FACES)),
    }

    def configure(self, rng: random.Random) -> None:
        self.node = rng.choice(("Background", "TextureBackground"))
        self.eye = (*unit(rng), g(rng, -3, 3, 32))
        self.half = math.tan(rng.choice((0.7, 1.0, 1.4)) / 2)
        self.position = tuple(g(rng, -8, 8, 8) for _ in range(3))
        self.sky = self.rings(rng, math.pi, rng.randrange(4))
        self.ground = (self.rings(rng, math.pi / 2, rng.choice((1, 2, 3)))
                       if rng.random() < 0.7 else None)
        # Outer to inner Transforms.
        self.frames = [(tuple(g(rng, -8, 8, 8) for _ in range(3)), (*unit(rng), g(rng, -3, 3, 32)),
                        tuple(rng.choice((0.5, 1.0, 2.0)) for _ in range(3)))
                       for _ in range(rng.choice((0, 1, 2)))]
        self.faces = {}
        if rng.random() < 0.6:
            for face in rng.sample(FACES, rng.choice((1, 3, 6))):
                components = rng.randrange(1, 5)
                self.faces[face] = (components, tuple(
                    self.texel(rng, components) for _ in range(4)))
        self.fog = colour(rng) if rng.random() < 0.3 else None
        # The colour of a layer below, and this layer's transparency.
        self.below, self.transparency = None, 0.0
        if rng.random() < 0.25:
            self.below, self.transparency = colour(rng), g(rng, 0, 1, 8)

    @staticmethod
    def rings(rng, reach, count):
        """Non-decreasing angles and their colours; two equal angles make a sharp edge."""
        angles = sorted(xm.f32(rng.uniform(0.15, 0.95) * reach) for _ in range(count))
        if count > 1 and rng.random() < 0.3:
            angles[1] = angles[0]
        return angles, [colour(rng) for _ in range(count + 1)]

    @staticmethod
    def texel(rng, components):
        """Red, green, blue and alpha bytes a pixel of that many components can hold."""
        rgb = tuple(rng.randrange(256) for _ in range(3))
        if components < 3:
            rgb = rgb[:1] * 3
        return (*rgb, 255 if components % 2 else rng.choice((0, 90, 180, 255)))

    # ---- the scene

    def rows(self, face):
        """The image's texels from its top row down."""
        _, quadrants = self.faces[face]     # top left, top right, bottom left, bottom right
        for half in (0, 1):
            row = [quadrants[2 * half]] * QUADRANT + [quadrants[2 * half + 1]] * QUADRANT
            yield from [row] * QUADRANT

    @staticmethod
    def channels(texel, components):
        return texel[:1 if components < 3 else 3] + (texel[3:] if components % 2 == 0 else ())

    def files(self):
        if self.node != "Background":
            return {}
        size = 2 * QUADRANT
        out = {}
        for face, (components, _) in self.faces.items():
            data = b"".join(b"\0" + b"".join(bytes(self.channels(t, components)) for t in row)
                            for row in self.rows(face))
            header = struct.pack(">IIBBBBB", size, size, 8, PNG_COLOUR_TYPE[components], 0, 0, 0)
            out[f"{face}.png"] = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                                  + chunk(b"IDAT", zlib.compress(data)) + chunk(b"IEND", b""))
        return out

    def element(self):
        fields = f'skyAngle="{text(self.sky[0])}" skyColor="{" ".join(map(text, self.sky[1]))}"'
        if self.ground:
            fields += (f' groundAngle="{text(self.ground[0])}" '
                       f'groundColor="{" ".join(map(text, self.ground[1]))}"')
        if self.below is not None:
            fields += f' transparency="{self.transparency}"'
        body = ""
        for face, (components, _) in self.faces.items():
            if self.node == "Background":
                fields += f""" {face}Url='"{face}.png"'"""
                continue
            # PixelTexture lists the bottom row first.
            texels = " ".join("0x" + bytes(self.channels(t, components)).hex()
                              for row in reversed(list(self.rows(face))) for t in row)
            body += (f'<PixelTexture containerField="{face}Texture" '
                     f'image="{2 * QUADRANT} {2 * QUADRANT} {components} {texels}"/>')
        return f"<{self.node} {fields}>{body}</{self.node}>"

    def scene(self):
        body = self.element()
        for translation, rotation, scale in reversed(self.frames):
            body = (f'<Transform translation="{text(translation)}" rotation="{text(rotation)}" '
                    f'scale="{text(scale)}">{body}</Transform>')
        body = (f'<Viewpoint position="{text(self.position)}" orientation="{text(self.eye)}" '
                f'fieldOfView="{xm.fmt32(2 * math.atan(self.half))}"/>'
                '<NavigationInfo headlight="false"/>' + body)
        if self.fog is not None:
            body += f'<Fog color="{text(self.fog)}" visibilityRange="5"/>'
        if self.below is not None:
            body = (f'<LayerSet activeLayer="2" order="1 2"><Layer><Background skyColor="{text(self.below)}"/>'
                    f'</Layer><Layer>{body}</Layer></LayerSet>')
        return f'<X3D profile="Full" version="4.0"><Scene>{body}</Scene></X3D>'

    def pixels(self):
        return [(x, y) for x in range(4, SIZE, 11) for y in range(4, SIZE, 11)]

    def simpler(self):
        out = []

        def put(**fields):
            variant = copy.copy(self)
            for name, value in fields.items():
                setattr(variant, name, value)
            out.append(variant)

        if self.below is not None:
            put(below=None, transparency=0.0)
        if self.fog is not None:
            put(fog=None)
        for i in range(len(self.frames)):
            put(frames=self.frames[:i] + self.frames[i + 1:])
        for face in self.faces:
            put(faces={k: v for k, v in self.faces.items() if k != face})
        if self.ground:
            put(ground=None)
        if self.sky[0]:
            put(sky=(self.sky[0][:-1], self.sky[1][:-1]))
        return out

    # ---- the prediction

    def direction(self, x, y, broken):
        """The ray through a pixel, in the background's own coordinate system."""
        ray = turn(self.eye, ((2 * (x + 0.5) / SIZE - 1) * self.half,
                              (1 - 2 * (y + 0.5) / SIZE) * self.half, -1.0))
        if broken == "infinite":
            ray = xm.add(self.position, xm.scale(xm.normalize(ray), FAR))
        for translation, rotation, scale in self.frames:
            if broken == "infinite":
                ray = xm.sub(ray, translation)
            if broken != "rotation":
                ray = turn(rotation, ray, inverse=True)
            if broken == "scale":
                ray = tuple(c / s for c, s in zip(ray, scale))
        return xm.normalize(ray)

    def backdrop(self, d, broken):
        """The ground or the sky; None at an edge between two of their colours."""
        up = math.acos(max(-1.0, min(1.0, d[1])))
        down = math.pi - up
        if any(abs(up - a) < 0.002 for a in self.sky[0]):
            return None
        sky = band(*self.sky, down if broken == "sky-zenith" else up, broken == "sky-linear")
        if broken == "sky-last" and self.sky[0] and up > self.sky[0][-1]:
            sky = BLACK
        if not self.ground:
            return sky
        angles, colours = self.ground
        if any(abs(down - a) < 0.002 for a in angles):
            return None
        end = math.pi / 2 if broken == "ground-end" else angles[-1]
        if down >= end or broken == "ground-front":
            return sky
        return band(angles, colours, angles[-1] - down if broken == "ground-nadir" else down,
                    broken == "ground-linear")

    def image(self, d, broken):
        """The panorama's texel as RGBA bytes: () where there is no image, None where it is open."""
        for name in FACES:
            forward, right, up = AXES[name]
            depth = xm.dot(d, forward)
            if depth < max(abs(c) for c in d) - 1e-9:
                continue
            u, v = xm.dot(d, right) / depth, xm.dot(d, up) / depth
            if max(abs(u), abs(v)) > 1 - MARGIN:
                return None         # the edges of the cube, whether or not both sides have images
            if min(abs(u), abs(v)) < MARGIN:
                return None if name in self.faces else ()
            if broken == "face-place":
                name = FACES[FACES.index(name) ^ 1]
            if name not in self.faces:
                return ()
            if broken == "face-side" and name not in ("top", "bottom"):
                u = -u
            if broken == "face-top" and name in ("top", "bottom"):
                u, v = -u, -v
            return self.faces[name][1][2 * (v < 0) + (u > 0)]
        raise AssertionError("a direction points at one face")

    def colour(self, x, y, broken=None):
        d = self.direction(x, y, broken)
        shown = self.backdrop(d, broken)
        if shown is None:
            return None
        if self.faces and broken != "panorama-front":
            texel = self.image(d, broken)
            if texel is None:
                return None
            if texel:
                if self.transparency:
                    return None     # whether the field reaches the images is not said
                r, green, b, alpha = (c / 255 for c in texel)
                if broken == "panorama-alpha":
                    alpha = 1.0
                if broken == "panorama-grey" and r == green == b:
                    green = b = 0.0
                shown = xm.lerp(shown, (r, green, b), alpha)
        if self.fog is not None and broken == "fog":
            shown = self.fog
        if self.below is not None and broken != "transparency":
            shown = xm.lerp(shown, self.below, self.transparency)
        return shown


MODELS = [BackgroundPanorama]

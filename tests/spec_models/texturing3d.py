"""Texturing3D component (ISO/IEC 19775-1 clause 33), read from the clause.

A quad seen from the front cuts through a small volume of texels, given by a
PixelTexture3D or a ComposedTexture3D. Its 3D or 4D texture coordinates are
linear over the quad, and a transform may move, turn and scale them.
NamedVolumeTexture adds ImageTexture3D (an NRRD file) and mapping names that
pick one of two coordinate nodes and transforms, which a renderer can lack
while it draws the rest. ProjectedCoordinates gives a 4D coordinate node a
fourth component that varies over the quad. A volume is sampled at the nearest texel, or, where the
scene leaves the filter to the browser, only where the texels around the
sample agree.
"""

from __future__ import annotations

import copy
import itertools
import math
import random

from . import x3dmath as xm
from .framework import Rule
from .lighting import g, text, unit
from .pixels import PixelModel
from .texture_descriptors import CORNERS, pixel_position, quad, rgb, scene
from .texturing import BORDER

BOUNDARY = ("REPEAT", "CLAMP", "CLAMP_TO_EDGE", "CLAMP_TO_BOUNDARY", "MIRRORED_REPEAT")
AXES = "STR"
SAMPLING = ("repeatR", "repeatS", "repeatT", "textureProperties")
MARGIN = 0.03       # texels: a nearest sample this close to a texel's edge is open


def wrapped(index: int, count: int, mode: str):
    """The texel that index i of a direction with `count` texels reads; BORDER beyond them."""
    if mode == "CLAMP_TO_BOUNDARY" and not 0 <= index < count:
        return BORDER
    if mode == "REPEAT":
        return index % count
    if mode == "MIRRORED_REPEAT":
        index %= 2 * count
        return min(index, 2 * count - 1 - index)
    return min(count - 1, max(0, index))


class VolumeTexture(PixelModel):
    """Where a 3D texture is read, and which texel of its data lies there."""

    nodes = ("PixelTexture3D", "ComposedTexture3D")
    names = False           # whether to generate mapping names
    covers = {
        "PixelTexture3D": ("image", *SAMPLING),
        "ComposedTexture3D": ("texture", *SAMPLING),
        "TextureProperties": ("borderColor", "boundaryModeR"),
        "TextureCoordinate3D": ("point",),
        "TextureCoordinate4D": ("point",),
        "TextureTransform3D": ("center", "rotation", "scale", "translation"),
        "TextureTransformMatrix3D": ("matrix",),
    }
    rules = {
        "header": Rule(
            "33.4.3", "An image lists its component count, then its width, height and depth."),
        "rows": Rule(
            "5.3.6", "Each plane of an image lists its texels left to right, bottom to top."),
        "planes": Rule(
            "33.4.1", "The first image of a ComposedTexture3D lies at depth 0 and each one after "
            "it further along R."),
        "volume-planes": Rule(
            "33.2.2", "A volume's 2D planes are ordered in depth, the first at R = 0.", "reading"),
        "source-repeat": Rule(
            "33.4.1", "The repeat fields of a ComposedTexture3D's source textures are ignored."),
        "repeat-default": Rule(
            "33.3.1", "The repeat fields of a 3D texture default to FALSE, so it is clamped."),
        "repeat-s": Rule("33.3.1", "repeatS TRUE repeats the volume along S."),
        "repeat-t": Rule("33.3.1", "repeatT TRUE repeats the volume along T."),
        "repeat-r": Rule("33.3.1", "repeatR TRUE repeats the volume along R."),
        "boundary-r": Rule(
            "18.4.9", "boundaryModeR of a TextureProperties node decides what lies past the "
            "volume along R."),
        "border": Rule(
            "18.4.9", "CLAMP_TO_BOUNDARY reads borderColor beyond the volume, as for a 2D texture.",
            "reading"),
        "properties": Rule(
            "18.4.9", "A texture with a TextureProperties node ignores its repeat fields."),
        "third-coordinate": Rule(
            "33.4.4", "The third component of a texture coordinate is the depth in the volume."),
        "homogeneous": Rule(
            "33.4.5", "A TextureCoordinate4D is homogeneous: (s, t, r) divided by the fourth "
            "component."),
        "translation": Rule("33.4.6", "The translation is added to the coordinates."),
        "rotation": Rule(
            "33.4.6", "A positive rotation turns the coordinates counterclockwise about its axis."),
        "scale": Rule("33.4.6", "The scale multiplies the coordinates of each direction."),
        "order": Rule(
            "33.4.6", "The transform translates, then rotates, then scales, in the order of the "
            "numbered list; a later sentence rotates after the scale (finding "
            "TEX3D-TRANSFORM-ORDER).", "reading"),
        "centre": Rule(
            "33.4.6", "The rotation and scale leave -center in place, as the matrix of 18.4.10 "
            "does for the 2D node (finding TEX-TRANSFORM-CENTRE).", "reading"),
        "matrix": Rule(
            "33.4.7", "TextureTransformMatrix3D multiplies the coordinates by its matrix."),
        "matrix-rows": Rule(
            "5.3.11", "The matrix is row-major with the translation in its fourth row."),
        "defaults-s": Rule(
            "33.2.4", "Without texture coordinates S runs from 0 at the least X of the geometry "
            "to 1 at the greatest."),
        "defaults-t": Rule(
            "33.2.4", "T is 0 at the least Y of the geometry and 1 at the greatest, as the first "
            "statement of the list says; a later one words it as top to bottom.", "reading"),
        "defaults-material": Rule(
            "33.2.4", "A 3D texture in a material field leaves the geometry's own default "
            "coordinates alone, which on an IndexedFaceSet follow its longest side."),
    }

    def configure(self, rng: random.Random) -> None:
        self.node = rng.choice(self.nodes)
        self.half_height = rng.choice((1.0, 1.5, 2.0))
        self.nearest = rng.random() < 0.6
        self.properties = ({f"boundaryMode{a}": rng.choice(BOUNDARY) for a in AXES
                            if rng.random() < 0.7} if self.nearest else None)
        self.border = tuple(g(rng, 0, 1) for _ in range(3))
        self.repeats = {f"repeat{a}": rng.random() < 0.6 for a in AXES if rng.random() < 0.6}
        self.source_repeats = rng.choice(("TRUE", "FALSE", "")).lower()
        self.in_material = rng.random() < 0.5
        self.coordinates = rng.choice(("3D", "3D", "4D", "4D", None))

        # The volume. Where the filter is the browser's every texel is doubled.
        self.double = 1 if self.nearest else 2
        logical = [rng.choice((1, 2, 4)) if self.nearest else rng.choice((1, 2)) for _ in AXES]
        if self.node == "ImageTexture3D":
            logical[1] = 1          # the clause does not say which row of a file is lowest
        if self.coordinates is None:
            logical[2] = 1          # a flat quad has no extent for R
        if math.prod(logical) == 1:
            logical[0] = 2
        self.logical = tuple(logical)
        self.size = tuple(n * self.double if n > 1 else n for n in logical)
        colours = [(r, b, c) for r in (0, 96, 176, 255) for b in (0, 96, 176, 255)
                   for c in (0, 96, 176, 255)]
        self.texels = rng.sample(colours, math.prod(logical))

        # Coordinates: c + x a + y b over the quad, and a decoy node before or after it.
        steps = (0.0, 0.25, -0.25, 0.375, 0.5)
        while True:
            self.along_x = tuple(rng.choice(steps) for _ in AXES)
            self.along_y = tuple(rng.choice(steps) for _ in AXES)
            if any(self.along_x) and any(self.along_y) and self.along_x != self.along_y:
                break
        self.start = tuple(g(rng, -0.75, 1.25, 16) for _ in AXES)
        self.w = rng.choice((0.5, 2.0, 4.0))
        self.named = (self.names and self.in_material and self.coordinates is not None
                      and rng.random() < 0.8)
        self.decoy_first = rng.random() < 0.8

        self.transform = None
        if self.coordinates is not None and rng.random() < 0.6:
            self.transform = rng.choice(("TextureTransform3D", "TextureTransformMatrix3D"))
        self.translation = tuple(g(rng, -1, 1, 8) for _ in AXES)
        self.rotation = (*rng.choice(((0.0, 0.0, 1.0), (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), unit(rng))),
                         rng.choice((0.0, g(rng, -2, 2, 8))))
        self.scale = tuple(rng.choice((1.0, 1.0, 2.0, 0.5, -1.0)) for _ in AXES)
        self.centre = rng.choice(((0.0, 0.0, 0.0), tuple(g(rng, -1, 1, 8) for _ in AXES)))
        rows = [[1.0 if i == j else 0.0 for j in range(3)] for i in range(3)]
        for _ in range(rng.randint(0, 3)):
            rows[rng.randrange(3)][rng.randrange(3)] = rng.choice((0.5, -1.0, 1.5, 0.25))
        self.matrix = (*(tuple(row) for row in rows), self.translation)

    # ---- the scene

    def stored(self) -> list[tuple]:
        """Texels in the order an image lists them."""
        w, h, _ = self.logical
        return [self.texels[(k * h + j) * w + i]
                for k, j, i in ((k // self.repeat(2), j // self.repeat(1), i // self.repeat(0))
                                for k in range(self.size[2]) for j in range(self.size[1])
                                for i in range(self.size[0]))]

    def repeat(self, axis: int) -> int:
        return self.size[axis] // self.logical[axis]

    def files(self) -> dict[str, bytes]:
        if self.node != "ImageTexture3D":
            return {}
        sizes = " ".join(str(n) for n in self.size)
        header = (f"NRRD0004\ntype: uchar\ndimension: 4\nsizes: 3 {sizes}\n"
                  "kinds: RGB-color space space space\nencoding: raw\n\n")
        return {"volume.nrrd": header.encode() + bytes(c for t in self.stored() for c in t)}

    def texture(self, container: str) -> str:
        attrs = f' containerField="{container}"' + "".join(
            f' {name}="{str(value).lower()}"' for name, value in self.repeats.items())
        body = ""
        if self.nearest:
            modes = "".join(f' {name}="{value}"' for name, value in self.properties.items())
            body = ('<TextureProperties minificationFilter="NEAREST_PIXEL" '
                    f'magnificationFilter="NEAREST_PIXEL" borderColor="{text(self.border)} 1"{modes}/>')
        w, h, d = self.size
        words = [f"0x{r << 16 | g << 8 | b:06X}" for r, g, b in self.stored()]
        if self.node == "PixelTexture3D":
            attrs += f' image="3 {w} {h} {d} {" ".join(words)}"'
        elif self.node == "PixelTexture":
            attrs += f' image="{w} {h} 3 {" ".join(words)}"'
        elif self.node == "ImageTexture3D":
            attrs += " url='\"volume.nrrd\"'"
        else:
            flags = (f' repeatS="{self.source_repeats}" repeatT="{self.source_repeats}"'
                     if self.source_repeats else "")
            body += "".join(
                f'<PixelTexture image="{w} {h} 3 {" ".join(words[k * w * h:(k + 1) * w * h])}"{flags}/>'
                for k in range(d))
        return f"<{self.node}{attrs}>{body}</{self.node}>"

    def weight_at(self, x: float, y: float) -> float:
        """The fourth component of a 4D coordinate at a point of the quad."""
        return self.w

    def coordinate_at(self, x: float, y: float, broken: str | None = None):
        return xm.add(self.start, xm.add(xm.scale(self.along_x, x), xm.scale(self.along_y, y)))

    def corners(self):
        return [(x, y * self.half_height / 2) for x, y in CORNERS]

    def scene(self) -> str:
        geometry = ""
        name = ' mapping="v"' if self.named else ""
        if self.coordinates is not None:
            points = [self.coordinate_at(x, y) for x, y in self.corners()]
            if self.coordinates == "4D":
                weights = [self.weight_at(x, y) for x, y in self.corners()]
                points = [(*xm.scale(p, w), w) for p, w in zip(points, weights)]
            geometry = (f'<TextureCoordinate{self.coordinates}{name} '
                        f'point="{text(c for p in points for c in p)}"/>')
            if self.named:
                decoy = f'<TextureCoordinate3D mapping="u" point="{text((0.0,) * 12)}"/>'
                pair = (decoy, geometry) if self.decoy_first else (geometry, decoy)
                geometry = f"<MultiTextureCoordinate>{''.join(pair)}</MultiTextureCoordinate>"
        transform = ""
        if self.transform == "TextureTransform3D":
            transform = (f'<TextureTransform3D{name} translation="{text(self.translation)}" '
                         f'rotation="{text(self.rotation)}" scale="{text(self.scale)}" '
                         f'center="{text(self.centre)}"/>')
        elif self.transform:
            matrix = [c for i, row in enumerate(self.matrix) for c in (*row, 1.0 if i == 3 else 0.0)]
            transform = f'<TextureTransformMatrix3D{name} matrix="{text(matrix)}"/>'
        if transform and self.named:
            decoy = '<TextureTransform3D mapping="u" translation="0.5 0.5 0.5"/>'
            pair = (decoy, transform) if self.decoy_first else (transform, decoy)
            transform = f"<MultiTextureTransform>{''.join(pair)}</MultiTextureTransform>"
        if self.in_material:
            field = ' emissiveTextureMapping="v"' if self.named else ""
            appearance = (f'<UnlitMaterial emissiveColor="1 1 1"{field}>'
                          f"{self.texture('emissiveTexture')}</UnlitMaterial>")
        else:
            appearance = '<UnlitMaterial emissiveColor="1 1 1"/>' + self.texture("texture")
        return scene(quad(appearance + transform, extra_geometry=geometry).replace(
            text(c for x, y in CORNERS for c in (x, y, 0)),
            text(c for x, y in self.corners() for c in (x, y, 0))))

    def pixels(self):
        return [(x, y) for y in (23, 29, 35, 40) for x in (7, 18, 29, 34, 45, 56)]

    def simpler(self) -> list[VolumeTexture]:
        out = []

        def variant(**changes):
            other = copy.copy(self)
            for name, value in changes.items():
                setattr(other, name, value)
            out.append(other)

        if self.transform:
            variant(transform=None)
            for name, value in (("centre", (0.0,) * 3), ("translation", (0.0,) * 3),
                                ("scale", (1.0,) * 3), ("rotation", (0.0, 0.0, 1.0, 0.0))):
                if getattr(self, name) != value:
                    changes = {name: value}
                    if name == "translation":
                        changes["matrix"] = (*self.matrix[:3], value)
                    variant(**changes)
        if self.named:
            variant(named=False)
        if self.repeats:
            variant(repeats={})
        if self.properties:
            variant(properties={})
        if self.coordinates == "4D":
            variant(coordinates="3D")
        return out

    # ---- the prediction

    def moved(self, p, broken: str | None):
        if self.transform is None:
            return p
        if self.named and broken == "mapping-transform" and self.decoy_first:
            return xm.add(p, (0.5, 0.5, 0.5))
        if self.transform == "TextureTransformMatrix3D":
            if broken == "matrix":
                return p
            rows = self.matrix
            if broken == "matrix-rows":     # the 3 x 3 part taken by columns
                rows = (*zip(*rows[:3]), rows[3])
            return tuple(sum(p[i] * rows[i][j] for i in range(3)) + rows[3][j] for j in range(3))
        centre = xm.scale(self.centre, -1) if broken == "centre" else self.centre
        if broken != "translation":
            p = xm.add(p, self.translation)
        p = xm.add(p, centre)
        axis, angle = self.rotation[:3], self.rotation[3]
        turned = (*axis, -angle if broken == "rotation" else angle)

        def rotate(v):
            return xm.rotate(xm.quat(turned), v)

        def scaled(v):
            return v if broken == "scale" else tuple(a * b for a, b in zip(v, self.scale))

        p = rotate(scaled(p)) if broken == "order" else scaled(rotate(p))
        return xm.sub(p, centre)

    def mode(self, axis: int, broken: str | None) -> str:
        letter = AXES[axis]
        flag = self.repeats.get(f"repeat{letter}", broken == "repeat-default")
        if broken == f"repeat-{letter.lower()}":
            flag = False
        by_flag = "REPEAT" if flag else "CLAMP_TO_EDGE"
        if self.properties is None or broken == "properties":
            return by_flag
        mode = self.properties.get(f"boundaryMode{letter}", "REPEAT")
        if broken == "border" and mode == "CLAMP_TO_BOUNDARY":
            return "CLAMP_TO_EDGE"
        if axis == 2 and broken == "boundary-r":
            return "CLAMP_TO_EDGE" if mode == "REPEAT" else "REPEAT"
        return mode

    def texel(self, index, broken: str | None):
        """The colour at a texel of the volume, by column, row and plane."""
        if BORDER in index:
            return self.border
        w, h, d = self.logical
        i, j, k = (c // self.repeat(axis) for axis, c in enumerate(index))
        if broken == "rows":
            j = h - 1 - j
        elif (broken == "planes" and self.node == "ComposedTexture3D"
              or broken == "volume-planes" and self.node != "ComposedTexture3D"):
            k = d - 1 - k
        elif broken == "header" and self.node == "PixelTexture3D":  # height before width
            return rgb(self.texels[k * h * w + i * h + j])
        return rgb(self.texels[(k * h + j) * w + i])

    def coordinate(self, x: float, y: float, broken: str | None):
        """The transformed (s, t, r) at a point of the quad."""
        if self.coordinates is None:
            top = self.half_height
            s, t = (x + 2) / 4, (y + top) / (2 * top)
            if broken == "defaults-s":
                s = 1 - s
            if broken == "defaults-t" and not self.in_material:
                t = 1 - t
            if self.in_material != (broken == "defaults-material"):
                t *= top / 2                # 13.3.6: the short side ends at the ratio
            return (s, t, 0.0)
        p = self.coordinate_at(x, y, broken)
        if self.named and broken == "mapping-coordinates" and self.decoy_first:
            p = (0.0, 0.0, 0.0)
        if self.coordinates == "4D" and broken == "homogeneous":
            p = xm.scale(p, self.weight_at(x, y))
        if broken == "third-coordinate":
            p = (*p[:2], 0.0)
        return self.moved(p, broken)

    def colour(self, x: int, y: int, broken: str | None = None):
        px, py = pixel_position(x, y)
        if abs(py) > self.half_height - 0.1:
            return (0.0, 0.0, 0.0) if abs(py) > self.half_height + 0.1 else None
        p = self.coordinate(px, py, broken)
        modes = [self.mode(axis, broken) for axis in range(3)]
        if broken == "source-repeat" and self.node == "ComposedTexture3D" and self.source_repeats:
            modes[:2] = ["REPEAT" if self.source_repeats == "true" else "CLAMP_TO_EDGE"] * 2
        # Every texel a nearest sample may round to, or a filter may weigh in.
        reach = MARGIN if self.nearest else 0.5 + MARGIN
        near = []
        for c, n, mode in zip(p, self.size, modes):
            at = c * n
            near.append({wrapped(math.floor(at + side), n, mode) for side in (-reach, reach)})
            # Table 18.7 says "sufficiently outside" of where the border begins.
            if mode == "CLAMP_TO_BOUNDARY" and (-0.5 <= at < 0 or n < at <= n + 0.5):
                return None
        found = {self.texel(at, broken) for at in itertools.product(*near)}
        return found.pop() if len(found) == 1 else None


class NamedVolumeTexture(VolumeTexture):
    """Volumes from a file, and 3D coordinates and transforms picked by name."""

    nodes = ("ImageTexture3D", "PixelTexture3D")
    names = True
    covers = {
        "ImageTexture3D": ("url", *SAMPLING),
        "TextureCoordinate3D": ("mapping",),
        "TextureCoordinate4D": ("mapping",),
        "TextureTransform3D": ("mapping",),
        "TextureTransformMatrix3D": ("mapping",),
    }
    rules = {
        "volume-planes": VolumeTexture.rules["volume-planes"],
        "third-coordinate": VolumeTexture.rules["third-coordinate"],
        "properties": VolumeTexture.rules["properties"],
        "repeat-r": VolumeTexture.rules["repeat-r"],
        "mapping-coordinates": Rule(
            "12.2.4.1", "A material texture's mapping name picks the 3D or 4D coordinate node of "
            "that name."),
        "mapping-transform": Rule(
            "12.2.4.2", "A material texture's mapping name picks the 3D transform of that name."),
    }


class ProjectedCoordinates(VolumeTexture):
    """4D coordinates whose fourth component differs between the vertices of a face."""

    nodes = ("PixelTexture3D", "PixelTexture")
    covers = {"TextureCoordinate4D": ("point",)}
    rules = {
        "homogeneous": VolumeTexture.rules["homogeneous"],
        "projective": Rule(
            "33.4.5", "A face interpolates all four components of a homogeneous coordinate and "
            "divides at each point, not at the vertices.", "reading"),
    }

    def configure(self, rng: random.Random) -> None:
        super().configure(rng)
        self.coordinates = "4D"
        if not self.nearest:
            self.nearest, self.double, self.size = True, 1, self.logical
        # Both textures read their boundary modes here, whatever their repeat fields default to.
        self.properties = self.properties or {}
        self.repeats = {}
        if self.node == "PixelTexture":
            self.transform = None
            self.properties = {k: v for k, v in self.properties.items() if k != "boundaryModeR"}
            w, h, _ = self.size = self.logical = (*self.logical[:2], 1)
            if w * h == 1:
                w, h, _ = self.size = self.logical = (2, 1, 1)
            self.texels = (self.texels * 2)[:w * h]
            if len(set(self.texels)) == 1:
                self.texels = [(255, 0, 0), (0, 0, 255)]
        while True:
            self.weight = tuple(rng.choice((-0.25, -0.125, 0.0, 0.125, 0.25)) for _ in range(2))
            if any(self.weight):
                break
        self.sign = rng.choice((1.0, 1.0, -1.0))

    def simpler(self) -> list[VolumeTexture]:
        return [other for other in super().simpler() if other.coordinates == "4D"]

    def weight_at(self, x: float, y: float) -> float:
        return self.sign * (1.25 + self.weight[0] * x + self.weight[1] * y)

    def coordinate_at(self, x: float, y: float, broken: str | None = None):
        if broken == "projective":
            # Divided at the vertices, then linear over each triangle of the quad.
            a, b, c, d = (self.coordinate_at(*corner) for corner in self.corners())
            u, v = (x + 2) / 4, (y + self.half_height) / (2 * self.half_height)
            along, up = (xm.sub(b, a), xm.sub(c, b)) if u > v else (xm.sub(c, d), xm.sub(d, a))
            return xm.add(a, xm.add(xm.scale(along, u), xm.scale(up, v)))
        return xm.scale(super().coordinate_at(x, y), self.sign / self.weight_at(x, y))


MODELS = [VolumeTexture, NamedVolumeTexture, ProjectedCoordinates]
